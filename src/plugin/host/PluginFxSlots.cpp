#include "plugin/host/PluginFxSlots.h"

#include "plugin/clap/StateFiles.h"
#include "plugin/scan/Scanner.h"

#include "base/Log.h"
#include "engine/bridge/EngineBridge.h"

namespace plugin::host
{
namespace
{
constexpr const char* kTag = "clap-fx";
}

PluginFxSlots::PluginFxSlots(clap::DsoRegistry& registry, engine::bridge::EngineBridge& bridge, double sampleRate,
                             clap::HostInfo info)
    : registry_(registry), bridge_(bridge), sampleRate_(sampleRate), info_(std::move(info)),
      slots_(static_cast<std::size_t>(base::kScenes * kSlots))
{
}

PluginFxSlots::~PluginFxSlots()
{
    for (auto& s : slots_)
    {
        s.controls.reset();
        s.screen.reset();
        if (s.node != nullptr)
        {
            s.node->release(); // the engine's reference, if any, goes with the bridge
            s.node = nullptr;
        }
    }
}

bool PluginFxSlots::valid(int scene, int slot) noexcept
{
    return scene >= 0 && scene < base::kScenes && slot >= 0 && slot < kSlots;
}

void PluginFxSlots::reset(Slot& s)
{
    const std::uint64_t g = s.generation;
    s = Slot{};
    s.generation = g;
}

bool PluginFxSlots::mounted(int scene, int slot) const noexcept
{
    return valid(scene, slot) && at(scene, slot).phase != Phase::Empty && ! at(scene, slot).unmountWhenDown;
}

bool PluginFxSlots::live(int scene, int slot) const noexcept
{
    return valid(scene, slot) && at(scene, slot).phase == Phase::Live;
}

bool PluginFxSlots::busy() const noexcept
{
    for (const auto& s : slots_)
        if (s.phase == Phase::Down)
            return true;
    return false;
}

adapters::PluginEffect* PluginFxSlots::node(int scene, int slot) noexcept
{
    return valid(scene, slot) ? at(scene, slot).node : nullptr;
}

clap::RemoteControls* PluginFxSlots::controls(int scene, int slot) noexcept
{
    return live(scene, slot) ? at(scene, slot).controls.get() : nullptr;
}

clap::PluginScreen* PluginFxSlots::screen(int scene, int slot) noexcept
{
    return live(scene, slot) ? at(scene, slot).screen.get() : nullptr;
}

std::uint64_t PluginFxSlots::generation(int scene, int slot) const noexcept
{
    return valid(scene, slot) ? at(scene, slot).generation : 0;
}

base::Result<void> PluginFxSlots::mount(int scene, int slot, const std::string& path, const std::string& pluginId,
                                        std::span<const std::byte> state)
{
    if (! valid(scene, slot))
        return base::Result<void>::failure("No such FX slot", std::to_string(scene) + "/" + std::to_string(slot));
    // Check the plug-in can be created as an effect before the slot changes (the binary stays loaded in the registry).
    auto probe = clap::Instance::create(registry_, path, pluginId, clap::Role::Effect, info_);
    if (! probe)
        return probe.error();
    probe.value().reset();
    unmount(scene, slot);
    Slot& s = at(scene, slot);
    if (s.phase == Phase::Down)
        s.unmountWhenDown = false; // the previous plug-in is still being uninstalled: the new one follows it
    s.path = path;
    s.pluginId = pluginId;
    s.state.assign(state.begin(), state.end());
    s.stateFile.clear();
    s.presetRef.clear();
    s.stateUnsaved = ! s.state.empty();
    if (s.phase == Phase::Empty)
        s.phase = Phase::Stored;
    if (s.phase == Phase::Stored && wanted(scene))
        bringUp(scene, slot);
    return {};
}

base::Result<void> PluginFxSlots::mount(int scene, int slot, const PluginRef& ref, const scan::Scanner& scanner,
                                        const clap::StateStore& store)
{
    auto path = resolveBinary(ref, scanner);
    if (! path)
        return path.error();
    std::vector<std::byte> state;
    std::string stateError;
    if (! ref.stateFile.empty())
    {
        if (auto st = store.get(ref.stateFile); st)
            state = std::move(st.value());
        else
            stateError = st.error().message;
    }
    if (auto r = mount(scene, slot, path.value(), ref.pluginId, state); ! r)
        return r;
    Slot& s = at(scene, slot);
    s.presetRef = ref.presetRef;
    if (stateError.empty())
    {
        s.stateFile = ref.stateFile;
        s.stateUnsaved = false; // what the store holds
    }
    else
    {
        lastError_ = stateError;
        APP_LOG_WARN(kTag, "%d/%d %s: %s (%s): defaults", scene, slot, ref.pluginId.c_str(), stateError.c_str(),
                     ref.stateFile.c_str());
    }
    return {};
}

std::optional<PluginRef> PluginFxSlots::ref(int scene, int slot) const
{
    if (! mounted(scene, slot))
        return std::nullopt;
    const Slot& s = at(scene, slot);
    PluginRef r;
    r.pluginId = s.pluginId;
    r.pathHint = s.path;
    r.presetRef = s.presetRef;
    r.stateFile = s.stateFile;
    return r;
}

base::Result<int> PluginFxSlots::saveDirty(const clap::StateStore& store)
{
    int written = 0;
    for (int sc = 0; sc < base::kScenes; ++sc)
        for (int sl = 0; sl < kSlots; ++sl)
        {
            if (! mounted(sc, sl))
                continue;
            Slot& s = at(sc, sl);
            if (s.node != nullptr && s.phase == Phase::Live && s.node->instance().stateDirty())
                if (auto st = s.node->instance().saveState(); st)
                {
                    s.state = std::move(st.value());
                    s.node->instance().clearDirty();
                    s.stateUnsaved = true;
                }
            if (! s.stateUnsaved || s.state.empty())
                continue;
            auto id = store.put(s.state);
            if (! id)
                return id.error();
            s.stateFile = id.value();
            s.stateUnsaved = false;
            ++written;
        }
    return written;
}

void PluginFxSlots::unmount(int scene, int slot)
{
    if (! valid(scene, slot))
        return;
    Slot& s = at(scene, slot);
    switch (s.phase)
    {
    case Phase::Empty:
        return;
    case Phase::Stored:
        reset(s);
        return;
    case Phase::Live:
        s.unmountWhenDown = true;
        beginDown(scene, slot);
        return;
    case Phase::Down:
        s.unmountWhenDown = true;
        return;
    }
}

void PluginFxSlots::setScenes(int current, int queued)
{
    current_ = current;
    queued_ = queued;
    for (int sc = 0; sc < base::kScenes; ++sc)
        for (int sl = 0; sl < kSlots; ++sl)
        {
            const Slot& s = at(sc, sl);
            if (wanted(sc) && s.phase == Phase::Stored)
                bringUp(sc, sl);
            else if (! wanted(sc) && s.phase == Phase::Live)
                beginDown(sc, sl);
        }
}

void PluginFxSlots::bringUp(int scene, int slot)
{
    Slot& s = at(scene, slot);
    auto made = clap::Instance::create(registry_, s.path, s.pluginId, clap::Role::Effect, info_);
    if (! made)
    {
        lastError_ = made.error().message;
        APP_LOG_WARN(kTag, "%d/%d %s: %s", scene, slot, s.pluginId.c_str(), made.error().detail.c_str());
        return;
    }
    auto& inst = *made.value();
    if (! s.state.empty())
        if (auto r = inst.loadState(s.state); ! r)
            APP_LOG_WARN(kTag, "%d/%d %s: state not restored: %s", scene, slot, s.pluginId.c_str(),
                         r.error().message.c_str());
    if (auto r = inst.activate(sampleRate_); ! r)
    {
        lastError_ = r.error().message;
        return;
    }
    inst.clearDirty();
    auto* node = new adapters::PluginEffect(std::move(made.value()));
    if (! node->installInto(bridge_, scene, slot))
    {
        lastError_ = "The engine is busy";
        node->release();
        return;
    }
    s.node = node;
    s.controls = std::make_unique<clap::RemoteControls>(node->instance());
    s.screen = std::make_unique<clap::PluginScreen>(node->instance());
    s.phase = Phase::Live;
    ++s.generation;
}

void PluginFxSlots::beginDown(int scene, int slot)
{
    Slot& s = at(scene, slot);
    if (s.node == nullptr)
        return;
    // The state now, while the instance is whole.
    if (s.node->instance().stateDirty() || s.state.empty())
        if (auto st = s.node->instance().saveState(); st)
        {
            s.state = std::move(st.value());
            s.stateUnsaved = true;
        }
    s.controls.reset(); // the GUI's handles go first (the screen closes on the main thread)
    s.screen.reset();
    ++s.generation;
    s.phase = Phase::Down;
    stepDown(scene, slot);
}

bool PluginFxSlots::stepDown(int scene, int slot)
{
    Slot& s = at(scene, slot);
    // The engine stops it on the audio thread as it lets go of it (it was dropped at the scene switch if it is not the
    // current scene's); the bridge releases the engine's reference once retired.
    if (! bridge_.installRaw(engine::bridge::InstallKind::FxPlugin, scene, slot, nullptr, nullptr))
        return false; // queue full: try again next frame
    s.node->release();
    s.node = nullptr;
    s.phase = Phase::Stored;
    if (s.unmountWhenDown)
        reset(s);
    else if (wanted(scene))
        bringUp(scene, slot); // wanted again meanwhile
    return true;
}

void PluginFxSlots::idle(std::uint32_t nowMs)
{
    for (int sc = 0; sc < base::kScenes; ++sc)
        for (int sl = 0; sl < kSlots; ++sl)
        {
            Slot& s = at(sc, sl);
            if (s.phase == Phase::Down)
                stepDown(sc, sl);
            if (s.node == nullptr)
                continue;
            s.node->instance().idle(nowMs);
            s.node->refresh(); // a restart may have changed the plug-in's latency
            if (s.controls)
                s.controls->idle(nowMs);
        }
}

base::Result<std::vector<std::byte>> PluginFxSlots::state(int scene, int slot)
{
    if (! mounted(scene, slot))
        return base::Result<std::vector<std::byte>>::failure("No plug-in in this FX slot");
    Slot& s = at(scene, slot);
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
