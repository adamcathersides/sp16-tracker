#include "engine/bridge/EngineBridge.h"

#include "base/rt/CaptureHub.h"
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
        for (int p = 0; p < base::kPatterns; ++p)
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
            drop(slices_[static_cast<std::size_t>(s)][static_cast<std::size_t>(t)]);
        }
    engine_.sampling().install(nullptr);
    engine_.setChainPlan(nullptr);
    engine_.setArrangementPlan(nullptr);
    drop(hub_);
    drop(chain_);
    drop(arrangement_);
    retired_.collect(UINT64_MAX, 0);
}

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

std::size_t EngineBridge::collect() // rt-ok: message thread
{
    return retired_.collect(block_.load(std::memory_order_acquire));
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
        if (i->kind == InstallKind::Sample)
        {
            if (i->object != nullptr)
                dsp::release(static_cast<const dsp::SampleBuffer*>(i->object));
        }
        else if (i->object != nullptr && i->destroy != nullptr)
            i->destroy(i->object);
    }
}

// ---- audio thread ----

void EngineBridge::drain(Engine& e) noexcept
{
    block_.store(e.blocks(), std::memory_order_release);

    // Live notes first (latency): the router takes what fits its live share; the rest waits for the next block.
    if (hasPendingNote_)
    {
        if (! e.router().pushLive(pendingNote_))
            deferred_.fetch_add(1, std::memory_order_relaxed);
        else
            hasPendingNote_ = false;
    }
    if (! hasPendingNote_)
    {
        notes::LiveNote n;
        while (notes_.pop(n))
            if (! e.router().pushLive(n))
            {
                pendingNote_ = n;
                hasPendingNote_ = true;
                deferred_.fetch_add(1, std::memory_order_relaxed);
                break;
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
            if (! validScene(s) || i < 0 || i >= base::kPatterns)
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
        case InstallKind::CaptureHub:
            if (! swapHeld(hub_, m))
                return false;
            // The hub is shared with the services (refcounted); the stage writes its ring.
            e.sampling().install(const_cast<base::capture::CaptureHub*>( // lint-ok: the stage writes the shared ring
                static_cast<const base::capture::CaptureHub*>(m.object)));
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
        case ControlId::Monitor: e.outputs().set(mix::RoutingParam::Monitor, base::Scope::project(), m.flag ? 1.0f : 0.0f); break;
        case ControlId::MainKnob: e.outputs().set(mix::RoutingParam::MainKnob, base::Scope::project(), m.value); break;
        case ControlId::FxQuirkProfile: e.fx().setQuirkProfile(static_cast<std::uint32_t>(v)); break;
        case ControlId::FxMeteredSlot: e.fx().setMeteredSlot(v); break;
        case ControlId::FxRestartLfos: e.fx().setRestartLfosOnPlay(m.flag); break;
        case ControlId::RibbonMode: e.ribbon().setMode(static_cast<mod::RibbonMode>(v)); break;
        case ControlId::RibbonHold: e.ribbon().setHold(m.flag); break;
        case ControlId::RibbonApplyTo: e.ribbon().setApplyTo(static_cast<mod::RibbonApplyTo>(v)); break;
        case ControlId::RibbonStrip: e.ribbon().onStrip(v, m.flag); break;
        case ControlId::SamplingSource: smp.setSource(v); break;
        case ControlId::SamplingThreshold: smp.setThreshold(v); break;
        case ControlId::SamplingLength: smp.setLengthBars(v); break;
        case ControlId::SamplingPreRoll: smp.setPreRollMs(v); break;
        case ControlId::SamplingQuantize: smp.setQuantize(v); break;
        case ControlId::SamplingLatency: smp.setInputLatency(v); break;
        case ControlId::SamplingScreen: smp.setScreenOpen(m.flag); break;
        case ControlId::SamplingRec: smp.rec(m.flag, m.a, m.b); break;
        case ControlId::SamplingDrop: smp.drop(m.a, m.b); break;
        case ControlId::Count: break;
    }
}
} // namespace engine::bridge
