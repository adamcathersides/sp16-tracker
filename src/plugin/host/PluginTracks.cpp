#include "plugin/host/PluginTracks.h"

#include "base/Log.h"
#include "engine/bridge/EngineBridge.h"

namespace plugin::host
{
namespace
{
constexpr const char* kTag = "clap-tracks";
}

PluginTracks::PluginTracks(clap::DsoRegistry& registry, engine::bridge::EngineBridge& bridge, double sampleRate,
                           clap::HostInfo info)
    : registry_(registry), bridge_(bridge), sampleRate_(sampleRate), info_(std::move(info))
{
}

PluginTracks::~PluginTracks()
{
    for (auto& scene : slots_)
        for (auto& s : scene)
            if (s.node != nullptr)
            {
                s.node->release(); // the engine's reference, if any, goes with the bridge
                s.node = nullptr;
            }
}

bool PluginTracks::valid(int scene, int track) noexcept
{
    return scene >= 0 && scene < base::kScenes && track >= 0 && track < base::kTracks;
}

bool PluginTracks::mounted(int scene, int track) const noexcept
{
    return valid(scene, track) && at(scene, track).phase != Phase::Empty && ! at(scene, track).unmountWhenDown;
}

bool PluginTracks::live(int scene, int track) const noexcept
{
    return valid(scene, track) && at(scene, track).phase == Phase::Live;
}

bool PluginTracks::busy() const noexcept
{
    for (const auto& scene : slots_)
        for (const auto& s : scene)
            if (s.phase == Phase::Detaching)
                return true;
    return false;
}

adapters::PluginInstrument* PluginTracks::node(int scene, int track) noexcept
{
    return valid(scene, track) ? at(scene, track).node : nullptr;
}

base::Result<void> PluginTracks::mount(int scene, int track, const std::string& path, const std::string& pluginId,
                                       std::span<const std::byte> state)
{
    if (! valid(scene, track))
        return base::Result<void>::failure("No such track", std::to_string(scene) + "/" + std::to_string(track));
    // Check the plug-in can be created before the slot changes (the binary stays loaded in the registry).
    auto probe = clap::Instance::create(registry_, path, pluginId, clap::Role::Instrument, info_);
    if (! probe)
        return probe.error();
    probe.value().reset();
    unmount(scene, track);
    Slot& s = at(scene, track);
    if (s.phase == Phase::Detaching)
    {
        // The previous plug-in is still coming down: the new one waits for it (idle() brings it up).
        s.unmountWhenDown = false;
    }
    s.path = path;
    s.pluginId = pluginId;
    s.state.assign(state.begin(), state.end());
    if (s.phase == Phase::Empty)
        s.phase = Phase::Stored;
    if (s.phase == Phase::Stored && wanted(scene))
        bringUp(scene, track);
    return {};
}

void PluginTracks::unmount(int scene, int track)
{
    if (! valid(scene, track))
        return;
    Slot& s = at(scene, track);
    switch (s.phase)
    {
        case Phase::Empty: return;
        case Phase::Stored: s = Slot {}; return;
        case Phase::Live:
            s.unmountWhenDown = true;
            beginDown(scene, track, false);
            return;
        case Phase::Detaching:
            s.unmountWhenDown = true;
            s.ringOut = false;
            return;
    }
}

void PluginTracks::setScenes(int current, int queued)
{
    current_ = current;
    queued_ = queued;
    for (int sc = 0; sc < base::kScenes; ++sc)
        for (int t = 0; t < base::kTracks; ++t)
        {
            Slot& s = at(sc, t);
            if (wanted(sc) && s.phase == Phase::Stored)
                bringUp(sc, t);
            else if (wanted(sc) && s.phase == Phase::Detaching && ! s.unmountWhenDown && ! s.detachAsked)
                s.phase = Phase::Live; // back before it rang out: still whole and installed
            else if (! wanted(sc) && s.phase == Phase::Live)
                beginDown(sc, t, true);
        }
}

void PluginTracks::bringUp(int scene, int track)
{
    Slot& s = at(scene, track);
    auto made = clap::Instance::create(registry_, s.path, s.pluginId, clap::Role::Instrument, info_);
    if (! made)
    {
        lastError_ = made.error().message;
        APP_LOG_WARN(kTag, "%d/%d %s: %s", scene, track, s.pluginId.c_str(), made.error().detail.c_str());
        return;
    }
    auto& inst = *made.value();
    if (! s.state.empty())
        if (auto r = inst.loadState(s.state); ! r)
            APP_LOG_WARN(kTag, "%d/%d %s: state not restored: %s", scene, track, s.pluginId.c_str(),
                         r.error().message.c_str());
    if (auto r = inst.activate(sampleRate_); ! r)
    {
        lastError_ = r.error().message;
        return;
    }
    inst.clearDirty();
    auto* node = new adapters::PluginInstrument(std::move(made.value()));
    if (! node->installInto(bridge_, scene, track))
    {
        lastError_ = "The engine is busy";
        node->release();
        return;
    }
    s.node = node;
    s.phase = Phase::Live;
}

void PluginTracks::beginDown(int scene, int track, bool ringOut)
{
    Slot& s = at(scene, track);
    if (s.node == nullptr)
        return;
    // The state now, while the instance is whole (a plug-in may stop answering once detached).
    if (s.node->instance().stateDirty() || s.state.empty())
        if (auto st = s.node->instance().saveState(); st)
            s.state = std::move(st.value());
    s.phase = Phase::Detaching;
    s.ringOut = ringOut;
    s.downTimed = false;
    s.detachAsked = false;
    if (! ringOut || ! s.node->instance().processingNow())
        stepDown(scene, track, 0);
}

bool PluginTracks::stepDown(int scene, int track, std::uint32_t nowMs)
{
    Slot& s = at(scene, track);
    if (s.ringOut && s.node->instance().processingNow())
    {
        if (! s.downTimed)
        {
            s.downTimed = true;
            s.downSinceMs = nowMs;
        }
        if (nowMs - s.downSinceMs < kTailWaitMs)
            return false; // still ringing out
    }
    s.detachAsked = true;
    if (! s.node->instance().detach())
        return false; // the audio thread lets go at its next render
    if (! bridge_.installRaw(engine::bridge::InstallKind::Instrument, scene, track, nullptr, nullptr))
        return false; // queue full: try again next frame
    s.node->release(); // the engine's reference is released by collect() after the grace period
    s.node = nullptr;
    s.phase = Phase::Stored;
    if (s.unmountWhenDown)
        s = Slot {};
    else if (wanted(scene))
        bringUp(scene, track); // wanted again meanwhile
    return true;
}

void PluginTracks::idle(std::uint32_t nowMs)
{
    for (int sc = 0; sc < base::kScenes; ++sc)
        for (int t = 0; t < base::kTracks; ++t)
        {
            Slot& s = at(sc, t);
            if (s.phase == Phase::Detaching)
                stepDown(sc, t, nowMs);
            if (s.node != nullptr)
                s.node->instance().idle(nowMs);
        }
    bridge_.collect();
}

base::Result<std::vector<std::byte>> PluginTracks::state(int scene, int track)
{
    if (! mounted(scene, track))
        return base::Result<std::vector<std::byte>>::failure("No plug-in on this track");
    Slot& s = at(scene, track);
    if (s.node != nullptr && s.phase == Phase::Live)
    {
        auto st = s.node->instance().saveState();
        if (st)
            s.state = st.value();
        return st;
    }
    return s.state;
}
} // namespace plugin::host
