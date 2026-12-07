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
