// Fork, tracker-first (docs/tracker/DESIGN-v2.md §3): edits of the tracker song (model/TrackerSong.h). In-place
// functions on a pattern (tests, other edits) and CommandBus versions (one undo step each).
#pragma once

#include "model/TrackerSong.h"

namespace edit
{
class CommandBus;
}

namespace domain::trk
{
// The cell at (track, column, row), or null when it is empty.
const model::TrkCell* cellAt(const model::TrkPattern&, int track, int column, int row) noexcept;
// Writes `cell` (its track / column / row say where): replaces what is there; an empty cell removes it. Keeps the
// list sorted. False when the position is outside the pattern or nothing changed.
bool setCell(model::TrkPattern&, const model::TrkCell& cell);
// Patterns up to `index` exist (new ones: 64 rows, empty). False when index is out of range.
bool ensurePattern(model::TrackerSong&, int index);

bool setCell(edit::CommandBus&, int pattern, const model::TrkCell& cell);
bool setPatternRows(edit::CommandBus&, int pattern, int rows); // 1–256; cells past the end go
// INSERT / DELETE a row of one track (all its columns): the rows below move down (the last drops) / up.
bool shiftRows(model::TrkPattern&, int track, int row, bool insert);
bool shiftRows(edit::CommandBus&, int pattern, int track, int row, bool insert);
} // namespace domain::trk
