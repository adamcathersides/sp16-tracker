// Fork, tracker-first M3: LOAD PLUGIN ("instrument.plugin", LOAD INSTRUMENT's PLUGIN rail): the scanned CLAP
// instruments ("name · vendor", over the view "plugin.select"); a row while the scan runs (the list is built again when
// it has finished: ScanList) or finds nothing. A choice loads into the instrument slot LOAD INSTRUMENT is for
// (UiState::browseInstrument) as "trk.insPlugin", then TRACKER shows again.
#include "gui/core/Popup.h"
#include "gui/core/ScreenHost.h"
#include "gui/core/UiState.h"
#include "gui/popups/PluginSelectView.h"
#include "gui/popups/Popups.h"
#include "gui/popups/ScanList.h"
#include "gui/widgets/ListPopup.h"

#include <memory>
#include <string>
#include <vector>

namespace gui::popups
{
namespace
{
ListRequest instrumentPluginList(ScreenHost& h)
{
    const auto* view = h.viewAs<PluginSelectView>("plugin.select");
    auto labels = std::make_shared<std::vector<std::string>>(); // owned by onChoose (it lives as long as the list)
    const std::size_t n = view != nullptr ? view->plugins.size() : 0;
    labels->reserve(n + 1);
    for (std::size_t i = 0; i < n; ++i)
    {
        const auto& p = view->plugins[i];
        std::string text(p.name);
        if (! p.vendor.empty())
            text.append(" \xC2\xB7 ").append(p.vendor);
        labels->push_back(std::move(text));
    }
    ListRequest req;
    req.title = "LOAD PLUGIN";
    for (std::size_t i = 0; i < n; ++i)
        req.items.push_back({(*labels)[i], {}, {}, static_cast<int>(i)});
    if (view == nullptr)
        req.items.push_back({"NO PLUG-IN HOST", {}, {}, -2, false});
    else if (view->scanning)
        req.items.push_back({"SCANNING FOR PLUG-INS\xE2\x80\xA6", {}, {}, -2, false});
    else if (n == 0)
    {
        labels->push_back("NO .CLAP PLUG-INS IN " + std::string(view->folder.empty() ? "Plugins/" : view->folder));
        req.items.push_back({labels->back(), {}, {}, -2, false});
    }
    req.current = 0;
    const int instrument = h.state().browseInstrument;
    req.onChoose = [&h, labels, instrument](int, const ListItem& it)
    {
        if (it.value >= 0 && instrument >= 0 && h.command({"trk.insPlugin", instrument, it.value, 0}))
            h.open("track.tracker");
    };
    return req;
}

std::unique_ptr<PopupWidget> makeInstrumentPlugin(const PopupSpec&, ScreenHost& h)
{
    const auto scanning = [&h]
    {
        const auto* v = h.viewAs<PluginSelectView>("plugin.select");
        return v != nullptr && v->scanning;
    };
    if (! scanning())
        return std::make_unique<ListPopup>(instrumentPluginList(h));
    return std::make_unique<ScanList>([&h] { return instrumentPluginList(h); }, scanning);
}
} // namespace

void registerTrackPopups(PopupRegistry& r)
{
    r.add({.kind = PopupSpec::Kind::List, .id = "instrument.plugin", .title = "LOAD PLUGIN", .create = &makeInstrumentPlugin});
}
} // namespace gui::popups
