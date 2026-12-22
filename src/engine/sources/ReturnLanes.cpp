#include "engine/sources/ReturnLanes.h"

#include "engine/Topology.h"
#include "model/InputCodes.h"
#include "model/LfoLaw.h"

namespace engine::sources
{
namespace
{
// model::AudioReturn (Off, Stereo, Left, Right) → an input code (−1 = none).
int inputCode(std::uint8_t audioIn) noexcept
{
    switch (audioIn)
    {
        case 1: return model::input::kCodeLine;
        case 2: return model::input::kCodeLineL;
        case 3: return model::input::kCodeLineR;
        default: return -1;
    }
}

// The input sides a code takes: bit 0 L, bit 1 R.
unsigned sides(int code) noexcept
{
    return code == model::input::kCodeLine ? 3u : (code == model::input::kCodeLineL ? 1u : 2u);
}

void setBit(std::array<std::uint64_t, 2>& m, int i) noexcept
{
    m[static_cast<std::size_t>(i >> 6)] |= std::uint64_t {1} << (i & 63);
}

template <class Get>
ReturnPlans plan(int count, Get get) noexcept
{
    ReturnPlans p;
    int lanes = 0;
    count = count < 0 ? 0 : (count > 128 ? 128 : count);
    for (int i = 0; i < count; ++i)
    {
        const voice::PoolSettings* s = get(i);
        if (s == nullptr || ! s->midi.on)
            continue;
        const int code = inputCode(s->midi.audioIn);
        const int track = s->outputTrack;
        if (code < 0 || track < 0 || track >= kTracks)
            continue;
        bool shared = false, clash = false;
        for (int l = 0; l < lanes && ! shared && ! clash; ++l)
        {
            const auto& ln = p.lane[static_cast<std::size_t>(l)];
            if (ln.input == code && ln.track == track)
                shared = true;
            else if ((sides(ln.input) & sides(code)) != 0u)
                clash = true;
        }
        if (shared)
            setBit(p.shared, i);
        else if (clash || lanes >= kReturnLanes)
            setBit(p.clash, i);
        else
            p.lane[static_cast<std::size_t>(lanes++)] = {static_cast<std::int8_t>(code), static_cast<std::int8_t>(track),
                                                         static_cast<std::int16_t>(i)};
    }
    return p;
}
} // namespace

ReturnPlans planReturns(const voice::PoolSettings* const* slots, int count) noexcept
{
    return plan(count, [slots](int i) { return slots[i]; });
}

ReturnPlans planReturns(const voice::PoolSettings* slots, int count) noexcept
{
    return plan(count, [slots](int i) { return &slots[i]; });
}

void ReturnLanes::build(const ::fx::EffectRegistry& registry, ::fx::Instances instances, bool sleepWhenSilent)
{
    fx_.build(registry, {}, instances, kReturnLanes); // rt-ok: message thread (builds the lanes' effects)
    fx_.setSleepWhenSilent(sleepWhenSilent);
}

void ReturnLanes::prepare(double sampleRate)
{
    sampleRate_ = sampleRate;
    const double frames = kReturnWetMs * 0.001 * (sampleRate > 0.0 ? sampleRate : 44100.0);
    wetStep_ = static_cast<float>(1.0 / (frames < 1.0 ? 1.0 : frames));
    fx_.prepare(sampleRate, kBlockFrames); // rt-ok: message thread
    matrix_.prepare();
    for (int i = 0; i < kReturnLanes; ++i)
    {
        auto& ln = lanes_[static_cast<std::size_t>(i)];
        ln.cur = {};
        ln.thru.setActive(false);
        ln.thru.prepare(sampleRate);
        ln.lfo.prepare(sampleRate);
        ln.insert.owner = this;
        ln.insert.lane = i;
        ln.rendered = ln.renderedPrev = false;
        ln.wet = ln.wetTarget = 0.0f;
        ln.loaded = {};
        ln.lfoParams = nullptr;
        ln.lfoDirty = true;
        ln.lfoSpeedSet = -1.0f;
        ln.applied = mod::kNoDest;
    }
    trackMask_ = 0;
}

// Lanes stick to their returns: a wanted return goes to the lane that plays it now (same input and track; a lane on
// its way to another return counts with that one), the rest to a free lane — an idle one first.
void ReturnLanes::setPlan(const ReturnPlans& p) noexcept
{
    ReturnPlans out = p;
    out.lane = {};
    std::array<bool, kReturnLanes> taken {};
    const auto same = [](const ReturnPlan& a, const ReturnPlan& b) noexcept {
        return a.input >= 0 && a.input == b.input && a.track == b.track;
    };
    for (int pass = 0; pass < 2; ++pass) // 0: what the lanes play; 1: where a changing lane is going
        for (int i = 0; i < kReturnLanes; ++i)
        {
            auto& slot = out.lane[static_cast<std::size_t>(i)];
            if (slot.input >= 0)
                continue;
            const ReturnPlan& key = pass == 0 ? lanes_[static_cast<std::size_t>(i)].cur : plan_.lane[static_cast<std::size_t>(i)];
            for (int j = 0; j < kReturnLanes; ++j)
                if (! taken[static_cast<std::size_t>(j)] && same(p.lane[static_cast<std::size_t>(j)], key))
                {
                    slot = p.lane[static_cast<std::size_t>(j)];
                    taken[static_cast<std::size_t>(j)] = true;
                    break;
                }
        }
    for (int j = 0; j < kReturnLanes; ++j)
    {
        if (taken[static_cast<std::size_t>(j)] || p.lane[static_cast<std::size_t>(j)].input < 0)
            continue;
        int best = -1;
        for (int i = 0; i < kReturnLanes; ++i)
        {
            if (out.lane[static_cast<std::size_t>(i)].input >= 0)
                continue;
            if (best < 0 || (lanes_[static_cast<std::size_t>(i)].cur.input < 0 &&
                             lanes_[static_cast<std::size_t>(best)].cur.input >= 0))
                best = i;
        }
        if (best >= 0)
            out.lane[static_cast<std::size_t>(best)] = p.lane[static_cast<std::size_t>(j)];
    }
    plan_ = out;
}

void ReturnLanes::load(int lane) noexcept
{
    auto& ln = lanes_[static_cast<std::size_t>(lane)];
    const int o = ln.cur.input >= 0 ? ln.cur.owner : -1;
    const voice::PoolSettings* s = pool_ != nullptr && o >= 0 && o < poolCount_ ? &pool_[o] : nullptr;
    for (int u = 0; u < fxbank::kInsertUnits; ++u)
    {
        const auto& want = s != nullptr ? s->fx[static_cast<std::size_t>(u)] : fxbank::FxSlotSettings {};
        fx_.applySlot(fxbank::insertSlot(lane, u), want);
        ln.loaded[static_cast<std::size_t>(u)] = want;
    }
    ln.lfoParams = s != nullptr ? &s->lfo : nullptr;
    ln.lfoDirty = true;
}

void ReturnLanes::poolChanged(int index, bool fxChanged, bool lfoChanged) noexcept
{
    for (int i = 0; i < kReturnLanes; ++i)
    {
        auto& ln = lanes_[static_cast<std::size_t>(i)];
        if (ln.cur.input < 0 || ln.cur.owner != index)
            continue;
        if (lfoChanged)
            ln.lfoDirty = true; // the pointee changed in place: harmless on a lane about to change
        if (! (plan_.lane[static_cast<std::size_t>(i)] == ln.cur))
            continue; // the lane is about to change: it loads its owner's FX after the fade (advance checks again)
        if (fxChanged)
            load(i);
    }
}

void ReturnLanes::swap(int lane) noexcept
{
    auto& ln = lanes_[static_cast<std::size_t>(lane)];
    const ReturnPlan& want = plan_.lane[static_cast<std::size_t>(lane)];
    ln.cur = want;
    fx_.clearInsertState(lane); // the output is faded out: a reused delay / reverb starts empty
    load(lane);
    ln.thru.setActive(false);
    ln.thru.prepare(sampleRate_); // the input from silence: a 2 ms fade in
    if (want.input >= 0)
        ln.thru.setInput(want.input);
    ln.thru.setActive(want.input >= 0);
    ln.wet = 0.0f;
    ln.wetTarget = want.input >= 0 ? 1.0f : 0.0f;
}

// A lane follows the plan. Unchanged: plays on (back in, if a change was undone while it faded). Only a new owner
// whose FX are the ones the lane holds: takes over at once (its LFO too). Anything else: the lane's output fades out
// over kReturnWetMs on its old track, then it swaps (at once when it did not render last block: a muted track or no
// input — nothing heard, and its fade would never run).
void ReturnLanes::advance(int lane) noexcept
{
    auto& ln = lanes_[static_cast<std::size_t>(lane)];
    const ReturnPlan& want = plan_.lane[static_cast<std::size_t>(lane)];
    // The owner's FX changed while the lane was on its way elsewhere (poolChanged skipped it) and the change was
    // undone: the lane still holds the old FX — it reloads through the usual fade.
    const bool stale = ln.cur.input >= 0 && ln.cur.owner >= 0 && pool_ != nullptr && ln.cur.owner < poolCount_ &&
                       pool_[ln.cur.owner].fx != ln.loaded;
    if (want == ln.cur && ! stale)
    {
        ln.wetTarget = ln.cur.input >= 0 ? 1.0f : 0.0f;
        return;
    }
    if (want.input == ln.cur.input && want.track == ln.cur.track && want.owner >= 0 && pool_ != nullptr &&
        want.owner < poolCount_ && pool_[want.owner].fx == ln.loaded)
    {
        ln.cur.owner = want.owner; // the same FX: nothing to hear
        ln.lfoParams = &pool_[want.owner].lfo;
        ln.lfoDirty = true;
        ln.wetTarget = 1.0f;
        return;
    }
    if (ln.cur.input >= 0)
    {
        ln.wetTarget = 0.0f;
        if (! ln.renderedPrev)
            ln.wet = 0.0f;
        if (ln.wet > 0.0f)
            return; // fading out where it plays now
    }
    swap(lane);
}

void ReturnLanes::runLfo(int lane, const BlockContext& ctx, model::lfo::SyncTable table) noexcept
{
    auto& ln = lanes_[static_cast<std::size_t>(lane)];
    const mod::LfoParams* p = rendering(ln) ? ln.lfoParams : nullptr;
    auto& l = ln.lfo;
    if (p != nullptr && (ln.lfoDirty || table != table_))
    {
        l.setShape(p->shape);
        if (p->sync)
            l.setSyncQuarters(model::lfo::syncQuarters(p->speed, table));
        else
        {
            l.setSyncQuarters(0.0);
            if (ln.lfoSpeedSet != p->speed) // exp2 on a change only
            {
                l.setSpeedHz(model::lfo::speedHz(p->speed));
                ln.lfoSpeedSet = p->speed;
            }
        }
        l.setDepth(model::lfo::depth01(static_cast<float>(p->depth)));
        l.setPhaseOffset(model::lfo::phase01(static_cast<float>(p->phase)));
        l.setSeed(model::lfo::seedOf(p->randomStart));
        l.setOneShot(p->mode == model::LfoTriggerMode::OneShot);
        ln.lfoDirty = false;
    }
    params::ParamId dest = mod::kNoDest;
    float v = 0.0f;
    if (p != nullptr)
    {
        if (ctx.startedThisBlock) // no note triggers a live input: FREE and TRIGGER both restart with the transport
            l.restartAt(ctx.ppqStart);
        v = l.advanceBlock(ctx.bpm, ctx.ppqStart, ctx.playing);
        if (! p->bypass && p->destination < mod::kNoDest && l.depth() > 0.0f && mod::fxKnobOf(p->destination).unit >= 0)
            dest = p->destination; // FX destinations only: the lane's own units
    }
    if (ln.applied < mod::kNoDest && ln.applied != dest)
        matrix_.clear(lane, ln.applied, mod::ModSource::Lfo);
    ln.applied = mod::kNoDest;
    if (dest < mod::kNoDest && matrix_.set(lane, dest, mod::ModSource::Lfo, mod::ModKind::Offset, v * l.depth()))
        ln.applied = dest;
}

void ReturnLanes::beginBlock(const ::fx::ProcessContext& fxCtx, const BlockContext& ctx, const float* const* inputs,
                             int numInputs, model::lfo::SyncTable table) noexcept
{
    inputs_ = inputs;
    numInputs_ = numInputs;
    trackMask_ = 0;
    for (int i = 0; i < kReturnLanes; ++i)
    {
        auto& ln = lanes_[static_cast<std::size_t>(i)];
        ln.renderedPrev = ln.rendered;
        ln.rendered = false;
        advance(i);
        if (rendering(ln))
            trackMask_ |= 1u << ln.cur.track;
    }
    ::fx::ProcessContext pc = fxCtx; // the lanes are no tracks: no Ducker triggers, no MIDI-track disable
    pc.triggerMask = 0;
    pc.triggerOffset.fill(-1);
    pc.midiTrackMask = 0;
    fx_.beginBlock(pc, ctx.startedThisBlock);
    for (int i = 0; i < kReturnLanes; ++i)
        runLfo(i, ctx, table);
    table_ = table;
    matrix_.applyBlock(fx_, noSink_);
}

void ReturnLanes::wrapHooks(mix::Hooks& h) noexcept
{
    for (auto& ln : lanes_)
        if (rendering(ln))
        {
            auto& slot = h.insert[static_cast<std::size_t>(ln.cur.track)];
            ln.insert.next = slot;
            slot = &ln.insert;
        }
}

void ReturnLanes::render(int lane, float* l, float* r) noexcept
{
    auto& ln = lanes_[static_cast<std::size_t>(lane)];
    ln.rendered = true;
    if (! ln.thru.render(inputs_, numInputs_, ln.l, ln.r, false))
    {
        ln.wet = ln.wetTarget; // the input is absent: nothing heard, nothing to fade
        return;
    }
    fx_.processInsert(lane, ln.l, ln.r);
    if (ln.wet == ln.wetTarget && ln.wet == 1.0f)
    {
        for (int i = 0; i < kBlockFrames; ++i)
        {
            l[i] += ln.l[i];
            r[i] += ln.r[i];
        }
        return;
    }
    float g = ln.wet; // the output fade (kReturnWetMs), linear, per frame
    const float target = ln.wetTarget;
    for (int i = 0; i < kBlockFrames; ++i)
    {
        if (g != target)
            g = target > g ? (g + wetStep_ > target ? target : g + wetStep_) : (g - wetStep_ < target ? target : g - wetStep_);
        l[i] += ln.l[i] * g;
        r[i] += ln.r[i] * g;
    }
    ln.wet = g;
}

void ReturnLanes::Insert::process(float* l, float* r) noexcept
{
    owner->render(lane, l, r);
    if (next != nullptr)
        next->process(l, r);
}
} // namespace engine::sources
