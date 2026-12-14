// LOAD PLUGIN (fork, tracker-first M3; freesp16 PR #16's SELECT PLUGIN list, plan §10.2): view "plugin.select" (the
// usable CLAP instruments the scan found; asking for it starts the first scan) and command "trk.insPlugin" (a = pool
// instrument, b = index into the list) over domain::trackerLoadPluginInstrument (one undo step).
#include "app/PluginHost.h"
#include "app/views/track/TrackShared.h"

#include "domain/TrackerEdits.h"
#include "gui/popups/PluginSelectView.h"
#include "model/Project.h"

#include <algorithm>
#include <cctype>
#include <memory>
#include <string>
#include <vector>

namespace app::track
{
namespace
{
using gui::popups::PluginChoice;

bool lessNoCase(const std::string& a, const std::string& b)
{
    return std::lexicographical_compare(a.begin(), a.end(), b.begin(), b.end(), [](unsigned char x, unsigned char y) {
        return std::tolower(x) < std::tolower(y);
    });
}

struct Part
{
    explicit Part(Shared& s) : sh(s) {}
    Shared& sh;

    struct Owned
    {
        std::string id, name, vendor;
    };
    std::uint64_t generation = ~std::uint64_t {0};
    std::vector<Owned> owned;
    std::vector<PluginChoice> choices;
    gui::popups::PluginSelectView view;

    void rebuild(const PluginHost& host)
    {
        generation = host.scanGeneration();
        owned.clear();
        if (const auto* scanner = host.scanner())
            for (const auto& f : scanner->files())
            {
                if (! f.blocked.empty())
                    continue;
                for (const auto& p : f.plugins)
                {
                    if (! p.usable() || ! (p.info.instrument || p.notes))
                        continue;
                    if (std::any_of(owned.begin(), owned.end(), [&](const Owned& o) { return o.id == p.info.id; }))
                        continue; // the first binary that has it, as the scanner's plugin() lookup
                    owned.push_back({p.info.id, p.info.name.empty() ? p.info.id : p.info.name, p.info.vendor});
                }
            }
        std::stable_sort(owned.begin(), owned.end(), [](const Owned& a, const Owned& b) { return lessNoCase(a.name, b.name); });
        choices.clear();
        for (const auto& o : owned)
            choices.push_back({o.id, o.name, o.vendor});
    }

    const gui::popups::PluginSelectView* fill()
    {
        auto* host = sh.ctx.plugins;
        if (host == nullptr)
            return nullptr;
        host->requestScan();
        if (host->scanGeneration() != generation)
            rebuild(*host);
        view.plugins = choices;
        view.scanning = host->scanning();
        view.folder = host->installFolder();
        return &view;
    }

    // Fork, tracker-first M3: "trk.insPlugin" a = instrument 0–63, b = index into the list: LOAD INSTRUMENT's PLUGIN
    // makes the slot a PLUGIN instrument heard on the selected track (its OUTPUT TRACK; the INSTRUMENT page changes it).
    bool chooseInstrument(const gui::UiCommand& c)
    {
        if (c.b < 0 || c.b >= static_cast<int>(owned.size()))
            return false;
        const auto& o = owned[static_cast<std::size_t>(c.b)];
        return domain::trackerLoadPluginInstrument(sh.bus(), c.a, o.id, o.name, sh.track());
    }
};
} // namespace

void registerPlugins(UiRouter& r, Shared& sh)
{
    auto part = std::make_shared<Part>(sh);
    r.addView("plugin.select", [part] { return static_cast<const void*>(part->fill()); });
    r.addCommand("trk.insPlugin", [part](const gui::UiCommand& c) { return part->chooseInstrument(c); });
}
} // namespace app::track
