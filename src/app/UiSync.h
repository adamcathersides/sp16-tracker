// The GUI's view state from the document and the engine (plan §12.2; v1 ModelParamAccess fillTrackSummaries and the
// shell's pollFeeds): once per frame, before Shell::frame, the track summaries of the current scene (names, whether
// it holds a sample, mute / solo), the context bar's BPM / position, the playing flag, the master fader, and the engine's meter / playhead snapshots for the shell's EngineFeeds.
//
// The summaries' names point into the project's strings: valid until the next fill (the same UI-thread iteration).
// Message thread only, no allocation.
#pragma once

#include "engine/Engine.h"

namespace model
{
struct Project;
}

namespace gui
{
struct UiState;
class EngineFeeds;
} // namespace gui

namespace app
{
// The UI state of the project (the engine's feed may be null: no engine, e.g. a GUI test or no audio device).
void fillUiState(gui::UiState& st, const model::Project& p, const engine::UiFeed* feed) noexcept;
class SettingsValues;
// Fork (ARRANGER, DESIGN-v2 §2c): the context bar's readout as POS · PAT · ROW (the song's order position, its pattern,
// the row; stopped: the edited pattern), and follow: with FOLLOW on (tracker.follow) while the song plays its
// order list, TRACKER's pattern (tracker.pattern) is the playing one. Once per frame, after fillUiState.
void syncSongPlace(gui::UiState& st, const model::Project& p, const engine::UiFeed* feed, SettingsValues& settings) noexcept;
// The engine's feed into the shell's EngineFeeds (meters, play positions).
void supplyFeeds(gui::EngineFeeds& feeds, const engine::UiFeed& feed) noexcept;
} // namespace app
