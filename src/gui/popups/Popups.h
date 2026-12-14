// The feature popups that live outside a screen folder (v1 registered them next to the screens that open them:
// trackmenu, effects, touchstrip). Each register function adds its PopupSpecs (with their factories) to the
// registry; gui/screens/Screens.cpp registerPopups calls them all.
#pragma once

#include "gui/core/PopupSpec.h"

namespace gui::popups
{
void registerTrackPopups(PopupRegistry&); // instrument.plugin (LOAD PLUGIN)
void registerFxSelect(PopupRegistry&);    // fx.select, fx.pluginSelect
void registerPitchRange(PopupRegistry&);  // utility.touchStrip.pitchRange
void registerSourcePopup(PopupRegistry&); // sampling.source (SAMPLING SOURCE)
// scale.type, lfo.shape / setting / destination, env.setting, slice.grid,
// browse.filterType / setting, sampling.discard / editList / saveSelection
void registerTrackScreenPopups(PopupRegistry&);
void registerUtilityPopups(PopupRegistry&); // utility.channelMapReset.*, utility.library.*, utility.touchStrip.*
void registerPoolPanel(PopupRegistry&);     // fork, P2: pool (the POOL panel, PoolPanel.cpp)
} // namespace gui::popups
