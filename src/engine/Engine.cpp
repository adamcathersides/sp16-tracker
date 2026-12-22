#include "engine/Engine.h"

#include "dsp/SampleBuffer.h"
#include "fx/FxMode.h"

#include "fx/EffectRegistry.h"

#include <algorithm>
#include <cstring>

namespace engine
{
Engine::Engine() // rt-ok: message thread (the engine's buffers are allocated once, here)
    : fxScenesStore_(std::make_unique<std::array<fxbank::FxSlotState, kScenes>>()), // rt-ok: constructor
      fxScenes_(*fxScenesStore_)
{
    b_ = std::make_unique<BlockBuffers>();                    // rt-ok: constructor
    inputTap_ = std::make_unique<core::capture::CaptureRing>(); // rt-ok: constructor
    streamTap_ = std::make_unique<StreamTap>();                 // rt-ok: constructor
    browserTap_ = std::make_unique<StreamTap>();                // rt-ok: constructor
    inputTap_->allocate(kInputTapFrames);                       // rt-ok: constructor (no memory: no tap, never a reading)
    inCollect_ = std::make_unique<std::array<Block, kInputs>>(); // rt-ok: constructor
    inReady_ = std::make_unique<std::array<Block, kInputs>>();   // rt-ok: constructor
    outBlock_ = std::make_unique<std::array<Block, kOutputs>>(); // rt-ok: constructor
    midi_.attach(this);
    for (int t = 0; t < kTracks; ++t) // fork (tracker): every SAMPLE track reads the instrument pool
        sources_.sample(t).setPool(pool_.data(), poolSettings_.data(), kPoolInstruments);
}

Engine::~Engine()
{
    for (auto*& b : pool_)
    {
        if (b != nullptr)
            dsp::release(b);
        b = nullptr;
    }
    for (auto& sc : samples_)
        for (auto*& b : sc)
        {
            if (b != nullptr)
                dsp::release(b);
            b = nullptr;
        }
}

void Engine::prepare(const EngineConfig& config) // rt-ok: message thread (allocates)
{
    config_ = config;
    const double fs = config.sampleRate > 0.0 ? config.sampleRate : core::kEngineRate;
    config_.sampleRate = fs;
    transport_.prepare(fs);
    preview_.prepare(fs);
    switcher_.reset();
    sequencer_.prepare(fs);
    sources_.prepare(fs, kBlockFrames);
    sources_.setContext(&ctx_);
    stretch_.prepare(fs, kBlockFrames); // the selected backend's 16 stretchers (allocates)
    for (int t = 0; t < kTracks; ++t)
        sources_.sample(t).voice().attachStretch(&stretch_, t);
    mixer_.prepare(fs, kBlockFrames);
    peakHold_.setSampleRate(fs);
    feedFrames_ = 0;
    mixer_.setTrimInMaster(false); // the output stage trims every logical output (MIX-023)
    router_.attach(&sources_, &mixer_);
    router_.prepare();
    router_.setSlicePads(&slicePads_);
    matrix_.prepare();
    instMatrix_.prepare();
    lfos_.prepare(fs);
    modSink_.attach(&sources_, &mixer_);
    ribbon_.prepare(fs);
    fx_.build(::fx::EffectRegistry::builtin(), {}, config.fxInstances);
    fx_.prepare(fs, kBlockFrames);
    fx_.setSleepWhenSilent(config.fxSleep);
    instFx_.build(::fx::EffectRegistry::builtin(), {}, config.fxInstances); // fork: the instrument FX lanes
    instFx_.prepare(fs, kBlockFrames);
    instFx_.setSleepWhenSilent(config.fxSleep);
    returns_.build(::fx::EffectRegistry::builtin(), config.fxInstances, config.fxSleep); // fork (0.10.0)
    returns_.prepare(fs);
    returns_.attachPool(poolSettings_.data(), kPoolInstruments);
    returns_.setPlan(sources::planReturns(poolSettings_.data(), kPoolInstruments));
    for (int t = 0; t < kTracks; ++t)
    {
        laneInserts_[static_cast<std::size_t>(t)].lane = &instFx_;
        laneInserts_[static_cast<std::size_t>(t)].track = t;
    }
    xfader_.prepare(fs);   // XFADER
    xyFx_.build(::fx::EffectRegistry::builtin()); // XY FX: its own Master processors
    xyFx_.prepare(fs, kBlockFrames);
    xyFx_.setContext(&fx_.context());
    xyFx_.setBlock(&ctx_); // LOOPER: the transport's grid
    slots_.attach(&sources_, &fx_, &mixer_);
    slots_.setInstrumentFx(&instFx_);
    outputs_.prepare(fs);
    present_ = {0, 0}; // set by the first period
    afs_.prepare(fs);
    sampling_.prepare(fs);
    midi_.prepare(fs);
    framesOut_ = 0;
    ctx_ = {};
    ctx_.sampleRate = fs;
    inFill_ = 0;
    inPresentCollect_.fill(false);
    inPresentReady_.fill(false);
    outValid_.fill(false);
    outPos_ = kBlockFrames;
}

// ---- the scene mirror ----

void Engine::installScene(const scene::SceneImage& im) noexcept
{
    const int s = im.scene & (kScenes - 1);
    const core::Scope sceneScope = core::Scope::ofScene(core::SceneIndex {s});
    for (int t = 0; t < kTracks; ++t)
    {
        const auto& tr = im.tracks[static_cast<std::size_t>(t)];
        using F = notes::TrackField;
        router_.setTrackParam(s, t, F::Type, static_cast<float>(tr.type));
        router_.setTrackParam(s, t, F::TriggerMode, static_cast<float>(tr.triggerMode));
        router_.setTrackParam(s, t, F::ChokeGroup, tr.chokeGroup);
        router_.setTrackParam(s, t, F::Input, tr.input);
        router_.setTrackParam(s, t, F::ScaleType, tr.scaleType);
        router_.setTrackParam(s, t, F::KeyShift, tr.keyShift);
        router_.setTrackParam(s, t, F::ScaleArea, tr.scaleArea);
        router_.setTrackParam(s, t, F::MidiScaleType, tr.midiScaleType);
        router_.setTrackParam(s, t, F::MidiScaleRoot, tr.midiScaleRoot);
        router_.setTrackParam(s, t, F::MidiScaleArea, tr.midiScaleArea);
        router_.setTrackParam(s, t, F::MidiNote1, tr.midiNote);
        router_.setTrackParam(s, t, F::Transpose, tr.transpose);
        mixer_.setStrip(s, t, tr.strip, 0);
        lfos_.setParams(s, t, tr.lfo);
        const core::Scope ts = core::Scope::ofTrack(core::SceneIndex {s}, core::TrackIndex {t});
        outputs_.set(mix::RoutingParam::OutAssign, ts, tr.outAssign);
        outputs_.set(mix::RoutingParam::ThruBypass, ts, tr.thruBypass ? 1.0f : 0.0f);
        playback_.at(s, t) = tr.playback;
        midi_.setTrack(s, t, tr.midi);
        env_[static_cast<std::size_t>(s)][static_cast<std::size_t>(t)] = tr.env;
    }
    for (int p = 0; p < seq::kPatterns; ++p)
    {
        switcher_.setPatternLength(s, p, im.patternLength[static_cast<std::size_t>(p)]);
        switcher_.setPatternMuteSolo(s, p, im.patternMute[static_cast<std::size_t>(p)],
                                     im.patternSolo[static_cast<std::size_t>(p)]);
        xfader_.setGroups(s, p, im.patternXfadeB[static_cast<std::size_t>(p)]);
    }
    switcher_.setSceneBpm(s, im.bpm);
    outputs_.set(mix::RoutingParam::AssignMode, sceneScope, static_cast<float>(im.assignMode));
    outputs_.set(mix::RoutingParam::HeadphoneCue, sceneScope, im.headphoneCue);
    afsScenes_[static_cast<std::size_t>(s)] = im.afs;
    fxScenes_[static_cast<std::size_t>(s)] = im.fx;
    fxScenes_[static_cast<std::size_t>(s)].scene = static_cast<std::uint8_t>(s);
    installedScenes_ = static_cast<std::uint16_t>(installedScenes_ | 1u << s);
    if (s == currentScene())
        activateScene(s);
}

void Engine::activateScene(int s) noexcept
{
    s &= kScenes - 1;
    for (int t = 0; t < kTracks; ++t)
    {
        auto& src = sources_.sample(t);
        src.setSample(samples_[static_cast<std::size_t>(s)][static_cast<std::size_t>(t)]);
        src.setPlayback(playback_.at(s, t));
        sources_.envelopes().setParams(t, env_[static_cast<std::size_t>(s)][static_cast<std::size_t>(t)],
                                       ctx_.bpm > 0.0 ? ctx_.bpm : transport_.bpm());
    }
    for (int t = 0; t < kTracks; ++t)
    {
        const voice::SliceMap* m = sliceMaps_[static_cast<std::size_t>(s)][static_cast<std::size_t>(t)];
        sources_.sample(t).setSliceMap(m);
        slicePads_.setMap(t, m);
    }
    for (int t = 0; t < kTracks; ++t) // the outgoing scene's instruments fade (InstrumentSource.h)
        sources_.setInstrument(t, instruments_[static_cast<std::size_t>(s)][static_cast<std::size_t>(t)], true);
    for (int sl = 0; sl < fxbank::kFxSlots; ++sl) // PLUGIN slots: this scene's hosted effects (the others let go)
        fx_.setPlugin(sl, fxPlugins_[static_cast<std::size_t>(s)][static_cast<std::size_t>(sl)]);
    if (((installedScenes_ >> s) & 1u) != 0)
    {
        fx_.applyScene(fxScenes_[static_cast<std::size_t>(s)]);
        afs_.setConfig(afsScenes_[static_cast<std::size_t>(s)]); // AFS-007: the analog filter's routing per scene
    }
    outputs_.setScene(s);
    router_.setScene(s); // the new scene's track types, triggers, scales (and the MIDI stage's per-scene values)
}

void Engine::setSample(int s, int t, const voice::SampleBuffer* buffer) noexcept
{
    s &= kScenes - 1;
    t &= kTracks - 1;
    auto& slot = samples_[static_cast<std::size_t>(s)][static_cast<std::size_t>(t)];
    const voice::SampleBuffer* old = slot;
    slot = buffer;
    if (s == currentScene())
        sources_.sample(t).setSample(buffer); // the voice retains its own reference
    if (old != nullptr)
        dsp::release(old);
}

void Engine::setPoolSample(int index, const voice::SampleBuffer* buffer) noexcept
{
    if (index < 0 || index >= kPoolInstruments)
        return;
    auto& slot = pool_[static_cast<std::size_t>(index)];
    const voice::SampleBuffer* old = slot;
    slot = buffer;
    if (old != nullptr) // a note already started on it holds its own reference (its head)
        dsp::release(old);
}

void Engine::loadInstrumentFx(int track, int instrument) noexcept
{
    track &= kTracks - 1;
    laneOwner_[static_cast<std::size_t>(track)] = static_cast<std::int16_t>(instrument);
    // Its LFO runs on the track (from the next block's modulation step); none = the track's own (the scene's).
    lfos_.setLaneOverride(track, instrument >= 0 && instrument < kPoolInstruments
                                     ? &poolSettings_[static_cast<std::size_t>(instrument)].lfo
                                     : nullptr);
    for (int u = 0; u < fxbank::kInsertUnits; ++u)
        instFx_.applySlot(fxbank::insertSlot(track, u),
                          instrument >= 0 && instrument < kPoolInstruments
                              ? poolSettings_[static_cast<std::size_t>(instrument)].fx[static_cast<std::size_t>(u)]
                              : fxbank::FxSlotSettings {});
}

void Engine::setPoolSettings(int index, const voice::PoolSettings& s) noexcept
{
    if (index < 0 || index >= kPoolInstruments)
        return;
    const bool fxChanged = poolSettings_[static_cast<std::size_t>(index)].fx != s.fx;
    const bool lfoChanged = poolSettings_[static_cast<std::size_t>(index)].lfo != s.lfo;
    // Fork (0.10.0): a MIDI slot's new address (or no MIDI slot any more) ends its held notes at the old one; a new
    // program / bank goes out before its next note.
    const auto& was = poolSettings_[static_cast<std::size_t>(index)].midi;
    if (was.on && (! s.midi.on || was.portMask != s.midi.portMask || was.hostMask != s.midi.hostMask ||
                   was.channel != s.midi.channel))
        midi_.poolSlotChanged(index);
    if (s.midi.on && (was.program != s.midi.program || was.bankMsb != s.midi.bankMsb || was.bankLsb != s.midi.bankLsb))
        midi_.poolProgramsChanged();
    const bool midiBefore = was.on;
    poolSettings_[static_cast<std::size_t>(index)] = s;
    auto& word = midiSlots_[static_cast<std::size_t>(index >> 6)];
    const std::uint64_t bit = std::uint64_t {1} << (index & 63);
    word = s.midi.on ? (word | bit) : (word & ~bit);
    sequencer_.setEarly(index, s.midi.on ? s.midi.sendEarlyTenthsMs : 0); // SEND EARLY (MIDI slots only)
    if (midiBefore || s.midi.on) // the audio returns follow the MIDI slots (a 128-slot scan, on a change only)
        returns_.setPlan(sources::planReturns(poolSettings_.data(), kPoolInstruments));
    returns_.poolChanged(index, fxChanged, lfoChanged);
    for (int t = 0; t < kTracks; ++t) // an edit of its FX / LFO reaches the lanes that hold it now
        if (laneOwner_[static_cast<std::size_t>(t)] == index)
        {
            if (fxChanged)
                loadInstrumentFx(t, index);
            if (lfoChanged)
                lfos_.markDirty(t);
        }
    sources_.setPoolOutput(index, s.outputTrack);
    for (int t = 0; t < kTracks; ++t) // a sounding note of it follows the new settings
        sources_.sample(t).poolChanged(index);
}

static_assert(sources::SourceBank::kPoolPlugins == Engine::kPoolInstruments);

void Engine::setPoolPlugin(int index, sources::InstrumentSource* inst) noexcept
{
    if (index >= 0 && index < kPoolInstruments)
        sources_.setPoolPlugin(index, inst);
}

namespace
{
bool validFxSlot(int slot) noexcept { return slot >= 0 && slot < fxbank::kFxSlots; }
} // namespace

void Engine::setFxType(int s, int slot, int type) noexcept
{
    if (! validFxSlot(slot))
        return;
    s &= kScenes - 1;
    auto& st = fxScenes_[static_cast<std::size_t>(s)].slot[static_cast<std::size_t>(slot)];
    if (st.type != type)
    {
        st.type = static_cast<std::int8_t>(type < 0 ? -1 : type);
        st.optionMask = 0; // the old type's options do not apply to the new one
        for (auto& v : st.params)
            v = 0.0f;
        if (type >= 0)
            for (int k = 0; k < core::kKnobs; ++k)
                st.params[k] = fx_.stored(slot, type, k); // the bank's stored values of that type (FX-006)
    }
    if (s == currentScene())
        fx_.setType(slot, type);
}

void Engine::setFxBypass(int s, int slot, bool on) noexcept
{
    if (! validFxSlot(slot))
        return;
    s &= kScenes - 1;
    fxScenes_[static_cast<std::size_t>(s)].slot[static_cast<std::size_t>(slot)].bypass = on ? 1 : 0;
    if (s == currentScene())
        fx_.setBypass(slot, on);
}

void Engine::setFxKnob(int s, int slot, int type, int k, float v01) noexcept
{
    if (! validFxSlot(slot) || k < 0 || k >= core::kKnobs)
        return;
    s &= kScenes - 1;
    auto& st = fxScenes_[static_cast<std::size_t>(s)].slot[static_cast<std::size_t>(slot)];
    if (st.type == type)
        st.params[k] = v01 < 0.0f ? 0.0f : (v01 > 1.0f ? 1.0f : v01);
    if (s == currentScene())
        fx_.setKnob(slot, type, k, v01);
}

void Engine::setFxOption(int s, int slot, int type, int which, int v) noexcept
{
    if (! validFxSlot(slot) || which < 0 || which >= fxbank::kSlotOptions)
        return;
    s &= kScenes - 1;
    auto& st = fxScenes_[static_cast<std::size_t>(s)].slot[static_cast<std::size_t>(slot)];
    if (st.type == type)
    {
        st.options[which] = static_cast<std::int16_t>(v);
        st.optionMask = static_cast<std::uint8_t>(st.optionMask | 1u << which);
    }
    if (s == currentScene())
        fx_.setOption(slot, type, which, v);
}

void Engine::setFxMode(int s, int mode) noexcept
{
    s &= kScenes - 1;
    fxScenes_[static_cast<std::size_t>(s)].fxMode = static_cast<std::uint8_t>(mode);
    if (s == currentScene())
        fx_.setFxMode(::fx::fxModeFromValue(mode));
}

void Engine::setInstrument(int s, int t, sources::InstrumentSource* inst) noexcept
{
    s &= kScenes - 1;
    t &= kTracks - 1;
    auto& slot = instruments_[static_cast<std::size_t>(s)][static_cast<std::size_t>(t)];
    sources::InstrumentSource* old = slot;
    slot = inst;
    if (s == currentScene())
        sources_.setInstrument(t, inst, false); // the old one is being retired: no fade
    if (old != nullptr && old != inst)
        sources_.forget(old);
}

void Engine::setFxPlugin(int s, int slot, fxbank::FxPlugin* node) noexcept
{
    if (! validFxSlot(slot))
        return;
    s &= kScenes - 1;
    fxPlugins_[static_cast<std::size_t>(s)][static_cast<std::size_t>(slot)] = node;
    if (s == currentScene())
        fx_.setPlugin(slot, node);
}

fxbank::FxPlugin* Engine::fxPlugin(int s, int slot) const noexcept
{
    return validFxSlot(slot) ? fxPlugins_[static_cast<std::size_t>(s & (kScenes - 1))][static_cast<std::size_t>(slot)]
                             : nullptr;
}

void Engine::clearFxPlugins() noexcept
{
    for (auto& scene : fxPlugins_)
        scene.fill(nullptr);
    fx_.clearPlugins();
}

void Engine::setSliceMap(int s, int t, const voice::SliceMap* map) noexcept
{
    s &= kScenes - 1;
    t &= kTracks - 1;
    sliceMaps_[static_cast<std::size_t>(s)][static_cast<std::size_t>(t)] = map;
    if (s == currentScene())
    {
        sources_.sample(t).setSliceMap(map);
        slicePads_.setMap(t, map);
    }
}

void Engine::setPlayback(int s, int t, const voice::PlaybackParams& p) noexcept
{
    playback_.at(s, t) = p;
    if ((s & (kScenes - 1)) == currentScene())
        sources_.sample(t).setPlayback(p);
}

void Engine::setPlaybackField(int s, int t, voice::PlaybackField f, float value) noexcept
{
    auto p = playback_.at(s, t);
    voice::setField(p, f, value);
    setPlayback(s, t, p);
}

void Engine::setEnvelope(int s, int t, const mod::AmpEnvParams& p) noexcept
{
    s &= kScenes - 1;
    t &= kTracks - 1;
    env_[static_cast<std::size_t>(s)][static_cast<std::size_t>(t)] = p;
    if (s == currentScene())
        sources_.envelopes().setParams(t, p, ctx_.bpm > 0.0 ? ctx_.bpm : transport_.bpm());
}

int Engine::heardOffset(std::int64_t timeNs) const noexcept
{
    const auto& clock = midi_.clock();
    const auto& a = clock.anchor();
    if (clock.synthetic() || ! a.valid || a.nsPerFrame <= 0.0)
        return 0;
    const double blockStart = static_cast<double>(ctx_.blockIndex) * kBlockFrames;
    const double produced = timeNs > 0 ? clock.frameOf(timeNs) : blockStart; // the frame being rendered then
    const double heard = produced - static_cast<double>(a.leadNs) / a.nsPerFrame;
    return static_cast<int>(std::lround(std::clamp(heard - blockStart, -static_cast<double>(kMaxHeardLag), 0.0)));
}

// ---- the period adapter ----

void Engine::process(const AudioIO& io) noexcept
{
    midi_.beginPeriod(framesOut_, io.timeNs, io.frames, io.outputLatencyFrames);
    framesOut_ += io.frames > 0 ? io.frames : 0;
    const int numIn = std::min(io.numIn, kInputs);
    const int numOut = std::min(io.numOut, kOutputs);
    // What this period plays: a port both of whose sides got a buffer (MAIN always counts), each direct output.
    AudioTopology present {bit(OutPort::Main), 0};
    for (int p = 0; p < kPorts && io.out != nullptr && 2 * p + 1 < numOut; ++p)
        if (io.out[2 * p] != nullptr && io.out[2 * p + 1] != nullptr)
            present.outputs = static_cast<std::uint8_t>(present.outputs | bit(static_cast<OutPort>(p)));
    for (int n = 0; n < kDirectChannels && io.out != nullptr && kDirectFirst + n < numOut; ++n)
        if (io.out[kDirectFirst + n] != nullptr)
            present.direct = static_cast<std::uint8_t>(present.direct | 1u << n);
    if (present.outputs != present_.outputs || present.direct != present_.direct)
    {
        present_ = present;
        outputs_.setTopology(present);
    }
    filterSendPort_ = present.has(OutPort::FilterSend);
    int done = 0;
    while (done < io.frames)
    {
        if (outPos_ == kBlockFrames)
        {
            processBlock();
            outPos_ = 0;
        }
        const int n = std::min(io.frames - done, std::min(kBlockFrames - outPos_, kBlockFrames - inFill_));
        // Outputs: the frames of the current engine block not handed out yet.
        for (int c = 0; c < numOut; ++c)
        {
            float* dst = io.out[c];
            if (dst == nullptr)
                continue;
            if (outValid_[static_cast<std::size_t>(c)])
                std::memcpy(dst + done, (*outBlock_)[static_cast<std::size_t>(c)].data() + outPos_,
                            sizeof(float) * static_cast<std::size_t>(n));
            else
                std::memset(dst + done, 0, sizeof(float) * static_cast<std::size_t>(n));
        }
        // Inputs: collected for the next engine block (one block late).
        for (int c = 0; c < kInputs; ++c)
        {
            const float* src = c < numIn && io.in != nullptr ? io.in[c] : nullptr;
            auto& blk = (*inCollect_)[static_cast<std::size_t>(c)];
            if (src != nullptr)
            {
                std::memcpy(blk.data() + inFill_, src + done, sizeof(float) * static_cast<std::size_t>(n));
                inPresentCollect_[static_cast<std::size_t>(c)] = true;
            }
            else if (inPresentCollect_[static_cast<std::size_t>(c)])
                std::memset(blk.data() + inFill_, 0, sizeof(float) * static_cast<std::size_t>(n)); // vanished mid-block
        }
        inFill_ += n;
        outPos_ += n;
        done += n;
        if (inFill_ == kBlockFrames)
        {
            std::swap(inCollect_, inReady_);
            inPresentReady_ = inPresentCollect_;
            inPresentCollect_.fill(false);
            inFill_ = 0;
        }
    }
    publishFeed();
}

void Engine::accumulateFeed() noexcept
{
    const auto& m = mixer_.meters();
    for (int k = 0; k < mix::kMeters; ++k)
        for (int c = 0; c < 2; ++c)
            feedAcc_.peak[k][c] = std::max(feedAcc_.peak[k][c], m.peak[k][c]);
    feedAcc_.clip |= m.clip;
    feedFrames_ += kBlockFrames;
    accumulateScopes();
}

void Engine::accumulateScopes() noexcept
{
    constexpr int kStep = TrackScopes::kDecimate;
    constexpr int kNew = kBlockFrames / kStep;
    if (! scopesOn())
    {
        if (scopesFilled_) // a later start begins flat, not with an old picture
        {
            for (auto& r : scopeRing_)
                r.fill(0);
            scopesFilled_ = false;
        }
        return;
    }
    scopesFilled_ = true;
    const std::uint16_t out = mixer_.stripOutputMask();
    for (int t = 0; t < kTracks; ++t)
    {
        auto* dst = scopeRing_[static_cast<std::size_t>(t)].data() + scopeHead_;
        if (((out >> t) & 1u) == 0)
        {
            std::memset(dst, 0, kNew);
            continue;
        }
        const auto& blk = b_->track[static_cast<std::size_t>(t)];
        for (int i = 0; i < kNew; ++i)
        {
            const float x = std::clamp(0.5f * (blk.l[i * kStep] + blk.r[i * kStep]), -1.0f, 1.0f);
            dst[i] = static_cast<std::int8_t>(std::lrint(x * 127.0f));
        }
    }
    scopeHead_ = (scopeHead_ + kNew) % TrackScopes::kPoints;
}

void Engine::publishFeed() noexcept
{
    for (int t = 0; t < kTracks; ++t)
        feedAcc_.position[static_cast<std::size_t>(t)] = sources_.sample(t).playPosition();
    feedAcc_.ppq = transport_.ppq();
    const auto& anchor = midi_.clock().anchor();
    feedAcc_.renderHeardNs =
        anchor.valid && ! midi_.clock().synthetic()
            ? static_cast<std::int64_t>(anchor.nsOf(static_cast<double>(ctx_.blockIndex) * kBlockFrames)) +
                  anchor.leadNs
            : 0;
    feedAcc_.patternStartPpq = b_->timing.patternStartPpq;
    {
        // The playhead is what is heard: the render's position less the output latency (the MIDI clock's lead).
        const auto& a = midi_.clock().anchor();
        const double lead = midi_.clock().synthetic() || a.nsPerFrame <= 0.0
                                ? 0.0
                                : static_cast<double>(a.leadNs) / a.nsPerFrame;
        const double ppf = transport_.bpm() / (60.0 * config_.sampleRate);
        feedAcc_.heardPpq = transport_.playing() ? std::max(0.0, feedAcc_.ppq - lead * ppf) : feedAcc_.ppq;
    }
    feedAcc_.bpm = static_cast<float>(transport_.bpm());
    feedAcc_.playing = transport_.playing();
    feedAcc_.scene = b_->timing.scene;
    feedAcc_.pattern = b_->timing.pattern;
    feedAcc_.xfadePos = xfader_.position();
    feedAcc_.xfadeAuto = xfader_.autoRunning();
    feedAcc_.xfadeEngaged = xfader_.engaged();
    feedAcc_.xfadeProgress = xfader_.autoProgress();
    for (int t = 0; t < kTracks; ++t)
        feedAcc_.xfadeGain[static_cast<std::size_t>(t)] = xfader_.gain(t);
    feedAcc_.pendingScene = switcher_.state().pendingScene;
    feedAcc_.pendingPattern = switcher_.state().pendingPattern;
    feedAcc_.blocks = ctx_.blockIndex;
    feedAcc_.trackerRow = sequencer_.trackerRow(); // fork, tracker-first
    feedAcc_.trackerLive = sequencer_.song() != nullptr ? sequencer_.song()->livePattern : -1; // fork, P3c
    feedAcc_.trackerQueued = sequencer_.queuedSong() != nullptr ? sequencer_.queuedSong()->livePattern : -2;
    feedAcc_.trackerCue = sequencer_.songCued(); // fork, ARRANGER JUMP
    // Fork (0.10.0): the input monitor also passes LINE IN while a return is live (THRU tracks: ignored, §6.2a).
    feedAcc_.returnMonitored = returns_.live() && outputs_.input().on();
    feedAcc_.afsOver = afs_.overLevel();
    feedAcc_.afsLatency = afs_.measuredLatency();
    feedAcc_.afsPings = afs_.pingCount();
    feedAcc_.afsLoop = afs_.loopAvailable();
    feedAcc_.afsLooping = afs_.looping();
    fx_.publish(feedAcc_.fx);
    feedAcc_.syncSource = static_cast<std::uint8_t>(midi_.syncSource());
    feedAcc_.syncBpm = midi_.syncTempo();
    feedAcc_.syncLost = midi_.syncLost();
    feedAcc_.periodFrames = midi_.clock().periodFrames();
    {
        const auto& a = midi_.clock().anchor();
        const double lead = midi_.clock().synthetic() || a.nsPerFrame <= 0.0
                                ? 0.0
                                : static_cast<double>(a.leadNs) / a.nsPerFrame;
        feedAcc_.leadFrames = static_cast<std::int32_t>(std::lround(lead));
    }
    peakHold_.period(feedAcc_.peak, feedFrames_);
    feedFrames_ = 0;
    for (int k = 0; k < mix::kMeters; ++k)
        for (int c = 0; c < 2; ++c)
            feedAcc_.peakHold[k][c] = peakHold_.value(k, c);
    feed_.store(feedAcc_);
    if (scopesFilled_) // fork: the track scopes, the ring oldest point first
    {
        const auto head = static_cast<std::size_t>(scopeHead_);
        constexpr auto kP = static_cast<std::size_t>(TrackScopes::kPoints);
        for (int t = 0; t < kTracks; ++t)
        {
            const auto& r = scopeRing_[static_cast<std::size_t>(t)];
            auto& w = scopeAcc_.wave[static_cast<std::size_t>(t)];
            std::memcpy(w.data(), r.data() + head, kP - head);
            std::memcpy(w.data() + (kP - head), r.data(), head);
        }
        ++scopeAcc_.serial;
        scopes_.store(scopeAcc_);
    }
    feedAcc_.clip = 0;
    for (auto& k : feedAcc_.peak)
        k[0] = k[1] = 0.0f;
}

// ---- one engine block ----

void Engine::processBlock() noexcept
{
    stepDrain();      // 1
    stepInputs();     // 2
    stepMidiIn();     // 3
    stepTransport();  // 4–5 (the sync correction runs inside the transport's advance)
    stepProducers();  // 6
    stepModulation(); // 7
    stepMidiOut();    // 8
    stepTracks();     // 9
    stepSend();       // 10
    stepMaster();     // 11
    stepOutputs();    // 12
    stepTaps();       // 13 (14: the events are pushed by the stages as they happen)
    accumulateFeed();
    ++ctx_.blockIndex;
}

void Engine::stepDrain() noexcept
{
    if (drain_ != nullptr)
        drain_(drainUser_, *this);
}

void Engine::stepInputs() noexcept
{
    auto& b = *b_;
    for (int c = 0; c < kInputs; ++c)
        b.inputs[static_cast<std::size_t>(c)] =
            inPresentReady_[static_cast<std::size_t>(c)] ? (*inReady_)[static_cast<std::size_t>(c)].data() : nullptr;
    sampling_.input(b);
    if (inputTapUsers_.load(std::memory_order_relaxed) > 0) // AUDIO INPUT BPM, AUDIO IN sync
    {
        const auto origin = static_cast<std::int64_t>(ctx_.blockIndex) * kBlockFrames - inputTap_->head();
        if (origin != inputTapOrigin_.load(std::memory_order_relaxed))
            inputTapOrigin_.store(origin, std::memory_order_release); // before the write publishes the head
        auto c = model::input::decode(inputTapSource_.load(std::memory_order_relaxed));
        if (c.special) // L+R summed / RESAMPLE: not a tap source
            c = model::input::decode(model::input::kCodeLine);
        const float* l = b.inputs[static_cast<std::size_t>(c.left)];
        const float* r = b.inputs[static_cast<std::size_t>(c.right)];
        if (l != nullptr && r != nullptr)
            inputTap_->write(l, r, kBlockFrames);
        else
            inputTap_->write(silence_.data(), nullptr, kBlockFrames);
    }
}

void Engine::stepMidiIn() noexcept { midi_.processIn(ctx_); }

void Engine::stepMidiOut() noexcept { midi_.processOut(ctx_); }

void Engine::stepTransport() noexcept
{
    auto& b = *b_;
    ctx_.sampleRate = config_.sampleRate;
    ctx_.frames = kBlockFrames;
    transport_.process(ctx_, b);
    const auto r = switcher_.process(ctx_, b.timing, transport_, mixer_, events_);
    if (r.sceneChanged)
        activateScene(b.timing.scene);
    if (r.latched) // mute latch: the track mutes of the scene that plays from r.frame (the model follows the event)
        for (int t = 0; t < kTracks; ++t)
        {
            const auto bit = 1u << t;
            if (((r.latchedMute | r.latchedUnmute) & bit) == 0)
                continue;
            auto p = mixer_.strip(b.timing.scene, t);
            p.mute = (r.latchedMute & bit) != 0;
            mixer_.setStrip(b.timing.scene, t, p, r.frame);
        }
}

void Engine::stepProducers() noexcept
{
    auto& b = *b_;
    const auto& tm = b.timing;
    ribbon_.setGrid(tm.patternStartPpq, switcher_.currentLength() * 0.25, tm.boundary.has, tm.boundary.ppq, tm.preCount);
    ribbon_.quantizePadHits(ctx_, router_); // REPEAT engaged: a pad press plays on the grid (before any stage sees it)
    sampling_.schedule(ctx_, b.timing, switcher_, &router_);
    sequencer_.collect(ctx_, b.timing, router_);
    ribbon_.collect(ctx_, router_);
    router_.process();
    ribbon_.observe(router_.blockEvents(), router_.padState());
}

void Engine::stepModulation() noexcept
{
    auto& b = *b_;
    lfos_.process(ctx_, b.timing.scene, router_.blockEvents(), matrix_, &instMatrix_);
    ribbon_.publish(matrix_);
    applySongControls();
    matrix_.applyBlock(fx_, modSink_);
    instMatrix_.applyBlock(instFx_, modSink_); // fork: instrument LFOs → their FX lanes / the playing voice
}

::fx::ProcessContext Engine::fxContext() const noexcept
{
    ::fx::ProcessContext pc {};
    pc.sampleRate = config_.sampleRate;
    pc.bpm = ctx_.bpm;
    pc.transportRunning = ctx_.playing;
    pc.ppqStart = ctx_.ppqStart; // a hosted effect's CLAP transport
    // The Ducker feed (FX-1240…1242): the router's rule — unmuted On / Half hits only, the later one in frame order.
    pc.triggerMask = router_.duckMask();
    pc.triggerOffset.fill(-1);
    for (std::uint32_t m = pc.triggerMask; m != 0; m &= m - 1)
    {
        const int t = __builtin_ctz(m);
        pc.triggerOffset[static_cast<std::size_t>(t)] = static_cast<std::int16_t>(router_.duckFrame(t));
    }
    std::uint16_t midi = 0;
    for (int t = 0; t < kTracks; ++t)
        if (sources_.type(t) == notes::TrackType::Midi)
            midi = static_cast<std::uint16_t>(midi | 1u << t);
    pc.midiTrackMask = midi;
    return pc;
}

void Engine::stepTracks() noexcept
{
    auto& b = *b_;
    b.auxActive = false; // the aux writers of this block (preview, metronome) start from nothing
    fx_.beginBlock(fxContext(), ctx_.startedThisBlock);
    instFx_.beginBlock(fxContext(), ctx_.startedThisBlock);
    // Fork (DESIGN-v2 §2b): a track whose note starts with another instrument takes that instrument's FX in its lane.
    for (int t = 0; t < kTracks; ++t)
        if (const int p = sources_.sample(t).pendingPool(); p != sources::SampleInstrument::kNoStart &&
                                                           p != laneOwner_[static_cast<std::size_t>(t)])
            loadInstrumentFx(t, p);
    // Time stretch (step 8a): a queued backend swap, the governor (FX load + last block's MASTER TEMPO voices), the
    // tempo pair of every voice, and the priming budget handed out in track order before the parallel render.
    stretch_.beginBlock(voice::stretch::governorInput(fx_));
    const int scene = router_.scene();
    for (int t = 0; t < kTracks; ++t)
    {
        auto& src = sources_.sample(t);
        src.voice().setTempo(ctx_.bpm, stretch_.sampleTempo(scene, t));
        src.voice().grantPrimes(stretch_.grantPrimes(src.masterTempoStarts()));
    }
    fx_.fillHooks(hooks_);
    // Fork (0.10.0): the MIDI slots' returns (their own FX) join their OUTPUT TRACK before its own inserts — and after
    // the instrument lane prepended next, so a sample instrument's FX on that track never process the return.
    {
        ::fx::ProcessContext pc = fxContext();
        returns_.beginBlock(pc, ctx_, b.inputs.data(), static_cast<int>(b.inputs.size()), lfos_.syncTable());
    }
    returns_.wrapHooks(hooks_);
    for (int t = 0; t < kTracks; ++t) // fork: the instrument lane before the track's own inserts
        if (! instFx_.insertIdle(t))
        {
            auto& lane = laneInserts_[static_cast<std::size_t>(t)];
            lane.next = hooks_.insert[static_cast<std::size_t>(t)];
            hooks_.insert[static_cast<std::size_t>(t)] = &lane;
        }
    for (int t = 0; t < kTracks; ++t) // fork (0.2.0): the song's VOL first, before the instrument lane
        if (auto& level = levelInserts_[static_cast<std::size_t>(t)]; level.active())
        {
            level.next = hooks_.insert[static_cast<std::size_t>(t)];
            hooks_.insert[static_cast<std::size_t>(t)] = &level;
        }
    // Tracks on a direct output leave the main bus (faded) for it (step 12).
    mixer_.setMainExcluded(outputs_.directTracks());
    // The analog filter (step 9 to 13): its ports this block, its track point around that track's inserts.
    using model::input::kInReturnL, model::input::kInReturnR;
    afs_.beginBlock(filterSendPort_, b.inputs[kInReturnL], b.inputs[kInReturnR]);
    afs_.wrapHooks(hooks_);
    {
        const int ps = b.timing.scene, pp = b.timing.pattern;
        xfader_.beginBlock(ps, pp, ctx_, static_cast<double>(switcher_.patternLength(ps, pp)) * seq::kQuartersPerStep);
        hooks_.xfader = &xfader_;
    }
    hooks_.xyFx = &xyFx_;
    slots_.setKeepAlive(afs_.keepAliveMask() | returns_.trackMask()); // fork: a return renders on a silent track
    slots_.process(b, hooks_);
}

// Fork (0.2.0): the song's held controls — VOL → the level stage's target, Wxx → SEND AMOUNT (an Override of the
// Song source while it holds; cleared when the song lets go: STOP, a new start).
void Engine::applySongControls() noexcept
{
    for (int t = 0; t < kTracks; ++t)
    {
        const auto ti = static_cast<std::size_t>(t);
        const int level = sequencer_.songLevel(t);
        levelInserts_[ti].target = level < 0 ? 1.0f : static_cast<float>(level) / 128.0f;
        const int send = sequencer_.songSend(t);
        if (send == songSendApplied_[ti])
            continue;
        if (send < 0)
            matrix_.clear(t, params::ParamId::SendAmount, mod::ModSource::Song);
        else
            matrix_.set(t, params::ParamId::SendAmount, mod::ModSource::Song, mod::ModKind::Override,
                        static_cast<float>(send) / 127.0f);
        songSendApplied_[ti] = static_cast<std::int16_t>(send);
    }
}

void Engine::stepSend() noexcept { mixer_.processSend(*b_, hooks_); }

void Engine::stepMaster() noexcept
{
    auto& b = *b_;
    outputs_.monitor(b, mixer_);
    if (preview_.active()) // the preview clears aux: before the click, which adds to it
    {
        if (! b.auxActive)
            b.aux.clear();
        preview_.render(b.aux.l, b.aux.r);
        b.auxActive = true;
    }
    transport_.renderClick(ctx_, b);
    mixer_.processMaster(b, hooks_);
    afs_.processMaster(b); // MASTER → ANALOG FILTER → MAIN OUT (and the DRIVE gain on the master with ACTIVE off)
}

void Engine::stepOutputs() noexcept { outputs_.process(*b_, mixer_); }

void Engine::stepTaps() noexcept
{
    auto& b = *b_;
    outputs_.output(b);
    afs_.routeOutputs(b);
    afs_.endBlock();
    for (int c = 0; c < kOutputs; ++c)
    {
        const float* p = b.port[static_cast<std::size_t>(c)];
        outValid_[static_cast<std::size_t>(c)] = p != nullptr;
        if (p != nullptr)
            std::memcpy((*outBlock_)[static_cast<std::size_t>(c)].data(), p, sizeof(float) * kBlockFrames);
    }
    sampling_.capture(ctx_, b, outputs_.resampleTap(0), outputs_.resampleTap(1), transport_.startFrame());
    writeStreamTaps();
}

// Fork (NETWORK AUDIO, web display audio): each tap that is on gets this block.
void Engine::writeStreamTaps() noexcept
{
    writeTap(*streamTap_);
    writeTap(*browserTap_);
}

// Fork (NETWORK AUDIO): the master bus (MAIN before its volume pot) and each track's post-fader output.
void Engine::writeTap(StreamTap& tap) noexcept
{
    StreamBlock* s = tap.beginWrite();
    if (s == nullptr)
        return;
    s->frame = static_cast<std::int64_t>(ctx_.blockIndex) * kBlockFrames;
    constexpr auto kBytes = sizeof(float) * kBlockFrames;
    // MAIN: the master bus as MAIN plays it (master FX, the analog filter on the master), before the MAIN OUT volume
    // pot and the output trim — the stream is a line feed, not what the room hears (the unit's pot was down while
    // listening on headphones: MAIN streamed silence).
    std::memcpy(s->ch[0].data(), b_->master.l, kBytes);
    std::memcpy(s->ch[1].data(), b_->master.r, kBytes);
    s->tracks = tap.wantsTracks();
    if (s->tracks)
    {
        const std::uint16_t out = mixer_.stripOutputMask();
        for (int t = 0; t < kTracks; ++t)
        {
            auto& l = s->ch[static_cast<std::size_t>(2 + 2 * t)];
            auto& r = s->ch[static_cast<std::size_t>(3 + 2 * t)];
            if (((out >> t) & 1u) == 0)
            {
                std::memset(l.data(), 0, kBytes);
                std::memset(r.data(), 0, kBytes);
                continue;
            }
            const auto& blk = b_->track[static_cast<std::size_t>(t)];
            std::memcpy(l.data(), blk.l, kBytes);
            std::memcpy(r.data(), blk.r, kBytes);
        }
    }
    tap.commit();
}
} // namespace engine
