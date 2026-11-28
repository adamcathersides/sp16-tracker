#include "app/PluginHost.h"

#include "base/Log.h"
#include "domain/FxEdits.h"
#include "domain/PluginState.h"
#include "edit/CommandBus.h"
#include "model/Project.h"
#include "plugin/clap/StateFiles.h"
#include "plugin/host/PluginRef.h"

namespace app
{
namespace
{
std::unique_ptr<plugin::scan::Scanner> runScan(const plugin::scan::ScanOptions& options,
                                               const std::vector<std::string>& dirs)
{
    auto s = std::make_unique<plugin::scan::Scanner>(options);
    if (! options.cacheFile.empty())
        (void) s->loadCache(); // a missing or stale cache only costs probes
    s->scanAll(dirs);
    if (! options.cacheFile.empty())
        if (auto saved = s->saveCache(); ! saved)
            APP_LOG_WARN("plugin", "scan cache: %s", saved.error().message.c_str());
    return s;
}
} // namespace

PluginHost::PluginHost(plugin::clap::DsoRegistry& registry, engine::bridge::EngineBridge& bridge, double sampleRate,
                       edit::CommandBus& bus, BundleDir bundle, Options options)
    : bus_(bus), bundle_(std::move(bundle)), opt_(std::move(options)), tracks_(registry, bridge, sampleRate),
      fx_(registry, bridge, sampleRate)
{
}

PluginHost::~PluginHost()
{
    if (worker_.joinable())
        worker_.join();
}

std::filesystem::path PluginHost::storeDir() const
{
    const auto b = bundle_ ? bundle_() : std::filesystem::path {};
    return b.empty() ? b : b / "plugins";
}

void PluginHost::startScan()
{
    if (scanner_ != nullptr || worker_.joinable())
        return;
    APP_LOG_INFO("plugin", "scanning %zu CLAP folder(s)", opt_.searchPaths.size());
    if (! opt_.background)
    {
        scanner_ = runScan(opt_.scan, opt_.searchPaths);
        ++scanGeneration_;
        return;
    }
    scanDone_ = false;
    worker_ = std::thread([this, options = opt_.scan, dirs = opt_.searchPaths] {
        auto s = runScan(options, dirs);
        const std::lock_guard lock(scanMutex_);
        scanned_ = std::move(s);
        scanDone_ = true;
    });
}

void PluginHost::adoptScan()
{
    if (! worker_.joinable() || ! scanDone_)
        return;
    worker_.join();
    const std::lock_guard lock(scanMutex_);
    scanner_ = std::move(scanned_);
    ++scanGeneration_;
    std::size_t usable = 0;
    for (const auto& f : scanner_->files())
        usable += f.blocked.empty() ? f.plugins.size() : 0;
    APP_LOG_INFO("plugin", "scan: %zu binaries, %zu plug-ins usable", scanner_->files().size(), usable);
}

void PluginHost::rescan()
{
    if (worker_.joinable())
        return; // one is running
    scanner_.reset();
    startScan();
}

void PluginHost::reconcile()
{
    const auto& project = bus_.project();
    const auto dir = storeDir();
    const plugin::clap::StateStore store(dir.string());
    for (int s = 0; s < base::kScenes; ++s)
        for (int t = 0; t < base::kTracks; ++t)
        {
            const auto& track = project.scenes[static_cast<std::size_t>(s)].tracks[static_cast<std::size_t>(t)];
            const bool wanted = track.type == model::TrackType::Plugin && ! track.plugin.id.empty();
            auto& m = mounted_[static_cast<std::size_t>(s)][static_cast<std::size_t>(t)];
            if (! wanted)
            {
                if (! m.id.empty())
                {
                    tracks_.unmount(s, t);
                    m = {};
                }
                continue;
            }
            if (m.id == track.plugin.id && m.state == track.plugin.state && (! m.failed || m.scan == scanGeneration_))
            {
                if (! m.failed && m.bypass != track.plugin.bypass) // BYPASS alone: the live plug-in stays
                {
                    tracks_.setBypass(s, t, track.plugin.bypass);
                    m.bypass = track.plugin.bypass;
                }
                continue;
            }
            if (scanner_ == nullptr)
                startScan(); // in the background: the slot waits for it
            if (scanner_ == nullptr)
                continue;
            plugin::host::PluginRef ref;
            ref.pluginId = track.plugin.id;
            ref.stateFile = track.plugin.state;
            ref.bypass = track.plugin.bypass;
            auto r = tracks_.mount(s, t, ref, *scanner_, store);
            m = {track.plugin.id, track.plugin.state, ! r, scanGeneration_, track.plugin.bypass};
            if (! r)
            {
                tracks_.unmount(s, t);
                lastError_ = r.error().message;
                APP_LOG_WARN("plugin", "scene %d track %d: %s: %s", s + 1, t + 1, track.plugin.id.c_str(),
                             lastError_.c_str());
            }
            else if (! tracks_.lastError().empty() && ! track.plugin.state.empty())
                APP_LOG_WARN("plugin", "scene %d track %d: state %s: %s", s + 1, t + 1, track.plugin.state.c_str(),
                             tracks_.lastError().c_str());
        }
    reconcileFx(store);
}

void PluginHost::reconcileFx(const plugin::clap::StateStore& store)
{
    const auto& project = bus_.project();
    for (int s = 0; s < base::kScenes; ++s)
        for (int e = 0; e < engine::fxbank::kFxSlots; ++e)
        {
            int slot = 0, track = 0;
            domain::fxSlotOfEngine(e, slot, track);
            const auto& fx = domain::fxSlotOf(project, slot, s, track);
            const bool wanted = fx.type == model::EffectType::Plugin && ! fx.plugin.id.empty();
            auto& m = mountedFx_[static_cast<std::size_t>(s)][static_cast<std::size_t>(e)];
            if (! wanted)
            {
                if (! m.id.empty())
                {
                    if (m.id == fx.plugin.id) // the slot changed type: it keeps the plug-in, with its state of now
                        keepFxState(s, e, slot, track, store);
                    fx_.unmount(s, e);
                    m = {};
                }
                continue;
            }
            if (m.id == fx.plugin.id && m.state == fx.plugin.state && (! m.failed || m.scan == scanGeneration_))
                continue;
            if (scanner_ == nullptr)
                startScan(); // in the background: the slot waits for it
            if (scanner_ == nullptr)
                continue;
            plugin::host::PluginRef ref;
            ref.pluginId = fx.plugin.id;
            ref.pathHint = fx.plugin.path;
            ref.stateFile = fx.plugin.state;
            auto r = fx_.mount(s, e, ref, *scanner_, store);
            m = {fx.plugin.id, fx.plugin.state, ! r, scanGeneration_};
            if (! r)
            {
                fx_.unmount(s, e);
                lastError_ = r.error().message;
                APP_LOG_WARN("plugin", "scene %d FX slot %d: %s: %s", s + 1, e, fx.plugin.id.c_str(),
                             lastError_.c_str());
            }
        }
}

void PluginHost::keepFxState(int scene, int engineSlot, int slot, int track, const plugin::clap::StateStore& store)
{
    if (! fx_.live(scene, engineSlot) || storeDir().empty())
        return; // stored state is what the project already names (no bundle yet: in memory only, as autosave)
    auto st = fx_.state(scene, engineSlot);
    if (! st || st.value().empty())
        return;
    std::error_code ec;
    std::filesystem::create_directories(storeDir(), ec);
    if (auto id = store.put(st.value()); id)
        domain::recordFxPluginState(bus_, slot, scene, track, id.value());
}

void PluginHost::recordFxStates()
{
    for (int s = 0; s < base::kScenes; ++s)
        for (int e = 0; e < engine::fxbank::kFxSlots; ++e)
        {
            auto& m = mountedFx_[static_cast<std::size_t>(s)][static_cast<std::size_t>(e)];
            if (m.id.empty() || m.failed)
                continue;
            const auto ref = fx_.ref(s, e);
            if (! ref || ref->stateFile.empty() || ref->stateFile == m.state)
                continue;
            m.state = ref->stateFile; // before the project changes: not a reason to mount again
            int slot = 0, track = 0;
            domain::fxSlotOfEngine(e, slot, track);
            domain::recordFxPluginState(bus_, slot, s, track, ref->stateFile);
        }
}

int PluginHost::save(bool settle)
{
    return saveInto(storeDir(), settle);
}

int PluginHost::saveInto(const std::filesystem::path& dir, bool settle)
{
    if (dir.empty())
        return 0; // no bundle yet: the states stay in memory
    std::error_code ec;
    std::filesystem::create_directories(dir, ec);
    const plugin::clap::StateStore store(dir.string());
    auto written = tracks_.saveDirty(store, settle);
    if (! written)
    {
        lastError_ = written.error().message;
        APP_LOG_WARN("plugin", "saving states: %s", lastError_.c_str());
    }
    auto writtenFx = fx_.saveDirty(store);
    if (! writtenFx)
    {
        lastError_ = writtenFx.error().message;
        APP_LOG_WARN("plugin", "saving FX states: %s", lastError_.c_str());
    }
    recordFxStates();
    for (int s = 0; s < base::kScenes; ++s)
        for (int t = 0; t < base::kTracks; ++t)
        {
            auto& m = mounted_[static_cast<std::size_t>(s)][static_cast<std::size_t>(t)];
            if (m.id.empty() || m.failed)
                continue;
            const auto ref = tracks_.ref(s, t);
            if (! ref || ref->stateFile.empty() || ref->stateFile == m.state)
                continue;
            const auto& track = bus_.project().scenes[static_cast<std::size_t>(s)].tracks[static_cast<std::size_t>(t)];
            // The project changed since the last frame (a save right after CREATE NEW / OPEN): not this slot's now.
            if (track.type != model::TrackType::Plugin || track.plugin.id != m.id)
                continue;
            m.state = ref->stateFile; // before the project changes: not a reason to mount again
            domain::plugins::recordPluginState(bus_, s, t, ref->stateFile);
        }
    return (written ? written.value() : 0) + (writtenFx ? writtenFx.value() : 0);
}

int PluginHost::saveFor(const std::filesystem::path& bundle)
{
    const auto current = storeDir();
    const auto target = bundle.empty() ? current : bundle / "plugins";
    const int written = saveInto(current.empty() ? target : current, true);
    if (current.empty() || target.empty() || target == current)
        return written;
    // Another bundle: what the project names comes along from the open one's store (identical states once).
    std::error_code ec;
    std::filesystem::create_directories(target, ec);
    const plugin::clap::StateStore from(current.string()), to(target.string());
    for (const auto& scene : bus_.project().scenes)
        for (const auto& track : scene.tracks)
        {
            const auto& id = track.plugin.state;
            if (track.type != model::TrackType::Plugin || id.empty() || std::filesystem::exists(to.pathOf(id), ec))
                continue;
            auto bytes = from.get(id);
            auto put = bytes ? to.put(bytes.value()) : base::Result<std::string>(bytes.error());
            if (! put)
            {
                lastError_ = put.error().message;
                APP_LOG_WARN("plugin", "state %s into %s: %s", id.c_str(), target.string().c_str(), lastError_.c_str());
            }
        }
    return written;
}

void PluginHost::frame(std::uint32_t nowMs, int currentScene, int queuedScene)
{
    adoptScan();
    tracks_.setScenes(currentScene, queuedScene);
    fx_.setScenes(currentScene, queuedScene);
    reconcile();
    fx_.idle(nowMs);
    tracks_.idle(nowMs); // and the bridge's collect
    if (nowMs - savedMs_ >= opt_.autosaveMs)
    {
        savedMs_ = nowMs;
        save();
    }
}
} // namespace app
