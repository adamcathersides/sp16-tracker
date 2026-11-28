#include "gui/screens/plugin/PluginPresets.h"

#include "gui/core/ScreenHost.h"
#include "gui/widgets/ListPopup.h"

#include <utility>

namespace gui::screens
{
namespace
{
using Saved = PluginPresetSource::Saved;
constexpr int kSaveRow = -1, kNoRow = -2;

void toast(ScreenHost& h, std::string text)
{
    ToastRequest t;
    t.text = std::move(text);
    h.showToast(std::move(t));
}

void save(ScreenHost& h, PluginPresetSource* source, std::uint64_t token, const std::string& name, bool replace)
{
    std::string message;
    const Saved r = source->save(token, name, replace, message);
    if (r != Saved::Exists)
    {
        toast(h, r == Saved::Done ? "Saved " + name : message);
        return;
    }
    MessageRequest confirm;
    confirm.icon = glyph::Kind::Caution;
    confirm.title = "REPLACE PRESET";
    confirm.lines = {"Replace " + name + " on the data drive?"};
    confirm.buttons = {{"CANCEL", ButtonStyle::Plain}, {"REPLACE", ButtonStyle::Primary}};
    confirm.defaultButton = 0; // PR #16: CANCEL unless REPLACE is chosen
    confirm.onResult = [&h, source, token, name](int button)
    {
        if (button == 1)
            save(h, source, token, name, true);
    };
    h.showMessage(std::move(confirm));
}

void askName(ScreenHost& h, PluginPresetSource* source, std::uint64_t token)
{
    DialogRequest d;
    d.title = "SAVE PLUGIN PRESET";
    d.prompt = "Preset name";
    d.hint = "Available in all projects on this drive";
    d.buttons = {{"CANCEL", ButtonStyle::Plain}, {"SAVE", ButtonStyle::Primary}};
    d.primary = 1;
    d.cancel = 0;
    d.validate = [source](std::string_view t) { return source->validateName(t); };
    d.onResult = [&h, source, token](int button, std::string_view text)
    {
        if (button == 1)
            save(h, source, token, std::string(text), false);
    };
    h.showDialog(std::move(d));
}

std::unique_ptr<PopupWidget> makePluginPresets(const PopupSpec&, ScreenHost& h)
{
    const auto* v = h.viewAs<PluginPresetsView>("plugin.presets"); // null: no plug-in host
    return std::make_unique<ListPopup>(pluginPresetsList(h, v != nullptr ? v->source : nullptr));
}
} // namespace

ListRequest pluginPresetsList(ScreenHost& h, PluginPresetSource* source)
{
    ListRequest req;
    req.title = "PRESETS";
    auto items = std::make_shared<std::vector<PluginPresetItem>>();
    std::uint64_t token = 0;
    if (source == nullptr || ! source->list(*items, token))
    {
        req.items.push_back({"NO PLUGIN LOADED", {}, {}, kNoRow, false});
        return req;
    }
    req.grouped = true;
    req.items.push_back({"SAVE PRESET\xE2\x80\xA6", {}, {}, kSaveRow}); // …
    for (std::size_t i = 0; i < items->size(); ++i)
    {
        const auto& it = (*items)[i];
        req.items.push_back(
            {it.name, it.kind == PluginPresetItem::Kind::User ? "USER" : "FACTORY", {}, static_cast<int>(i)});
        if (it.current)
            req.current = static_cast<int>(req.items.size()) - 1;
    }
    // The rows' labels live in `items`, which the request's onChoose keeps (as long as the popup).
    req.onChoose = [&h, source, token, items](int, const ListItem& row)
    {
        if (row.value == kSaveRow)
        {
            askName(h, source, token);
            return;
        }
        if (row.value < 0 || static_cast<std::size_t>(row.value) >= items->size())
            return;
        std::string message;
        if (source->load(token, static_cast<std::size_t>(row.value), message))
            toast(h, (*items)[static_cast<std::size_t>(row.value)].name);
        else
            toast(h, message.empty() ? std::string("Could not load the preset") : message);
    };
    return req;
}

void registerPluginPresets(PopupRegistry& r)
{
    r.add({.kind = PopupSpec::Kind::List, .id = "plugin.presets", .title = "PRESETS", .create = &makePluginPresets});
}
} // namespace gui::screens
