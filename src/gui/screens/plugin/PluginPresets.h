// PRESETS of a plug-in slot (freesp16 PR #16's PRESETS list; v1 ui/screens/plugin/PluginScreen.cpp): the list, the
// SAVE PLUGIN PRESET name dialog and the REPLACE PRESET confirmation, over a PluginPresetSource the app implements
// (app/PluginPresets: user presets in <shared>/Presets/Plugins, shared by every project, track and FX slot; the
// plug-in's bundled presets; INIT). The PLUGIN page's PRESETS button, its SHIFT + push menu and a PLUGIN track's TRACK
// MENU open the popup "plugin.presets", over the source the app hands out in the view "plugin.presets" (the selected
// track's instrument in the current scene; no view: no plug-in host). A page of another slot's plug-in (an FX slot's)
// shows the same list over its own source: host.showList(pluginPresetsList(host, source)).
//
//   PRESETS             SAVE PRESET… first, then USER (A→Z), then FACTORY (the plug-in's order), or INIT (parameter
//                       defaults) when it has parameters but no bundled preset; the bundled preset the slot's state
//                       came from is the current row. A choice loads it (one undo step) and toasts its name, or why
//                       not. Without a running plug-in: NO PLUGIN LOADED.
//   SAVE PLUGIN PRESET  the name (the project-name rule, at most 220 bytes; validateName), "Available in all projects
//                       on this drive".
//   REPLACE PRESET      when the name exists (case ignored): CANCEL (the default) or REPLACE.
// A list and the dialogs opened from it act on the plug-in it was opened for only: another plug-in in the slot by
// then (a track or scene changed behind the popup) is refused, "Plugin selection changed".
#pragma once

#include "gui/core/Popup.h"
#include "gui/core/PopupSpec.h"

#include <cstddef>
#include <cstdint>
#include <memory>
#include <string>
#include <string_view>
#include <vector>

namespace gui
{
class ScreenHost;
}

namespace gui::screens
{
struct PluginPresetItem
{
    enum class Kind : std::uint8_t { User, Factory, Init };
    std::string name;
    Kind kind = Kind::User;
    bool current = false; // the bundled preset the slot's state came from
};

// What the PRESETS popup needs of one slot's plug-in (a UiCommand cannot carry names). Message thread.
class PluginPresetSource
{
public:
    virtual ~PluginPresetSource() = default;
    // The slot's presets now, in list order, and the token of this list (the plug-in it is for); later calls name
    // it. False: no plug-in runs in the slot.
    virtual bool list(std::vector<PluginPresetItem>& out, std::uint64_t& token) = 0;
    // Why `utf8` cannot name a preset ("" = it can).
    virtual std::string validateName(std::string_view utf8) const = 0;
    enum class Saved : std::uint8_t { Done, Exists, Failed };
    // The plug-in's live state as user preset `name` (Exists: one of that name is there and `replace` is false);
    // `message`: why not.
    virtual Saved save(std::uint64_t token, const std::string& name, bool replace, std::string& message) = 0;
    // Loads item `index` of the list `token` names; `message`: why not.
    virtual bool load(std::uint64_t token, std::size_t index, std::string& message) = 0;
};

// The view "plugin.presets" (the app's source for the selected track's instrument; it outlives the popups).
struct PluginPresetsView
{
    PluginPresetSource* source = nullptr;
};

// The PRESETS list over `source` (null: NO PLUGIN LOADED); the request owns what its rows show.
ListRequest pluginPresetsList(ScreenHost& host, PluginPresetSource* source);
void registerPluginPresets(PopupRegistry&); // plugin.presets (the view "plugin.presets")
} // namespace gui::screens
