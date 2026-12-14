// PRESETS of a plug-in slot (freesp16 PR #16's PRESETS; v1 ui/screens/plugin/PluginScreen.cpp), now the generic
// preset system's (gui/core/Presets.h): the PRESETS browser (gui/widgets/PresetBrowser.h) over a PresetSource the app
// implements (app/PluginPresets: user presets in <shared>/Presets/Plugins, shared by every project and FX slot; the
// plug-in's bundled presets; INIT). An FX slot's plug-in opens the browser over its own source (gui::openPresetBrowser).
//
// A browser and the dialogs opened from it act on the plug-in it was opened for only: another plug-in in the slot by
// then (a track or scene changed behind the popup) is refused, "Plugin selection changed".
#pragma once

#include "gui/core/Presets.h"

namespace gui::screens
{
// The names the plug-in screens used before the preset system was generic.
using PluginPresetItem = PresetItem;
using PluginPresetSource = PresetSource;

// A plug-in slot's PRESETS source (FxPluginView: each FX slot's; it outlives the popups).
struct PluginPresetsView
{
    PresetSource* source = nullptr;
};
} // namespace gui::screens
