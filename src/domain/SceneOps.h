// The scene-level edits the tracker still uses (the SCENE MANAGER's copy / paste / swap / delete went with the old
// step sequencer in the 0.9.0 clean-up): a track's name, a track's XFADER group, the current scene / pattern the
// project keeps, and the default scene of a new project. Every edit is one undo step (setCurrent: none). A factory
// returns null when the edit is refused or changes nothing. Message thread only.
#pragma once

#include "core/Limits.h"
#include "edit/Command.h"
#include "model/Project.h"

#include <memory>
#include <string>
#include <string_view>

namespace domain::scenes
{
// The scene a new project has (track n and scene n take palette colour n).
model::Scene defaultScene(int scene);
model::Track defaultTrack(int track);

// TRACK NAME (one undo step): the track's own name (TRACKER's headers, the CHANNEL menu). Spaces at the ends are
// dropped and at most kMaxTrackName characters (UTF-8 code points) kept. Null = nothing changes.
inline constexpr int kMaxTrackName = 16;
std::string normalizeTrackName(std::string_view name);
std::unique_ptr<edit::Command> renameTrack(const model::Project&, int scene, int track, std::string_view name);
// XFADER GROUP (one undo step): track's crossfader group in a pattern (true = B). Null = nothing changes.
std::unique_ptr<edit::Command> setXfadeGroup(const model::Project&, int scene, int pattern, int track, bool groupB);
// The selection the project keeps (ProjectSettings::currentScene / currentPattern, saved with it and read when no
// engine runs): not an undo step and not an edit the engine hears (the engine made the switch).
std::unique_ptr<edit::Command> setCurrent(const model::Project&, int scene, int pattern);
} // namespace domain::scenes
