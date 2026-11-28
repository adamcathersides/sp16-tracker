// BROWSE (browse/Commands.md, LIB-001…018): the library tree of the app's SampleLibrary flattened into view "browse",
// the preview through the SampleHost's PreviewService (installed into the engine's preview voice), loads through
// TrackSamples::loadFile and domain/SampleEdits (one undo step), unload. Listings are read synchronously
// (SampleLibrary::listNow): a folder opens in the frame it is asked for.
#include "app/views/track/TrackShared.h"

#include "app/EngineHost.h"
#include "app/SampleHost.h"
#include "domain/SampleEdits.h"
#include "gui/core/Popup.h"
#include "gui/core/ScreenHost.h"
#include "gui/screens/browse/BrowseView.h"
#include "model/Project.h"

#include <algorithm>
#include <cmath>
#include <cstdio>
#include <filesystem>
#include <memory>
#include <string>
#include <system_error>
#include <vector>

namespace app::track
{
namespace
{
namespace fs = std::filesystem;
namespace lib = services::library;
using Row = gui::TreeRowModel;

enum Setting : int
{
    kFilterType,
    kSort,
    kPreview,
    kPreviewVolume,
    kLoadTo
};
enum LoadTo : int
{
    kToTrack,
    kToSlices,
    kFolderToTracks
};

struct Node
{
    std::string name, alias;
    fs::path file;
    int level = 0;
    bool folder = false, open = false, message = false, removable = false, readable = true;
    float seconds = 0;
};

struct BrowsePart : std::enable_shared_from_this<BrowsePart>
{
    explicit BrowsePart(Shared& s) : sh(s) {}
    Shared& sh;
    std::vector<Node> nodes;
    std::vector<Row> rows;
    std::vector<gui::screens::BrowseRowInfo> info;
    gui::screens::BrowseView view;
    std::string freeSpace;
    int focus = -1;
    lib::SortOrder sort = lib::SortOrder::AToZ;
    int loadTo = kToTrack;
    // The load in flight: its row, scene and track (−1 = none).
    int loadingRow = -1, loadingScene = -1, loadingTrack = -1;
    int pendingLoads = 0;

    SampleHost* host() const noexcept { return sh.ctx.samples; }
    lib::SampleLibrary& library() const noexcept { return host()->library(); }
    bool validRow(int i) const noexcept { return i >= 0 && i < static_cast<int>(nodes.size()); }

    static Node nodeOf(const lib::Entry& e, int level)
    {
        Node n;
        n.name = e.name;
        n.alias = e.aliasPath;
        n.file = e.file;
        n.level = level;
        n.folder = e.folder;
        n.removable = e.removable;
        n.readable = e.readable;
        n.seconds = e.rate > 0 && e.frames > 0 ? static_cast<float>(static_cast<double>(e.frames) / e.rate) : 0.0f;
        return n;
    }

    void roots()
    {
        nodes.clear();
        for (const auto& e : library().listNow("", sort))
            nodes.push_back(nodeOf(e, 0));
        focus = -1;
    }

    void expand(int i)
    {
        if (! validRow(i) || ! nodes[static_cast<std::size_t>(i)].folder || nodes[static_cast<std::size_t>(i)].open)
            return;
        auto& n = nodes[static_cast<std::size_t>(i)];
        n.open = true;
        std::vector<Node> children;
        for (const auto& e : library().listNow(n.alias, sort))
            children.push_back(nodeOf(e, n.level + 1));
        if (children.empty())
        {
            Node empty;
            empty.name = "Empty";
            empty.level = n.level + 1;
            empty.message = true;
            children.push_back(std::move(empty));
        }
        nodes.insert(nodes.begin() + i + 1, std::make_move_iterator(children.begin()),
                     std::make_move_iterator(children.end()));
    }

    void collapse(int i)
    {
        if (! validRow(i))
            return;
        auto& n = nodes[static_cast<std::size_t>(i)];
        n.open = false;
        auto end = nodes.begin() + i + 1;
        while (end != nodes.end() && end->level > n.level)
            ++end;
        nodes.erase(nodes.begin() + i + 1, end);
    }

    int find(std::string_view alias) const noexcept
    {
        for (std::size_t i = 0; i < nodes.size(); ++i)
            if (nodes[i].alias == alias)
                return static_cast<int>(i);
        return -1;
    }

    // The track's assigned file, as an alias path ("" = none).
    std::string assignedPath(int scene, int track) const
    {
        const auto& p = sh.project();
        const auto& id = p.scenes[static_cast<std::size_t>(scene)].tracks[static_cast<std::size_t>(track)].playback.sample;
        if (id.empty())
            return {};
        const auto* ref = p.sample(id);
        return ref != nullptr ? ref->path : std::string {};
    }

    // browse.open: the roots, then down to the track's file (LIB-018).
    void open(int track)
    {
        roots();
        const std::string path = assignedPath(sh.scene(), track & (base::kTracks - 1));
        int target = -1;
        for (std::size_t at = path.find('/'); ! path.empty(); at = path.find('/', at + 1))
        {
            const int i = find(std::string_view(path).substr(0, at));
            if (at == std::string::npos)
            {
                target = i;
                break;
            }
            if (i >= 0)
                expand(i);
        }
        if (target >= 0)
        {
            view.focusRow = target;
            ++view.focusSerial;
            focusRow(target);
        }
    }

    void focusRow(int i)
    {
        focus = i;
        freeSpace.clear();
        if (! validRow(i))
            return;
        const auto& alias = nodes[static_cast<std::size_t>(i)].alias;
        const auto* loc = library().findLocation(std::string_view(alias).substr(0, alias.find('/')));
        if (loc == nullptr)
            return;
        std::error_code ec;
        const auto space = fs::space(loc->root, ec);
        if (ec)
            return;
        char buf[32];
        const double gb = static_cast<double>(space.available) / (1024.0 * 1024.0 * 1024.0);
        if (gb >= 1.0)
            std::snprintf(buf, sizeof buf, "%.1f GB FREE", gb);
        else
            std::snprintf(buf, sizeof buf, "%d MB FREE", static_cast<int>(gb * 1024.0));
        freeSpace = buf;
    }

    void preview(int i)
    {
        auto& pv = host()->preview();
        if (! validRow(i) || nodes[static_cast<std::size_t>(i)].folder || nodes[static_cast<std::size_t>(i)].message)
        {
            pv.stop();
            pv.focus({});
            return;
        }
        pv.focus(nodes[static_cast<std::size_t>(i)].file);
    }

    void setting(int k, int v)
    {
        switch (k)
        {
        case kSort:
            sort = v == 1 ? lib::SortOrder::ZToA : lib::SortOrder::AToZ;
            break;
        case kPreview:
            host()->preview().setEnabled(v != 0);
            break;
        case kPreviewVolume:
            if (sh.ctx.engine != nullptr)
                sh.ctx.engine->bridge().control(engine::bridge::ControlId::PreviewGain,
                                                static_cast<float>(std::clamp(v, 0, 127)) / 127.0f);
            break;
        case kLoadTo:
            loadTo = std::clamp(v, 0, 2);
            break;
        default:
            break;
        }
    }

    void fail(const std::string& name, const std::string& why) const
    {
        if (sh.ctx.host == nullptr)
            return;
        gui::MessageRequest m;
        m.icon = gui::glyph::Kind::Error;
        m.title = "Can't load";
        m.lines = {name, why};
        m.buttons = {{"OK", gui::ButtonStyle::Primary}};
        sh.ctx.host->showMessage(std::move(m));
    }

    // One file onto one track: decode on the workers, then the model edit (undoable).
    void loadOne(int scene, int track, const fs::path& file, bool slices)
    {
        auto& tracks = host()->tracks();
        auto roots = library().roots();
        roots.bundle = tracks.roots().bundle;
        tracks.setRoots(std::move(roots));
        ++pendingLoads;
        std::weak_ptr<BrowsePart> self = weak_from_this();
        tracks.loadFile(base::SceneIndex {scene}, base::TrackIndex {track}, file, base::kEngineRate,
                        [self, slices, name = file.filename().string()](base::SceneIndex s, base::TrackIndex t,
                                                                         base::Result<lib::SampleHandle> r,
                                                                         const lib::LoadInfo& info) {
                            auto part = self.lock();
                            if (! part)
                                return;
                            part->pendingLoads = std::max(0, part->pendingLoads - 1);
                            if (part->pendingLoads == 0)
                                part->loadingRow = part->loadingScene = part->loadingTrack = -1;
                            if (! r)
                            {
                                part->fail(name, r.error().message);
                                return;
                            }
                            domain::SampleLoad load;
                            load.ref = part->host()->tracks().refFor(info.file, info);
                            load.frames = r.value() ? r.value()->frames : 0;
                            load.loopStart = info.loopStart;
                            load.resetSlices = slices;
                            domain::assignSample(part->sh.bus(), s.value(), t.value(), load);
                        });
    }

    bool load(int track, int row, int to)
    {
        if (! validRow(row))
            return false;
        const auto& n = nodes[static_cast<std::size_t>(row)];
        if (n.folder || n.message || ! n.readable)
            return false;
        const int scene = sh.scene(), t0 = track & (base::kTracks - 1);
        host()->preview().stop(); // loading silences the preview (PreviewService)
        loadingRow = row;
        loadingScene = scene;
        loadingTrack = t0;
        if (to != kFolderToTracks)
        {
            loadOne(scene, t0, n.file, to == kToSlices);
            return true;
        }
        // FOLDER → TRACKS: the row's folder's loadable files onto this track and the ones after it.
        int first = row;
        while (first > 0 && nodes[static_cast<std::size_t>(first - 1)].level >= n.level)
            --first;
        int t = t0;
        for (int i = first; i < static_cast<int>(nodes.size()) && t < base::kTracks; ++i)
        {
            const auto& m = nodes[static_cast<std::size_t>(i)];
            if (m.level < n.level)
                break;
            if (m.level == n.level && ! m.folder && ! m.message && m.readable)
                loadOne(scene, t++, m.file, false);
        }
        return true;
    }

    const gui::screens::BrowseView* fill()
    {
        if (host() == nullptr)
            return nullptr;
        if (nodes.empty())
            roots();
        rows.resize(nodes.size());
        info.resize(nodes.size());
        const std::string assigned = assignedPath(sh.scene(), sh.track());
        for (std::size_t i = 0; i < nodes.size(); ++i)
        {
            const auto& n = nodes[i];
            auto& r = rows[i];
            r = {};
            r.level = n.level;
            r.kind = n.message ? Row::Kind::Message
                     : n.folder ? (n.open ? Row::Kind::OpenFolder : Row::Kind::ClosedFolder)
                                : Row::Kind::File;
            r.name = n.name;
            r.usb = n.removable;
            r.assigned = ! n.folder && ! assigned.empty() && n.alias == assigned;
            r.disabled = ! n.readable;
            info[i] = {! n.folder && ! n.message && n.readable, n.seconds};
        }
        view.rows = rows;
        view.info = info;
        view.title = {};
        view.freeSpace = freeSpace;
        view.assignedEmpty = assigned.empty();
        const auto& pv = host()->preview();
        view.previewing = pv.enabled() && validRow(focus) && ! pv.playing().empty() &&
                          pv.playing() == nodes[static_cast<std::size_t>(focus)].file;
        view.loading = -1;
        view.loadingRow = -1;
        if (loadingTrack >= 0)
        {
            view.loading = host()->tracks().progress(base::SceneIndex {loadingScene}, base::TrackIndex {loadingTrack});
            view.loadingRow = loadingRow;
        }
        return &view;
    }
};
} // namespace

void registerBrowse(UiRouter& r, Shared& sh)
{
    auto part = std::make_shared<BrowsePart>(sh);
    r.addView("browse", [part] { return static_cast<const void*>(part->fill()); });
    auto on = [&r, part](std::string_view id, auto fn) {
        r.addCommand(id, [part, fn](const gui::UiCommand& c) {
            if (part->host() == nullptr)
                return false; // no library: the screen shows "Library not available"
            return fn(*part, c);
        });
    };
    on("browse.open", [](BrowsePart& p, const gui::UiCommand& c) {
        p.open(c.a);
        return true;
    });
    on("browse.focus", [](BrowsePart& p, const gui::UiCommand& c) {
        p.focusRow(c.a);
        return true;
    });
    on("browse.preview", [](BrowsePart& p, const gui::UiCommand& c) {
        p.preview(c.a);
        return true;
    });
    on("browse.toggle", [](BrowsePart& p, const gui::UiCommand& c) {
        if (! p.validRow(c.a))
            return false;
        p.sort = c.b == 1 ? lib::SortOrder::ZToA : lib::SortOrder::AToZ;
        if (p.nodes[static_cast<std::size_t>(c.a)].open)
            p.collapse(c.a);
        else
            p.expand(c.a);
        return true;
    });
    on("browse.load", [](BrowsePart& p, const gui::UiCommand& c) { return p.load(c.a, c.b, c.c); });
    on("browse.unload", [](BrowsePart& p, const gui::UiCommand& c) {
        return domain::unloadSample(p.sh.bus(), p.sh.scene(), c.a & (base::kTracks - 1));
    });
    on("browse.setting", [](BrowsePart& p, const gui::UiCommand& c) {
        p.setting(c.a, c.b);
        return true;
    });
}
} // namespace app::track
