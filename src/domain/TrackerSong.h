// Fork, tracker-first (docs/tracker/DESIGN-v2.md §3): edits of the tracker song (model/TrackerSong.h). In-place
// functions on a pattern (tests, other edits) and CommandBus versions (one undo step each).
#pragma once

#include "model/TrackerSong.h"

#include <string_view>
#include <vector>

namespace edit
{
class CommandBus;
}

namespace domain::trk
{
// The cell at (track, column, row), or null when it is empty.
// P3 JAM KIT: pad 0–15 plays instrument (−1 / the pad's own slot n = the default). One undo step "KIT".
bool setKit(edit::CommandBus&, int pad, int instrument);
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

// ---- ARRANGER (DESIGN-v2 §2c): the order list ----
// An empty order list plays `fallback` (the pattern TRACKER edits) looped; the first ARRANGER edit makes it the
// list's first position. Each edit returns the cursor's new position (−1 = refused, nothing changed).
enum class OrderOp
{
    New,      // a new empty pattern (the first free index) after pos
    Clone,    // a copy of pos's pattern as a new pattern, after pos
    Repeat,   // pos's pattern again, after pos
    Delete,   // pos goes (its pattern stays); the last position cannot go
    MoveUp,   // pos swaps with the one before
    MoveDown, // pos swaps with the one after
};
int editOrder(model::TrackerSong&, OrderOp, int pos, int fallback);
int editOrder(edit::CommandBus&, OrderOp, int pos, int fallback);
// Position pos plays `pattern` (0–255; created when new). One undo step "ORDER".
bool setOrderPattern(edit::CommandBus&, int pos, int pattern, int fallback);
bool setLpb(edit::CommandBus&, int lpb); // 1–32
// A pattern's NAME (cut to kPatternNameMax characters; empty = none) and COLOUR (−1 = none, else 0xRRGGBB;
// knob turns coalesce into one undo step). Created when new. False when nothing changed.
inline constexpr int kPatternNameMax = 16;
bool setPatternName(edit::CommandBus&, int pattern, std::string_view name);
bool setPatternColour(edit::CommandBus&, int pattern, int colour);
// The first pattern index no position plays and holding no notes (−1 = none free).
int freePattern(const model::TrackerSong&, int fallback);
// Where the song is at engine song row `row` (UiFeed::trackerRow, −1 = stopped): the order position (−1 = a JAM live
// loop), its pattern and the row in it. `live` = the JAM live pattern (−1 = none), `fallback` = the pattern looped
// while the order list is empty (position 0).
struct SongPlace
{
    int pos = -1, pattern = -1, row = -1;
};
SongPlace placeOf(const model::TrackerSong&, int row, int live, int fallback) noexcept;
int patternRows(const model::TrackerSong&, int pattern) noexcept; // 64 for a pattern not created yet
// The song row where order position `pos` starts (what SongBuilder plays there; 0 for an empty order list).
int orderRow(const model::TrackerSong&, int pos) noexcept;
// The song with only `pattern` in its order list, `times` over, and no ARRANGER loop (the pattern is created when the
// song has none at that index): what plays while the order list is empty, LIVE's loop, RENDER's PATTERN.
model::TrackerSong songOfPattern(const model::TrackerSong&, int pattern, int times = 1);

// ---- ARRANGER LOOP (0.3.0): positions loopStart–loopEnd repeat while the arrangement plays ----
// LOOP at `pos`: no loop, or pos outside it → the loop is pos alone; pos inside it → loop off. `extend` (SHIFT +
// LOOP): the loop runs from its start to pos (pos before the start: from pos to its end); no loop → pos alone.
// The order list's edits (editOrder) keep the loop on the same positions. Returns false when refused.
bool loopAt(model::TrackerSong&, int pos, bool extend, int fallback);
bool loopAt(edit::CommandBus&, int pos, bool extend, int fallback); // one undo step "LOOP"
bool hasLoop(const model::TrackerSong&) noexcept;                    // a valid range on the order list

// ---- BLOCK ops on a song pattern (whole tracks: every note column of the tracks in the block) ----
struct Block
{
    int track0 = 0, track1 = -1, row0 = 0, row1 = -1; // inclusive; empty when track1 < track0
    bool empty() const noexcept { return track1 < track0 || row1 < row0; }
};
struct Clip
{
    int tracks = 0, rows = 0;
    std::vector<model::TrkCell> cells; // track / row relative to the block's top-left, sorted
    bool empty() const noexcept { return tracks == 0 || rows == 0; }
};
// The block between two corners (any order), clamped to the tracks and to `rows` rows (a pattern's length).
Block block(int trackA, int rowA, int trackB, int rowB, int rows) noexcept;
Clip copy(const model::TrkPattern&, Block);
int clearBlock(model::TrkPattern&, Block); // cells removed
// The clip's top-left at (track, row), replacing what the clip's area held; clipped at the pattern's edges.
// False when nothing changed.
bool paste(model::TrkPattern&, int track, int row, const Clip&);
// One undo step each. False / 0 when nothing changed.
int clearBlock(edit::CommandBus&, int pattern, Block);
bool paste(edit::CommandBus&, int pattern, int track, int row, const Clip&);
} // namespace domain::trk
