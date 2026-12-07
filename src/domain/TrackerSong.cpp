#include "domain/TrackerSong.h"

#include "edit/CommandBus.h"
#include "edit/SetValue.h"
#include "model/Project.h"

#include <algorithm>
#include <tuple>

namespace domain::trk
{
namespace
{
namespace T = model::trk;
auto key(const model::TrkCell& c) noexcept { return std::tuple(c.track, c.column, c.row); }
bool inside(const model::TrkPattern& p, int track, int column, int row) noexcept
{
    return track >= 0 && track < T::kTracks && column >= 0 && column < T::kMaxNoteColumns && row >= 0 && row < p.rows;
}
// The song, exchanged whole (one undo step). Structure::Name: no engine sync yet (M1 adds the player's).
edit::ExchangeSlot<model::TrackerSong> songValue() noexcept
{
    return {[](model::Project& p, const edit::StructuralChange&) noexcept -> model::TrackerSong& { return p.song; },
            {edit::Structure::Name, core::Scope::project(), {}}};
}
bool commit(edit::CommandBus& bus, model::TrackerSong next, std::string_view label)
{
    if (next == bus.project().song)
        return false;
    bus.execute(edit::makeSetValue(label, songValue(), std::move(next), edit::Coalesce::No));
    return true;
}
} // namespace

const model::TrkCell* cellAt(const model::TrkPattern& p, int track, int column, int row) noexcept
{
    model::TrkCell probe;
    probe.track = static_cast<std::uint8_t>(track);
    probe.column = static_cast<std::uint8_t>(column);
    probe.row = static_cast<std::uint16_t>(row);
    const auto it = std::lower_bound(p.cells.begin(), p.cells.end(), probe,
                                     [](const model::TrkCell& a, const model::TrkCell& b) { return key(a) < key(b); });
    return it != p.cells.end() && key(*it) == key(probe) ? &*it : nullptr;
}

bool setCell(model::TrkPattern& p, const model::TrkCell& cell)
{
    if (! inside(p, cell.track, cell.column, cell.row))
        return false;
    const auto it = std::lower_bound(p.cells.begin(), p.cells.end(), cell,
                                     [](const model::TrkCell& a, const model::TrkCell& b) { return key(a) < key(b); });
    const bool there = it != p.cells.end() && key(*it) == key(cell);
    if (cell.empty())
    {
        if (! there)
            return false;
        p.cells.erase(it);
        return true;
    }
    if (there)
    {
        if (*it == cell)
            return false;
        *it = cell;
        return true;
    }
    p.cells.insert(it, cell);
    return true;
}

bool ensurePattern(model::TrackerSong& s, int index)
{
    if (index < 0 || index >= T::kMaxPatterns)
        return false;
    if (static_cast<int>(s.patterns.size()) <= index)
        s.patterns.resize(static_cast<std::size_t>(index + 1));
    return true;
}

bool setCell(edit::CommandBus& bus, int pattern, const model::TrkCell& cell)
{
    auto next = bus.project().song;
    if (! ensurePattern(next, pattern) || ! setCell(next.patterns[static_cast<std::size_t>(pattern)], cell))
        return false;
    return commit(bus, std::move(next), "CELL");
}

bool setPatternRows(edit::CommandBus& bus, int pattern, int rows)
{
    auto next = bus.project().song;
    if (! ensurePattern(next, pattern))
        return false;
    auto& p = next.patterns[static_cast<std::size_t>(pattern)];
    p.rows = std::clamp(rows, 1, T::kMaxRows);
    std::erase_if(p.cells, [&](const model::TrkCell& c) { return c.row >= p.rows; });
    return commit(bus, std::move(next), "PATTERN LENGTH");
}
bool shiftRows(model::TrkPattern& p, int track, int row, bool insert)
{
    if (track < 0 || track >= T::kTracks || row < 0 || row >= p.rows)
        return false;
    std::vector<model::TrkCell> moved;
    std::erase_if(p.cells, [&](const model::TrkCell& c) {
        if (c.track != track || c.row < row)
            return false;
        if (insert ? c.row + 1 < p.rows : c.row > row)
        {
            auto m = c;
            m.row = static_cast<std::uint16_t>(insert ? c.row + 1 : c.row - 1);
            moved.push_back(m);
        }
        return true;
    });
    for (const auto& c : moved)
        setCell(p, c);
    return true;
}

bool shiftRows(edit::CommandBus& bus, int pattern, int track, int row, bool insert)
{
    auto next = bus.project().song;
    if (! ensurePattern(next, pattern) || ! shiftRows(next.patterns[static_cast<std::size_t>(pattern)], track, row, insert))
        return false;
    return commit(bus, std::move(next), insert ? "INSERT ROW" : "DELETE ROW");
}
} // namespace domain::trk
