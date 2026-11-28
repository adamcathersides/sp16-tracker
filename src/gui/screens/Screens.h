// The screen catalogue (plan §12.2): every screen registers its descriptor and body factory here, explicitly (v1 used
// static registrars; v2 forbids them). registerAll fills both registries with every screen of the application;
// registerPopups fills the popup registry with every popup a feature registers (ids ScreenHost::open presents).
#pragma once

#include "gui/core/PopupSpec.h"
#include "gui/core/ScreenHost.h"
#include "gui/core/ScreenSpec.h"

namespace gui::screens
{
void registerHome(ScreenRegistry&, BodyRegistry&);
void registerBpmQuantize(ScreenRegistry&, BodyRegistry&); // the BPM/QUANTIZE panel body
void registerBpmQuantizePopup(PopupRegistry&);            // … and its Modal popup `bpmQuantize`

void registerAll(ScreenRegistry&, BodyRegistry&);
void registerPopups(PopupRegistry&);
} // namespace gui::screens
