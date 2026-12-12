// The screen catalogue (plan §12.2): every screen registers its descriptor and body factory here, explicitly (v1 used
// static registrars; v2 forbids them). registerAll fills both registries with every screen of the application;
// registerPopups fills the popup registry with every popup a feature registers (ids ScreenHost::open presents).
#pragma once

#include "gui/core/PopupSpec.h"
#include "gui/core/ScreenHost.h"
#include "gui/core/ScreenSpec.h"

namespace gui::screens
{
void registerTrackMenu(ScreenRegistry&, BodyRegistry&);
void registerPlayback(ScreenRegistry&, BodyRegistry&);
void registerLfo(ScreenRegistry&, BodyRegistry&);
void registerTracker(ScreenRegistry&, BodyRegistry&); // fork: TRACKER (tracker/)
void registerPhrase(ScreenRegistry&, BodyRegistry&);  // fork: PHRASE (tracker/PhraseScreen.cpp)
void registerInstrument(ScreenRegistry&, BodyRegistry&); // fork: INSTRUMENT (tracker/InstrumentScreen.cpp)
void registerArranger(ScreenRegistry&, BodyRegistry&);   // fork: ARRANGER (tracker/ArrangerScreen.cpp, DESIGN-v2 §2c)
void registerPatternColour(ScreenRegistry&, BodyRegistry&); // fork: ARRANGER's colour picker (tracker/PatternColourScreen.cpp)
void registerJam(ScreenRegistry&, BodyRegistry&);        // fork, P3: JAM (tracker/JamScreen.cpp)
void registerEffects(ScreenRegistry&, BodyRegistry&);
void registerBrowse(ScreenRegistry&, BodyRegistry&);
void registerAmpEnvelope(ScreenRegistry&, BodyRegistry&);
void registerSetScale(ScreenRegistry&, BodyRegistry&);
void registerSetSlice(ScreenRegistry&, BodyRegistry&);
void registerSamplingEdit(ScreenRegistry&, BodyRegistry&);
void registerLiveSampling(ScreenRegistry&, BodyRegistry&);
void registerUtility(ScreenRegistry&, BodyRegistry&);      // UTILITY and its list pages (utility/SettingsList.cpp)
void registerControllers(ScreenRegistry&, BodyRegistry&);  // CONTROLLERS, KEYBOARD MAP (controllers/)
void registerTouchStrip(ScreenRegistry&, BodyRegistry&);   // TOUCH STRIP SETTING (USER1 / USER2) (touchstrip/)
void registerTouchCalibration(ScreenRegistry&, BodyRegistry&); // TOUCH PANEL CALIBRATION (touchcal/)
void registerBpmQuantize(ScreenRegistry&, BodyRegistry&); // the BPM/QUANTIZE panel body
void registerBpmQuantizePopup(PopupRegistry&);            // … and its Modal popup `bpmQuantize`
void registerMixer(ScreenRegistry&, BodyRegistry&);
void registerXfader(ScreenRegistry&, BodyRegistry&); // XFADER (xfader/)
void registerXyFx(ScreenRegistry&, BodyRegistry&); // XY FX (xyfx/)
void registerOutput(ScreenRegistry&, BodyRegistry&);
void registerAfs(ScreenRegistry&, BodyRegistry&);
void registerProject(ScreenRegistry&, BodyRegistry&);
void registerRender(ScreenRegistry&, BodyRegistry&);
void registerPluginPage(ScreenRegistry&, BodyRegistry&); // PLUGIN (a PLUGIN track's OPEN UI, plugin/)

void registerAll(ScreenRegistry&, BodyRegistry&);
void registerPopups(PopupRegistry&);
} // namespace gui::screens
