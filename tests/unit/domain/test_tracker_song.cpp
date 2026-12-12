// Fork, tracker-first: domain/TrackerSong — sparse sorted cells, set / replace / clear, pattern creation and length,
// undo; and the song saved and loaded through the project codec unchanged.
#include "domain/TrackerSong.h"

#include "edit/CommandBus.h"
#include "model/Project.h"

#include <catch_amalgamated.hpp>

#include <algorithm>

namespace
{
model::TrkCell note(int track, int row, int n, int instrument = 0, int column = 0)
{
    model::TrkCell c;
    c.track = static_cast<std::uint8_t>(track);
    c.column = static_cast<std::uint8_t>(column);
    c.row = static_cast<std::uint16_t>(row);
    c.note = static_cast<std::int8_t>(n);
    c.instrument = static_cast<std::int16_t>(instrument);
    return c;
}
bool sorted(const model::TrkPattern& p)
{
    return std::is_sorted(p.cells.begin(), p.cells.end(), [](const auto& a, const auto& b) {
        return std::tuple(a.track, a.column, a.row) < std::tuple(b.track, b.column, b.row);
    });
}
} // namespace

TEST_CASE("trk song: cells are sparse and sorted; set, replace, clear", "[domain][trk]")
{
    model::TrkPattern p;
    p.rows = 256;
    REQUIRE(domain::trk::setCell(p, note(3, 200, 60)));
    REQUIRE(domain::trk::setCell(p, note(0, 5, 62)));
    REQUIRE(domain::trk::setCell(p, note(3, 10, 64, 2, 1)));
    CHECK(p.cells.size() == 3);
    CHECK(sorted(p));
    REQUIRE(domain::trk::cellAt(p, 3, 0, 200) != nullptr);
    CHECK(domain::trk::cellAt(p, 3, 0, 200)->note == 60);
    CHECK(domain::trk::cellAt(p, 3, 1, 10)->instrument == 2);
    CHECK(domain::trk::cellAt(p, 4, 0, 200) == nullptr);
    CHECK_FALSE(domain::trk::setCell(p, note(0, 5, 62))); // the same: no change
    REQUIRE(domain::trk::setCell(p, note(0, 5, 67)));     // replaced
    CHECK(domain::trk::cellAt(p, 0, 0, 5)->note == 67);
    CHECK(p.cells.size() == 3);
    REQUIRE(domain::trk::setCell(p, model::TrkCell {0, 0, 5}));  // empty: cleared
    CHECK(p.cells.size() == 2);
    CHECK_FALSE(domain::trk::setCell(p, note(16, 0, 60)));      // no track 17
    CHECK_FALSE(domain::trk::setCell(p, note(0, 256, 60)));     // past the rows
    CHECK_FALSE(domain::trk::setCell(p, note(0, 0, 60, 0, 4))); // past the note columns
}

TEST_CASE("trk song: bus edits create patterns, set length, undo", "[domain][trk]")
{
    edit::CommandBus bus;
    REQUIRE(domain::trk::setCell(bus, 2, note(1, 63, 60)));
    REQUIRE(bus.project().song.patterns.size() == 3);
    CHECK(bus.project().song.patterns[2].cells.size() == 1);
    REQUIRE(domain::trk::setPatternRows(bus, 2, 32)); // row 63 goes
    CHECK(bus.project().song.patterns[2].rows == 32);
    CHECK(bus.project().song.patterns[2].cells.empty());
    REQUIRE(domain::trk::setPatternRows(bus, 2, 999));
    CHECK(bus.project().song.patterns[2].rows == model::trk::kMaxRows);
    REQUIRE(bus.undo());
    REQUIRE(bus.undo());
    CHECK(bus.project().song.patterns[2].cells.size() == 1);
    CHECK_FALSE(domain::trk::setCell(bus, model::trk::kMaxPatterns, note(0, 0, 60)));
}

TEST_CASE("trk song: BLOCK copy / clear / paste on a pattern, clipped at its edges; one undo step each", "[domain][trk]")
{
    model::TrkPattern p;
    p.rows = 128;
    domain::trk::setCell(p, note(2, 100, 60, 1));
    domain::trk::setCell(p, note(3, 101, 62, 2));
    domain::trk::setCell(p, note(3, 101, 67, 2, 1)); // a second note column travels with its track
    domain::trk::setCell(p, note(5, 100, 64));       // outside the block

    const auto b = domain::trk::block(3, 103, 2, 99, p.rows); // corners in any order
    CHECK(b.track0 == 2);
    CHECK(b.track1 == 3);
    CHECK(b.row0 == 99);
    CHECK(b.row1 == 103);
    CHECK(domain::trk::block(0, 0, 40, 999, p.rows).track1 == model::trk::kTracks - 1);
    CHECK(domain::trk::block(0, 0, 0, 999, p.rows).row1 == 127);

    const auto clip = domain::trk::copy(p, b);
    CHECK(clip.tracks == 2);
    CHECK(clip.rows == 5);
    REQUIRE(clip.cells.size() == 3);
    CHECK(clip.cells[0].track == 0);
    CHECK(clip.cells[0].row == 1);

    // Paste at (track 14, row 126): tracks 14–15, rows 126–127 only; what was there is replaced.
    domain::trk::setCell(p, note(15, 127, 50));
    REQUIRE(domain::trk::paste(p, 14, 126, clip));
    CHECK(sorted(p));
    REQUIRE(domain::trk::cellAt(p, 14, 0, 127) != nullptr);
    CHECK(domain::trk::cellAt(p, 14, 0, 127)->note == 60);
    CHECK(domain::trk::cellAt(p, 15, 0, 127) == nullptr); // cleared: the clip's row 1 is empty on its track 1
    CHECK(p.cells.size() == 5);
    CHECK_FALSE(domain::trk::paste(p, 14, 126, clip)); // the same again: nothing changes

    CHECK(domain::trk::clearBlock(p, b) == 3);
    CHECK(domain::trk::cellAt(p, 5, 0, 100) != nullptr);
    CHECK(p.cells.size() == 2);

    edit::CommandBus bus;
    REQUIRE(domain::trk::setCell(bus, 1, note(0, 0, 60)));
    REQUIRE(domain::trk::setCell(bus, 1, note(0, 1, 62)));
    const auto c2 = domain::trk::copy(bus.project().song.patterns[1], domain::trk::block(0, 0, 0, 1, 64));
    REQUIRE(domain::trk::paste(bus, 1, 4, 32, c2));
    CHECK(bus.project().song.patterns[1].cells.size() == 4);
    CHECK(domain::trk::clearBlock(bus, 1, domain::trk::block(0, 0, 15, 63, 64)) == 4);
    CHECK(bus.project().song.patterns[1].cells.empty());
    CHECK(domain::trk::clearBlock(bus, 7, domain::trk::block(0, 0, 15, 63, 64)) == 0); // no such pattern
    REQUIRE(bus.undo());
    CHECK(bus.project().song.patterns[1].cells.size() == 4);
    REQUIRE(bus.undo());
    CHECK(bus.project().song.patterns[1].cells.size() == 2);
}

TEST_CASE("trk song: ARRANGER order edits — an empty order starts from the looped pattern; new / clone / repeat / "
          "delete / move; one undo step each",
          "[domain][trk][arranger]")
{
    using domain::trk::OrderOp;
    edit::CommandBus bus;
    REQUIRE(domain::trk::setCell(bus, 1, note(0, 4, 60))); // pattern 01 holds a note (pattern 00 is empty)
    REQUIRE(domain::trk::setPatternRows(bus, 1, 32));
    auto song = [&]() -> const model::TrackerSong& { return bus.project().song; }; // the bus may swap the project
    CHECK(song().order.empty());

    // REPEAT on the empty list: the looped pattern (01) becomes position 0, then again at 1.
    CHECK(domain::trk::editOrder(bus, OrderOp::Repeat, 0, 1) == 1);
    CHECK(song().order == std::vector<int> {1, 1});
    // NEW after position 0: the first free pattern (00: no position plays it, no notes), the same length (32).
    CHECK(domain::trk::editOrder(bus, OrderOp::New, 0, 1) == 1);
    CHECK(song().order == std::vector<int> {1, 0, 1});
    CHECK(song().patterns[0].rows == 32);
    // CLONE of position 2 (pattern 01): a new pattern 02 with its notes.
    CHECK(domain::trk::editOrder(bus, OrderOp::Clone, 2, 1) == 3);
    CHECK(song().order == std::vector<int> {1, 0, 1, 2});
    REQUIRE(song().patterns.size() == 3);
    CHECK(song().patterns[2].cells == song().patterns[1].cells);
    CHECK(song().patterns[2].rows == 32);
    // MOVE.
    CHECK(domain::trk::editOrder(bus, OrderOp::MoveUp, 3, 1) == 2);
    CHECK(song().order == std::vector<int> {1, 0, 2, 1});
    CHECK(domain::trk::editOrder(bus, OrderOp::MoveUp, 0, 1) == -1);
    CHECK(domain::trk::editOrder(bus, OrderOp::MoveDown, 3, 1) == -1);
    CHECK(domain::trk::editOrder(bus, OrderOp::MoveDown, 0, 1) == 1);
    CHECK(song().order == std::vector<int> {0, 1, 2, 1});
    // DELETE: the position goes, the pattern stays; the last position cannot go.
    CHECK(domain::trk::editOrder(bus, OrderOp::Delete, 3, 1) == 2);
    CHECK(song().order == std::vector<int> {0, 1, 2});
    CHECK(song().patterns.size() == 3);
    // A position's pattern, LPB.
    REQUIRE(domain::trk::setOrderPattern(bus, 0, 7, 1));
    CHECK(song().order == std::vector<int> {7, 1, 2});
    CHECK(song().patterns.size() == 8);
    CHECK_FALSE(domain::trk::setOrderPattern(bus, 5, 1, 1));
    REQUIRE(domain::trk::setLpb(bus, 8));
    CHECK(song().lpb == 8);
    // Undo walks back one edit at a time.
    REQUIRE(bus.undo()); // LPB
    REQUIRE(bus.undo()); // ORDER 7
    CHECK(song().order == std::vector<int> {0, 1, 2});
    REQUIRE(bus.undo()); // DELETE
    CHECK(song().order == std::vector<int> {0, 1, 2, 1});

    model::TrackerSong one;
    one.order = {3};
    CHECK(domain::trk::editOrder(one, OrderOp::Delete, 0, 0) == -1);
    CHECK(domain::trk::editOrder(one, OrderOp::Repeat, 1, 0) == -1);
}

TEST_CASE("trk song: placeOf — the order position, pattern and row at a song row", "[domain][trk][arranger]")
{
    model::TrackerSong s;
    s.patterns.resize(3);
    s.patterns[1].rows = 16;
    s.order = {1, 0, 1};
    using P = domain::trk::SongPlace;
    auto same = [](P a, P b) { return a.pos == b.pos && a.pattern == b.pattern && a.row == b.row; };
    CHECK(same(domain::trk::placeOf(s, -1, -1, 2), P {}));
    CHECK(same(domain::trk::placeOf(s, 5, -1, 2), P {0, 1, 5}));
    CHECK(same(domain::trk::placeOf(s, 16, -1, 2), P {1, 0, 0}));
    CHECK(same(domain::trk::placeOf(s, 80, -1, 2), P {2, 1, 0}));
    CHECK(same(domain::trk::placeOf(s, 96, -1, 2), P {0, 1, 0})); // the song loops
    CHECK(same(domain::trk::placeOf(s, 70, 1, 2), P {-1, 1, 6}));  // a JAM live loop of pattern 01
    s.order.clear();
    CHECK(same(domain::trk::placeOf(s, 70, -1, 2), P {0, 2, 6})); // no order: the edited pattern loops
    CHECK(domain::trk::patternRows(s, 9) == 64);
    s.order = {1, 0, 1};
    CHECK(domain::trk::orderRow(s, 0) == 0);
    CHECK(domain::trk::orderRow(s, 2) == 80);
}

TEST_CASE("trk song: ARRANGER LOOP — one position, SHIFT extends to a range, LOOP inside turns it off; order edits "
          "keep it on its positions; one undo step",
          "[domain][trk][arranger]")
{
    using domain::trk::OrderOp;
    edit::CommandBus bus;
    auto song = [&]() -> const model::TrackerSong& { return bus.project().song; };
    CHECK_FALSE(domain::trk::hasLoop(song()));
    // An empty order list: LOOP starts the song from the looped pattern (position 0).
    REQUIRE(domain::trk::loopAt(bus, 0, false, 2));
    CHECK(song().order == std::vector<int> {2});
    CHECK(song().loopStart == 0);
    CHECK(song().loopEnd == 0);
    for (int i = 0; i < 4; ++i)
        REQUIRE(domain::trk::editOrder(bus, OrderOp::Repeat, 0, 2) >= 0); // 5 positions; the loop stays on 0
    CHECK(song().order.size() == 5);
    CHECK(song().loopStart == 0);
    CHECK(song().loopEnd == 0);
    // LOOP on another position: that one alone. SHIFT + LOOP: from the start to it, or from it to the end.
    REQUIRE(domain::trk::loopAt(bus, 2, false, 2));
    CHECK((song().loopStart == 2 && song().loopEnd == 2));
    REQUIRE(domain::trk::loopAt(bus, 4, true, 2));
    CHECK((song().loopStart == 2 && song().loopEnd == 4));
    REQUIRE(domain::trk::loopAt(bus, 1, true, 2));
    CHECK((song().loopStart == 1 && song().loopEnd == 4));
    REQUIRE(domain::trk::loopAt(bus, 3, true, 2)); // inside: the end comes back to it
    CHECK((song().loopStart == 1 && song().loopEnd == 3));
    CHECK(domain::trk::hasLoop(song()));
    // Order edits: an insert inside grows it, before it moves it, a delete shrinks it.
    REQUIRE(domain::trk::editOrder(bus, OrderOp::Repeat, 2, 2) == 3); // insert at 3 (inside)
    CHECK((song().loopStart == 1 && song().loopEnd == 4));
    REQUIRE(domain::trk::editOrder(bus, OrderOp::New, 0, 2) == 1); // insert at 1 (before)
    CHECK((song().loopStart == 2 && song().loopEnd == 5));
    REQUIRE(domain::trk::editOrder(bus, OrderOp::Delete, 2, 2) >= 0);
    CHECK((song().loopStart == 2 && song().loopEnd == 4));
    REQUIRE(domain::trk::editOrder(bus, OrderOp::Delete, 5, 2) >= 0); // after it: unchanged
    CHECK((song().loopStart == 2 && song().loopEnd == 4));
    // LOOP inside the loop: off. Undo brings it back.
    REQUIRE(domain::trk::loopAt(bus, 3, false, 2));
    CHECK_FALSE(domain::trk::hasLoop(song()));
    CHECK(song().loopStart == -1);
    REQUIRE(bus.undo());
    CHECK((song().loopStart == 2 && song().loopEnd == 4));
    CHECK_FALSE(domain::trk::loopAt(bus, 40, false, 2)); // no such position

    // A one-position loop whose position goes: no loop.
    model::TrackerSong s;
    s.order = {0, 1, 2};
    s.loopStart = s.loopEnd = 1;
    REQUIRE(domain::trk::editOrder(s, OrderOp::Delete, 1, 0) >= 0);
    CHECK(s.loopStart == -1);
    CHECK(s.loopEnd == -1);
}

TEST_CASE("trk song: a pattern's NAME (cut to 16 characters) and COLOUR (−1 / 0xRRGGBB) for ARRANGER (Developer 2026-12-11, "
          "RGB from the picker 2026-12-12)",
          "[domain][trk]")
{
    edit::CommandBus bus;
    REQUIRE(domain::trk::setPatternName(bus, 2, "Chorus"));
    REQUIRE(bus.project().song.patterns.size() == 3); // created when new
    CHECK(bus.project().song.patterns[2].name == "Chorus");
    CHECK_FALSE(domain::trk::setPatternName(bus, 2, "Chorus")); // nothing changed
    // 17 characters, two of them two-byte: cut after the 16th character, never inside one.
    REQUIRE(domain::trk::setPatternName(bus, 2, "\xC3\xA9t\xC3\xA9 0123456789abc"));
    CHECK(bus.project().song.patterns[2].name == "\xC3\xA9t\xC3\xA9 0123456789ab");
    REQUIRE(bus.undo());
    CHECK(bus.project().song.patterns[2].name == "Chorus");

    CHECK(bus.project().song.patterns[2].colour == -1);
    REQUIRE(domain::trk::setPatternColour(bus, 2, 0x3A7FD0));
    CHECK(bus.project().song.patterns[2].colour == 0x3A7FD0);
    CHECK_FALSE(domain::trk::setPatternColour(bus, 2, 0x3A7FD0)); // nothing changed
    REQUIRE(domain::trk::setPatternColour(bus, 2, 0)); // black is a colour, not "none"
    REQUIRE(domain::trk::setPatternColour(bus, 2, model::trk::kColourMax));
    CHECK_FALSE(domain::trk::setPatternColour(bus, 2, model::trk::kColourMax + 1));
    CHECK_FALSE(domain::trk::setPatternColour(bus, 2, -2));
    CHECK_FALSE(domain::trk::setPatternColour(bus, model::trk::kMaxPatterns, 1));
    REQUIRE(domain::trk::setPatternColour(bus, 2, -1));
    CHECK(bus.project().song.patterns[2].colour == -1);
}
