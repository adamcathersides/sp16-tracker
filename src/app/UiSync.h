// The GUI's view state from the document and the engine (plan §12.2; v1 ModelParamAccess fillTrackSummaries and the
// shell's pollFeeds): once per frame, before Shell::frame, the track summaries of the current scene (type badge, name,
// stretch badge, loop glyph, mute / solo), the context bar's BPM / SCENE / PATTERN / position, the playing flag, the
// master fader, and the engine's meter / playhead snapshots for the shell's EngineFeeds.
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
// The engine's feed into the shell's EngineFeeds (meters, play positions).
void supplyFeeds(gui::EngineFeeds& feeds, const engine::UiFeed& feed) noexcept;
} // namespace app
