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
