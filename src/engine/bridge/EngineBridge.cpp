#include "engine/bridge/EngineBridge.h"

#include "core/CaptureHub.h"
#include "dsp/SampleBuffer.h"
#include "engine/Engine.h"
#include "engine/bridge/ParamApply.h"
#include "engine/scene/SceneImage.h"

namespace engine::bridge
{
namespace
{
template <class... F> struct Overload : F...
{
    using F::operator()...;
};
template <class... F> Overload(F...) -> Overload<F...>;

void drainThunk(void* user, Engine& e) noexcept { static_cast<EngineBridge*>(user)->drain(e); }

bool validScene(int s) noexcept { return s >= 0 && s < kScenes; }

void destroyEffect(const void* p) noexcept
{
    delete static_cast<const ::fx::EffectBase*>(p); // rt-ok: message thread (collect)
}
} // namespace

EngineBridge::EngineBridge(Engine& engine) noexcept : engine_(engine)
{
    engine_.setDrainHook(&drainThunk, this);
}

EngineBridge::~EngineBridge() // rt-ok: message thread (the engine is stopped)
{
    engine_.setDrainHook(nullptr, nullptr);
    if (hasPending_)
        freeMsg(pending_);
    // The audio thread was this queue's consumer; it is stopped, so the message thread drains what it left.
    msgs_.releaseOwnership();
    EngineMsg m;
    while (msgs_.pop(m))
        freeMsg(m);
    auto drop = [](Held& h) noexcept {
        if (h.object != nullptr && h.destroy != nullptr)
            h.destroy(h.object);
        h = {};
    };
    // The engine's stages still point at what we hold: clear them first.
    for (int s = 0; s < kScenes; ++s)
        for (int p = 0; p < core::kPatterns; ++p)
        {
            engine_.sequencer().install(s, p, nullptr);
            engine_.motion().install(s, p, nullptr);
            drop(patterns_[static_cast<std::size_t>(s)][static_cast<std::size_t>(p)]);
            drop(motion_[static_cast<std::size_t>(s)][static_cast<std::size_t>(p)]);
        }
    for (int s = 0; s < kScenes; ++s)
        for (int t = 0; t < kTracks; ++t)
        {
            engine_.setSliceMap(s, t, nullptr);
            engine_.setInstrument(s, t, nullptr);
            drop(slices_[static_cast<std::size_t>(s)][static_cast<std::size_t>(t)]);
            drop(instruments_[static_cast<std::size_t>(s)][static_cast<std::size_t>(t)]);
        }
    // Fork (tracker / tracker-first): the song, the queued song and the phrases (were left held: a leak at shutdown).
    engine_.sequencer().queueSong(nullptr);
    engine_.sequencer().installSong(nullptr);
    drop(songNext_);
    drop(song_);
    for (int i = 0; i < seq::kPhraseInstruments; ++i)
    {
        engine_.sequencer().installPhrase(i, nullptr);
        drop(phrases_[static_cast<std::size_t>(i)]);
    }
    for (int i = 0; i < seq::kPhraseAll; ++i)
    {
        engine_.sequencer().installPhraseAll(i, nullptr);
        drop(phraseAll_[static_cast<std::size_t>(i)]);
    }
    for (int i = 0; i < Engine::kPoolInstruments; ++i) // fork, tracker-first M3
    {
        engine_.setPoolPlugin(i, nullptr);
        drop(poolPlugins_[static_cast<std::size_t>(i)]);
        // The pool's sample references the engine adopted (installPoolSample): released, so the owner (SamplePool,
        // which outlives the engine) frees them — an offline RENDER engine leaked every pool sample it played.
        engine_.setPoolSample(i, nullptr);
    }
    engine_.clearFxPlugins();
    for (auto& scene : fxPlugins_)
        for (auto& h : scene)
            drop(h);
    engine_.sampling().install(nullptr);
    engine_.setChainPlan(nullptr);
    engine_.setArrangementPlan(nullptr);
    drop(hub_);
    drop(chain_);
    drop(arrangement_);
    retired_.collect(UINT64_MAX, 0);
}

static_assert(Engine::kPoolInstruments == 128); // poolPlugins_ (EngineBridge.h)

bool EngineBridge::post(const EngineMsg& m) noexcept
{
    if (msgs_.push(m))
        return true;
    dropped_.fetch_add(1, std::memory_order_relaxed);
    return false;
}

bool EngineBridge::installRaw(InstallKind kind, int scene, int index, const void* object,
                              void (*destroy)(const void*) noexcept) noexcept
{
    const InstallMsg m {kind, static_cast<std::uint8_t>(scene), static_cast<std::uint8_t>(index), object, destroy};
    if (post(m))
        return true;
    freeMsg(m);
    return false;
}

bool EngineBridge::installSample(int scene, int track, const dsp::SampleBuffer* buffer) noexcept
{
    if (buffer != nullptr)
        dsp::retain(buffer);
    return installRaw(InstallKind::Sample, scene, track, buffer, nullptr);
}

bool EngineBridge::installPoolSample(int index, const dsp::SampleBuffer* buffer) noexcept
{
    if (buffer != nullptr)
        dsp::retain(buffer);
    return installRaw(InstallKind::PoolSample, 0, index, buffer, nullptr);
}

bool EngineBridge::installPreview(const dsp::SampleBuffer* buffer) noexcept
{
    if (buffer != nullptr)
        dsp::retain(buffer);
    return installRaw(InstallKind::Preview, 0, 0, buffer, nullptr);
}

std::size_t EngineBridge::collect() // rt-ok: message thread
{
    serviceFx();
    return retired_.collect(block_.load(std::memory_order_acquire));
}

bool EngineBridge::sendFx(int slot, int type) // rt-ok: message thread (allocates and prepares the instance)
{
    auto e = engine_.fx().slot(slot).makeInstance(type);
    if (! e)
        return false;
    fxSent_[static_cast<std::size_t>(slot)] = {type, block_.load(std::memory_order_acquire)};
    return install(InstallKind::FxInstance, slot, type, std::move(e));
}

bool EngineBridge::prefetchFx(int slot, int type) // rt-ok: message thread
{
    if (slot < 0 || slot >= fxbank::kFxSlots || type < 0 || type >= 64)
        return false;
    const auto& p = engine_.fx().slot(slot);
    if (p.instances() != ::fx::Instances::OnDemand || type >= p.typeCount() || ((p.presentMask() >> type) & 1u) != 0)
        return false;
    const auto& sent = fxSent_[static_cast<std::size_t>(slot)];
    if (sent.type == type && block_.load(std::memory_order_acquire) < sent.block + kFxResendBlocks)
        return false;
    return sendFx(slot, type);
}

int EngineBridge::prefetchFxScene(const fxbank::FxSlotState& scene) // rt-ok: message thread
{
    int sent = 0;
    for (int s = 0; s < fxbank::kFxSlots; ++s)
    {
        const int t = scene.slot[static_cast<std::size_t>(s)].type;
        if (t >= 0)
            sent += prefetchFx(s, t) ? 1 : 0;
    }
    return sent;
}

int EngineBridge::serviceFx() // rt-ok: message thread
{
    int posted = 0;
    for (int s = 0; s < fxbank::kFxSlots; ++s)
    {
        const auto& p = engine_.fx().slot(s);
        if (p.instances() != ::fx::Instances::OnDemand)
            return 0; // one policy for the whole bank
        const int want = p.missing();
        if (want < 0)
            continue;
        posted += prefetchFx(s, want) ? 1 : 0;
    }
    // Fork (DESIGN-v2 §2b): an instrument lane switched to an effect it holds no instance of plays dry until this one
    // arrives (a block or two).
    for (int s = 0; s < fxbank::kInsertSlots; ++s)
    {
        const int want = engine_.instrumentFx().slot(s).missing();
        if (want < 0)
            continue;
        const auto& sent = instFxSent_[static_cast<std::size_t>(s)];
        if (sent.type == want && block_.load(std::memory_order_acquire) < sent.block + kFxResendBlocks)
            continue;
        posted += sendInstrumentFx(s, want) ? 1 : 0;
    }
    return posted;
}

bool EngineBridge::sendInstrumentFx(int slot, int type) // rt-ok: message thread (allocates and prepares the instance)
{
    auto e = engine_.instrumentFx().slot(slot).makeInstance(type);
    if (! e)
        return false;
    instFxSent_[static_cast<std::size_t>(slot)] = {type, block_.load(std::memory_order_acquire)};
    return install(InstallKind::FxInstance, kInstrumentFxSlot + slot, type, std::move(e));
}

// Fork 0.3.0: a live note on its way to the router; the tracker's phrase audition first. A release or a plain note
// on the track ends its audition phrase; a note asking for a phrase starts it instead of sounding itself.
bool EngineBridge::pushLive(Engine& e, const notes::LiveNote& n) noexcept // rt-ok: audio thread, no allocation
{
    auto& s = e.sequencer();
    if (n.velocity > 0 && n.phrase != notes::LiveNote::kNoPhrase && s.auditionPhrase(n))
        return true;
    if (n.pad < 0 && s.auditioning(n.track))
        s.auditionStop(n.track);
    return e.router().pushLive(n);
}

bool EngineBridge::postNote(const notes::LiveNote& n) noexcept
{
    if (notes_.push(n))
        return true;
    dropped_.fetch_add(1, std::memory_order_relaxed);
    return false;
}

void EngineBridge::freeMsg(const EngineMsg& m) noexcept
{
    if (const auto* i = std::get_if<InstallMsg>(&m))
    {
        if (i->kind == InstallKind::Sample || i->kind == InstallKind::Preview || i->kind == InstallKind::PoolSample)
        {
            if (i->object != nullptr)
                dsp::release(static_cast<const dsp::SampleBuffer*>(i->object));
        }
        else if (i->object != nullptr && i->destroy != nullptr)
            i->destroy(i->object);
    }
}

// ---- audio thread ----

// Fork, P3c: a queued song image started (the sequencer's swap count moved): the one before is retired, the queued one
// is the held song now.
void EngineBridge::rotateSongs(Engine& e) noexcept
{
    const auto swaps = e.sequencer().songSwaps();
    if (swaps == songSwaps_ || songNext_.object == nullptr)
    {
        songSwaps_ = swaps;
        return;
    }
    if (song_.object != nullptr)
    {
        if (! retired_.canRetire())
            return; // the next drain tries again
        retired_.retire(song_.object, song_.destroy, block_.load(std::memory_order_relaxed));
    }
    song_ = songNext_;
    songNext_ = {};
    songSwaps_ = swaps;
}

void EngineBridge::drain(Engine& e) noexcept
{
    block_.store(e.blocks(), std::memory_order_release);
    rotateSongs(e); // fork, P3c

    // D7: the FX instances the slots released last block, to be freed by collect().
    while (retired_.canRetire())
    {
        auto* old = e.fx().takeReleased();
        if (old == nullptr)
            break;
        retired_.retire(old, &destroyEffect, block_.load(std::memory_order_relaxed));
    }

    // Live notes first (latency): the router takes what fits its live share; the rest waits for the next block.
    if (hasPendingNote_)
    {
        pendingNote_.recordFrames = e.heardOffset(pendingNote_.timeNs);
        if (! pushLive(e, pendingNote_))
            deferred_.fetch_add(1, std::memory_order_relaxed);
        else
            hasPendingNote_ = false;
    }
    if (! hasPendingNote_)
    {
        notes::LiveNote n;
        while (notes_.pop(n))
        {
            n.recordFrames = e.heardOffset(n.timeNs);
            if (! pushLive(e, n))
            {
                pendingNote_ = n;
                hasPendingNote_ = true;
                deferred_.fetch_add(1, std::memory_order_relaxed);
                break;
            }
        }
    }

    int budget = kMaxPerBlock;
    if (hasPending_)
    {
        if (! apply(e, pending_))
        {
            deferred_.fetch_add(1, std::memory_order_relaxed);
            return;
        }
        hasPending_ = false;
        --budget;
    }
    EngineMsg m;
    while (budget-- > 0 && msgs_.pop(m))
        if (! apply(e, m))
        {
            pending_ = m;
            hasPending_ = true;
            deferred_.fetch_add(1, std::memory_order_relaxed);
            return;
        }
}

bool EngineBridge::apply(Engine& e, const EngineMsg& m) noexcept
{
    applied_.fetch_add(1, std::memory_order_relaxed);
    return std::visit(
        Overload {
            [&](const ParamMsg& p) noexcept {
                if (! applyParam(e, p.id, p.scope, p.value))
                    ignored_.fetch_add(1, std::memory_order_relaxed);
                return true;
            },
            [&](const LfoDestMsg& p) noexcept {
                applyLfoDestination(e, p.scope, p.dest);
                return true;
            },
            [&](const TransportCmd& c) noexcept {
                // Following a MIDI clock with IN START/STOP: only the clock's Start / Continue start the transport (the
                // domain shows PLAY armed, plan §9.3); STOP still stops it.
                if (e.midi().clockStarts() && (c.kind == TransportCmd::Play || c.kind == TransportCmd::Continue))
                {
                    ignored_.fetch_add(1, std::memory_order_relaxed);
                    return true;
                }
                e.transport().command(c);
                return true;
            },
            [&](const SwitchMsg& s) noexcept {
                applySwitch(e, s);
                return true;
            },
            [&](const FxMsg& f) noexcept {
                applyFx(e, f);
                return true;
            },
            [&](const ControlMsg& c) noexcept {
                applyControl(e, c);
                return true;
            },
            [&](const InstallMsg& i) noexcept { return applyInstall(e, i); },
        },
        m);
}

bool EngineBridge::swapHeld(Held& slot, const InstallMsg& m) noexcept
{
    if (slot.object != nullptr && ! retired_.canRetire())
        return false;
    if (slot.object != nullptr)
        retired_.retire(slot.object, slot.destroy, block_.load(std::memory_order_relaxed));
    slot = {m.object, m.destroy};
    return true;
}

bool EngineBridge::applyInstall(Engine& e, const InstallMsg& m) noexcept
{
    const int s = m.scene;
    const int i = m.index;
    switch (m.kind)
    {
        case InstallKind::Scene:
        {
            if (! retired_.canRetire())
                return false;
            if (m.object != nullptr)
                e.installScene(*static_cast<const scene::SceneImage*>(m.object));
            retired_.retire(m.object, m.destroy, block_.load(std::memory_order_relaxed)); // copied: done with it
            return true;
        }
        case InstallKind::Pattern:
        case InstallKind::Motion:
        {
            if (! validScene(s) || i < 0 || i >= core::kPatterns)
            {
                retired_.retire(m.object, m.destroy, block_.load(std::memory_order_relaxed));
                return true;
            }
            const bool pattern = m.kind == InstallKind::Pattern;
            auto& slot = (pattern ? patterns_ : motion_)[static_cast<std::size_t>(s)][static_cast<std::size_t>(i)];
            if (! swapHeld(slot, m))
                return false;
            if (pattern)
                e.sequencer().install(s, i, static_cast<const seq::PatternData*>(m.object));
            else
                e.motion().install(s, i, static_cast<const mod::MotionSet*>(m.object));
            return true;
        }
        case InstallKind::Sample:
            if (! validScene(s) || i < 0 || i >= kTracks)
            {
                if (m.object != nullptr)
                    dsp::release(static_cast<const dsp::SampleBuffer*>(m.object));
                return true;
            }
            e.setSample(s, i, static_cast<const dsp::SampleBuffer*>(m.object)); // adopts the poster's reference
            return true;
        case InstallKind::Song: // fork (tracker-first)
            rotateSongs(e); // a queued image that started is the held song before it is replaced
            if (! swapHeld(song_, m))
                return false;
            e.sequencer().installSong(static_cast<const seq::SongImage*>(m.object));
            if (m.object == nullptr && songNext_.object != nullptr) // tracker mode off: nothing stays queued
            {
                e.sequencer().queueSong(nullptr);
                songNext_ = {};
                songSwaps_ = e.sequencer().songSwaps();
            }
            return true;
        case InstallKind::SongNext: // fork, P3c
        {
            rotateSongs(e);
            if (! swapHeld(songNext_, m)) // a queued image that never started is retired
                return false;
            e.sequencer().queueSong(static_cast<const seq::SongImage*>(m.object));
            rotateSongs(e); // stopped: it is the song at once
            return true;
        }
        case InstallKind::Phrase: // fork (tracker)
        {
            if (s > 0) // fork 0.3.0 (Zxx): scene k + 1 = phrase k of instrument i (the all-phrases table)
            {
                if (i < 0 || i >= seq::kPhraseInstruments || s > seq::kPhrasesPerInstrument)
                {
                    if (m.object != nullptr)
                        retired_.retire(m.object, m.destroy, block_.load(std::memory_order_relaxed));
                    return true;
                }
                const int k = i * seq::kPhrasesPerInstrument + (s - 1);
                if (! swapHeld(phraseAll_[static_cast<std::size_t>(k)], m))
                    return false;
                e.sequencer().installPhraseAll(k, static_cast<const seq::PhraseImage*>(m.object));
                return true;
            }
            if (i < 0 || i >= seq::kPhraseInstruments)
            {
                if (m.object != nullptr)
                    retired_.retire(m.object, m.destroy, block_.load(std::memory_order_relaxed));
                return true;
            }
            if (! swapHeld(phrases_[static_cast<std::size_t>(i)], m))
                return false;
            e.sequencer().installPhrase(i, static_cast<const seq::PhraseImage*>(m.object));
            return true;
        }
        case InstallKind::PoolSample: // fork (tracker)
            if (i < 0 || i >= Engine::kPoolInstruments)
            {
                if (m.object != nullptr)
                    dsp::release(static_cast<const dsp::SampleBuffer*>(m.object));
                return true;
            }
            e.setPoolSample(i, static_cast<const dsp::SampleBuffer*>(m.object)); // adopts the poster's reference
            return true;
        case InstallKind::PoolSettings: // fork (tracker-first M2): copied, then the object retires
        {
            if (! retired_.canRetire())
                return false;
            if (m.object != nullptr && i >= 0 && i < Engine::kPoolInstruments)
                e.setPoolSettings(i, *static_cast<const voice::PoolSettings*>(m.object));
            retired_.retire(m.object, m.destroy, block_.load(std::memory_order_relaxed));
            return true;
        }
        case InstallKind::PoolPlugin: // fork, tracker-first M3: a pool instrument's hosted plug-in
        {
            if (i < 0 || i >= Engine::kPoolInstruments)
            {
                retired_.retire(m.object, m.destroy, block_.load(std::memory_order_relaxed));
                return true;
            }
            if (! swapHeld(poolPlugins_[static_cast<std::size_t>(i)], m))
                return false;
            e.setPoolPlugin(i, const_cast<sources::InstrumentSource*>( // lint-ok: the output track renders it
                                   static_cast<const sources::InstrumentSource*>(m.object)));
            return true;
        }
        case InstallKind::Preview:
        {
            const auto* buf = static_cast<const dsp::SampleBuffer*>(m.object);
            e.preview().install(buf); // the voice's head takes its own reference
            if (buf != nullptr)
                dsp::release(buf); // the poster's (RT-safe: the pool frees at refs 0 off the audio thread)
            return true;
        }
        case InstallKind::SliceMap:
        {
            if (! validScene(s) || i < 0 || i >= kTracks)
            {
                retired_.retire(m.object, m.destroy, block_.load(std::memory_order_relaxed));
                return true;
            }
            if (! swapHeld(slices_[static_cast<std::size_t>(s)][static_cast<std::size_t>(i)], m))
                return false;
            e.setSliceMap(s, i, static_cast<const voice::SliceMap*>(m.object));
            return true;
        }
        case InstallKind::Instrument:
        {
            if (! validScene(s) || i < 0 || i >= kTracks)
            {
                retired_.retire(m.object, m.destroy, block_.load(std::memory_order_relaxed));
                return true;
            }
            if (! swapHeld(instruments_[static_cast<std::size_t>(s)][static_cast<std::size_t>(i)], m))
                return false;
            e.setInstrument(s, i, const_cast<sources::InstrumentSource*>( // lint-ok: the track renders it
                                      static_cast<const sources::InstrumentSource*>(m.object)));
            return true;
        }
        case InstallKind::FxPlugin:
        {
            if (! validScene(s) || i < 0 || i >= fxbank::kFxSlots)
            {
                retired_.retire(m.object, m.destroy, block_.load(std::memory_order_relaxed));
                return true;
            }
            if (! swapHeld(fxPlugins_[static_cast<std::size_t>(s)][static_cast<std::size_t>(i)], m))
                return false;
            e.setFxPlugin(s, i,
                          const_cast<fxbank::FxPlugin*>( // lint-ok: the slot runs it
                              static_cast<const fxbank::FxPlugin*>(m.object)));
            return true;
        }
        case InstallKind::CaptureHub:
            if (! swapHeld(hub_, m))
                return false;
            // The hub is shared with the services (refcounted); the stage writes its ring.
            e.sampling().install(const_cast<core::capture::CaptureHub*>( // lint-ok: the stage writes the shared ring
                static_cast<const core::capture::CaptureHub*>(m.object)));
            return true;
        case InstallKind::Chain:
            if (! swapHeld(chain_, m))
                return false;
            e.setChainPlan(static_cast<const seq::ChainPlan*>(m.object));
            return true;
        case InstallKind::Arrangement:
            if (! swapHeld(arrangement_, m))
                return false;
            e.setArrangementPlan(static_cast<const seq::ArrangementPlan*>(m.object));
            return true;
        case InstallKind::FxInstance:
        {
            if (! retired_.canRetire())
                return false;
            auto* inst = const_cast<::fx::EffectBase*>( // lint-ok: the slot runs the instance it adopts
                static_cast<const ::fx::EffectBase*>(m.object));
            auto& bank = s >= kInstrumentFxSlot ? e.instrumentFx() : e.fx(); // fork: an instrument lane's
            if (auto* rejected = bank.adopt(s >= kInstrumentFxSlot ? s - kInstrumentFxSlot : s, i, inst))
                retired_.retire(rejected, m.destroy, block_.load(std::memory_order_relaxed));
            return true;
        }
    }
    return true;
}

void EngineBridge::applySwitch(Engine& e, const SwitchMsg& m) noexcept
{
    auto& sw = e.switcher();
    switch (m.op)
    {
        case SwitchOp::Request: sw.request(m.scene, m.pattern, m.flag); break;
        case SwitchOp::RequestAtPassEnd: sw.requestAtPassEnd(m.scene, m.pattern); break;
        case SwitchOp::Cancel: sw.cancel(); break;
        case SwitchOp::Queue: sw.applyQueue(m.value); break;
        case SwitchOp::Switchable: sw.setSwitchable(m.flag); break;
        case SwitchOp::Unit: sw.setUnit(static_cast<seq::SwitchUnit>(m.value)); break;
        case SwitchOp::Continue: sw.setContinue(m.flag); break;
        case SwitchOp::FollowSceneBpm: sw.setFollowSceneBpm(m.flag); break;
        case SwitchOp::SongMode: e.arranger().setSongMode(m.flag); break;
        case SwitchOp::ArrangerStart: e.arranger().startFrom(static_cast<int>(m.value)); break;
    }
}

void EngineBridge::applyFx(Engine& e, const FxMsg& m) noexcept
{
    switch (m.op)
    {
        case FxOp::Type: e.setFxType(m.scene, m.slot, m.type); break;
        case FxOp::Bypass: e.setFxBypass(m.scene, m.slot, m.value >= 0.5f); break;
        case FxOp::Knob: e.setFxKnob(m.scene, m.slot, m.type, m.index, m.value); break;
        case FxOp::Option: e.setFxOption(m.scene, m.slot, m.type, m.index, static_cast<int>(m.value)); break;
    }
}

void EngineBridge::applyControl(Engine& e, const ControlMsg& m) noexcept
{
    const int v = static_cast<int>(m.value);
    auto& smp = e.sampling();
    switch (m.id)
    {
        case ControlId::PadMode: e.router().setPadMode(static_cast<notes::PadMode>(v)); break;
        case ControlId::PadInstrument: e.router().setPadInstrument(m.a, v); break; // fork, P3 JAM
        case ControlId::SongLocate: e.sequencer().songLocate(v); break;            // fork, ARRANGER JUMP
        case ControlId::SelectedTrack: e.router().setSelected(m.a); break;
        case ControlId::Shift: e.router().setShift(m.flag); break;
        case ControlId::Erase: e.sequencer().setErase(m.a, m.flag); break;
        case ControlId::RecordArm: e.sequencer().setRecordArmed(m.flag); break;
        case ControlId::Metronome: e.transport().setMetronome(m.flag); break;
        case ControlId::MetronomeVolume: e.transport().setMetronomeVolume(v); break;
        case ControlId::Nudge: e.transport().setNudge(v); break;
        case ControlId::NudgeAmount: e.transport().setNudgeAmount(m.value); break;
        case ControlId::LfoSyncTable: e.lfos().setSyncTable(static_cast<model::lfo::SyncTable>(v)); break;
        case ControlId::OutputTrim: e.outputs().setOutputTrim(m.value); break;
        case ControlId::MasterLimiter: e.mixer().setGlobal(mix::GlobalParam::MasterLimiter, m.flag ? 1.0f : 0.0f); break;
        case ControlId::Monitor: e.outputs().set(mix::RoutingParam::Monitor, core::Scope::project(), m.flag ? 1.0f : 0.0f); break;
        case ControlId::MainKnob: e.outputs().set(mix::RoutingParam::MainKnob, core::Scope::project(), m.value); break;
        case ControlId::AfsDrive: e.analogFilter().setDrive(v); break;
        case ControlId::AfsPing: e.analogFilter().ping(); break;
        case ControlId::FxQuirkProfile: e.fx().setQuirkProfile(static_cast<std::uint32_t>(v)); break;
        case ControlId::FxMeteredSlot: e.fx().setMeteredSlot(v); break;
        case ControlId::FxRestartLfos: e.fx().setRestartLfosOnPlay(m.flag); break;
        case ControlId::RibbonMode: e.ribbon().setMode(static_cast<mod::RibbonMode>(v)); break;
        case ControlId::RibbonHold: e.ribbon().setHold(m.flag); break;
        case ControlId::RibbonApplyTo: e.ribbon().setApplyTo(static_cast<mod::RibbonApplyTo>(v)); break;
        case ControlId::RibbonStrip:
            if (e.xfader().stripEnabled()) // XFADER plays the strip instead of the ribbon (first: it wins over XY FX)
                e.xfader().onStrip(v, m.flag);
            else if (e.xyFx().stripEnabled()) // XY FX plays the strip instead of the ribbon
                e.xyFx().onStrip(v, m.flag);
            else
                e.ribbon().onStrip(v, m.flag);
            break;
        case ControlId::RibbonItemTarget:
        case ControlId::RibbonItemRange:
        {
            auto item = e.ribbon().item(m.a, m.b);
            if (m.id == ControlId::RibbonItemRange)
                (m.flag ? item.top01 : item.bottom01) = m.value;
            else
                item.target = v >= 0 && v < static_cast<int>(params::ParamId::Count_) ? static_cast<params::ParamId>(v)
                                                                                      : mod::kNoDest;
            e.ribbon().setItem(m.a, m.b, item);
            break;
        }
        case ControlId::SamplingSource: smp.setSource(v); break;
        case ControlId::SamplingThreshold: smp.setThreshold(v); break;
        case ControlId::SamplingLength: smp.setLengthBars(v); break;
        case ControlId::SamplingPreRoll: smp.setPreRollMs(v); break;
        case ControlId::SamplingQuantize: smp.setQuantize(v); break;
        case ControlId::SamplingLatency: smp.setInputLatency(v); break;
        case ControlId::SamplingScreen: smp.setScreenOpen(m.flag); break;
        case ControlId::SamplingRec: smp.rec(m.flag, m.a, m.b); break;
        case ControlId::SamplingDrop: smp.drop(m.a, m.b); break;
        case ControlId::MidiInEnable:
        case ControlId::MidiOutEnable:
            if (m.a < 4)
                e.midi().setEnable(m.id == ControlId::MidiOutEnable, static_cast<midi_rt::Enable>(m.a), m.flag);
            break;
        case ControlId::MidiInChannel: e.midi().setInChannel(m.a, v); break;
        case ControlId::MidiOutChannel: e.midi().setOutChannel(m.a, v); break;
        case ControlId::MidiSyncSource:
            e.midi().setSyncSource(static_cast<midi_rt::SyncSource>(v < 0 ? 0 : (v > 4 ? 4 : v)));
            break;
        case ControlId::MidiSyncPorts: e.midi().setSyncPorts(m.a, m.b); break;
        case ControlId::MidiUnitOutPorts: e.midi().setUnitOutPorts(static_cast<std::uint32_t>(v)); break;
        case ControlId::MidiClockLoss: e.midi().setClockLoss(v != 0 ? midi_rt::ClockLoss::Stop : midi_rt::ClockLoss::KeepTempo); break;
        case ControlId::MidiClockWhileStopped: e.midi().setClockWhileStopped(m.flag); break;
        case ControlId::MidiCcResend: e.midi().setCcResend(v != 0 ? midi_rt::CcResend::OnChange : midi_rt::CcResend::EveryTrigger); break;
        case ControlId::MidiNudgeReset: e.midi().resetNudge(); break;
        case ControlId::MidiBankProgram: e.midi().requestBankProgram(); break;
        case ControlId::PreviewGain: e.preview().setGain(m.value); break;
        case ControlId::LiveMode: smp.live().setMode(m.flag); break;
        case ControlId::LiveArm: smp.live().arm(m.a, m.b); break;
        case ControlId::LiveDisarm: smp.live().disarm(); break;
        case ControlId::LiveLength: smp.live().setLengthIndex(v); break;
        case ControlId::LiveLoopAfterRec: smp.live().setLoopAfterRec(m.flag); break;
        case ControlId::LiveNudge: smp.live().setNudge(v); break;
        case ControlId::LiveTakeReady: // fork: b = pool instrument + 1 (0 = the track's sample)
            smp.live().takeReady(m.a, static_cast<std::uint32_t>(m.value), m.b - 1);
            break;
        case ControlId::LiveUnload: smp.live().unload(m.a); break;
        case ControlId::MuteArm: e.switcher().armMute(m.a, v); break;
        case ControlId::Xfade:
            if (m.a < static_cast<int>(mix::XfField::Count))
                e.xfader().onField(static_cast<mix::XfField>(m.a), m.value);
            break;
        case ControlId::Xy:
            if (m.a < static_cast<int>(fxbank::XyField::Count))
                e.xyFx().onField(static_cast<fxbank::XyField>(m.a), m.value, m.b);
            break;
        case ControlId::Count: break;
    }
}
} // namespace engine::bridge
