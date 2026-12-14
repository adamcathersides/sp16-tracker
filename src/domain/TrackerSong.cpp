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

bool setKit(edit::CommandBus& bus, int pad, int instrument)
{
    if (pad < 0 || pad >= core::kPads || instrument < -1 || instrument >= model::kTrackerInstruments)
        return false;
    auto song = bus.project().song;
    auto& kit = song.kit;
    if (static_cast<int>(kit.size()) <= pad)
        kit.resize(static_cast<std::size_t>(core::kPads), -1);
    kit[static_cast<std::size_t>(pad)] = instrument == pad ? -1 : instrument; // slot n is the default
    while (! kit.empty() && kit.back() < 0)
        kit.pop_back();
    return commit(bus, std::move(song), "KIT");
}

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

int freePattern(const model::TrackerSong& s, int fallback)
{
    for (int i = 0; i < T::kMaxPatterns; ++i)
    {
        if (i == fallback && s.order.empty())
            continue;
        if (std::find(s.order.begin(), s.order.end(), i) != s.order.end())
            continue;
        if (i < static_cast<int>(s.patterns.size()) && ! s.patterns[static_cast<std::size_t>(i)].cells.empty())
            continue;
        return i;
    }
    return -1;
}

int patternRows(const model::TrackerSong& s, int pattern) noexcept
{
    return pattern >= 0 && pattern < static_cast<int>(s.patterns.size())
               ? std::clamp(s.patterns[static_cast<std::size_t>(pattern)].rows, 1, T::kMaxRows)
               : model::TrkPattern {}.rows;
}

model::TrackerSong songOfPattern(const model::TrackerSong& s, int pattern, int times)
{
    model::TrackerSong song = s;
    pattern = std::clamp(pattern, 0, T::kMaxPatterns - 1);
    if (static_cast<int>(song.patterns.size()) <= pattern)
        song.patterns.resize(static_cast<std::size_t>(pattern + 1));
    song.order.assign(static_cast<std::size_t>(std::max(1, times)), pattern);
    song.loopStart = song.loopEnd = -1; // the ARRANGER LOOP is the arrangement's
    return song;
}

SongPlace placeOf(const model::TrackerSong& s, int row, int live, int fallback) noexcept
{
    if (row < 0)
        return {};
    if (live >= 0)
        return {-1, live, row % patternRows(s, live)};
    if (s.order.empty())
        return {0, fallback, row % patternRows(s, fallback)};
    int total = 0;
    for (const int p : s.order)
        total += patternRows(s, p);
    row %= std::max(1, total);
    for (int i = 0; i < static_cast<int>(s.order.size()); ++i)
    {
        const int n = patternRows(s, s.order[static_cast<std::size_t>(i)]);
        if (row < n)
            return {i, s.order[static_cast<std::size_t>(i)], row};
        row -= n;
    }
    return {};
}

int orderRow(const model::TrackerSong& s, int pos) noexcept
{
    int row = 0;
    for (int i = 0; i < std::min(pos, static_cast<int>(s.order.size())); ++i)
        row += patternRows(s, s.order[static_cast<std::size_t>(i)]);
    return row;
}

bool hasLoop(const model::TrackerSong& s) noexcept
{
    return s.loopStart >= 0 && s.loopStart <= s.loopEnd && s.loopEnd < static_cast<int>(s.order.size());
}

bool loopAt(model::TrackerSong& s, int pos, bool extend, int fallback)
{
    if (s.order.empty()) // the looped pattern becomes the first position
        s.order.push_back(std::clamp(fallback, 0, T::kMaxPatterns - 1));
    if (pos < 0 || pos >= static_cast<int>(s.order.size()))
        return false;
    const bool has = hasLoop(s);
    if (has && extend)
    {
        if (pos < s.loopStart)
            s.loopStart = pos;
        else
            s.loopEnd = pos;
    }
    else if (has && pos >= s.loopStart && pos <= s.loopEnd)
        s.loopStart = s.loopEnd = -1;
    else
        s.loopStart = s.loopEnd = pos;
    return true;
}

bool loopAt(edit::CommandBus& bus, int pos, bool extend, int fallback)
{
    auto next = bus.project().song;
    if (! loopAt(next, pos, extend, fallback) || next == bus.project().song)
        return false;
    return commit(bus, std::move(next), "LOOP");
}

namespace
{
// ARRANGER LOOP: a position inserted at `at` (+1) or removed from it (−1) keeps the loop on the same positions (an
// insert inside the loop grows it; a removed position shrinks it; the loop's last position removed: no loop).
void shiftLoop(model::TrackerSong& s, int at, int delta)
{
    if (s.loopStart < 0)
        return;
    if (delta > 0)
    {
        s.loopStart += s.loopStart >= at ? 1 : 0;
        s.loopEnd += s.loopEnd >= at ? 1 : 0;
        return;
    }
    if (s.loopStart == at && s.loopEnd == at)
    {
        s.loopStart = s.loopEnd = -1;
        return;
    }
    s.loopStart -= s.loopStart > at ? 1 : 0;
    s.loopEnd -= s.loopEnd >= at ? 1 : 0;
}
} // namespace

int editOrder(model::TrackerSong& s, OrderOp op, int pos, int fallback)
{
    if (s.order.empty()) // the looped pattern becomes the first position
        s.order.push_back(std::clamp(fallback, 0, T::kMaxPatterns - 1));
    const int n = static_cast<int>(s.order.size());
    if (pos < 0 || pos >= n)
        return -1;
    const auto at = [&](int i) { return s.order.begin() + i; };
    switch (op)
    {
    case OrderOp::New:
    case OrderOp::Clone:
    {
        if (n >= T::kMaxOrder)
            return -1;
        const int src = s.order[static_cast<std::size_t>(pos)];
        const int fresh = freePattern(s, fallback);
        if (fresh < 0 || ! ensurePattern(s, std::max(fresh, src)))
            return -1;
        auto& dst = s.patterns[static_cast<std::size_t>(fresh)];
        if (op == OrderOp::Clone)
            dst = s.patterns[static_cast<std::size_t>(src)];
        else
            dst = model::TrkPattern {.rows = s.patterns[static_cast<std::size_t>(src)].rows}; // the same length
        s.order.insert(at(pos + 1), fresh);
        shiftLoop(s, pos + 1, 1);
        return pos + 1;
    }
    case OrderOp::Repeat:
        if (n >= T::kMaxOrder)
            return -1;
        s.order.insert(at(pos + 1), s.order[static_cast<std::size_t>(pos)]);
        shiftLoop(s, pos + 1, 1);
        return pos + 1;
    case OrderOp::Delete:
        if (n <= 1)
            return -1;
        s.order.erase(at(pos));
        shiftLoop(s, pos, -1);
        return std::min(pos, n - 2);
    case OrderOp::MoveUp:
        if (pos == 0)
            return -1;
        std::swap(s.order[static_cast<std::size_t>(pos)], s.order[static_cast<std::size_t>(pos - 1)]);
        return pos - 1;
    case OrderOp::MoveDown:
        if (pos + 1 >= n)
            return -1;
        std::swap(s.order[static_cast<std::size_t>(pos)], s.order[static_cast<std::size_t>(pos + 1)]);
        return pos + 1;
    }
    return -1;
}

int editOrder(edit::CommandBus& bus, OrderOp op, int pos, int fallback)
{
    auto next = bus.project().song;
    const int cursor = editOrder(next, op, pos, fallback);
    if (cursor < 0 || ! commit(bus, std::move(next), "ORDER"))
        return -1;
    return cursor;
}

bool setOrderPattern(edit::CommandBus& bus, int pos, int pattern, int fallback)
{
    auto next = bus.project().song;
    if (next.order.empty())
        next.order.push_back(std::clamp(fallback, 0, T::kMaxPatterns - 1));
    if (pos < 0 || pos >= static_cast<int>(next.order.size()) || ! ensurePattern(next, pattern))
        return false;
    next.order[static_cast<std::size_t>(pos)] = pattern;
    ensurePattern(next, *std::max_element(next.order.begin(), next.order.end()));
    return commit(bus, std::move(next), "ORDER");
}

bool setLpb(edit::CommandBus& bus, int lpb)
{
    auto next = bus.project().song;
    next.lpb = std::clamp(lpb, 1, 32); // SongBuilder's range
    return commit(bus, std::move(next), "LPB");
}

bool setPatternName(edit::CommandBus& bus, int pattern, std::string_view name)
{
    auto next = bus.project().song;
    if (! ensurePattern(next, pattern))
        return false;
    std::size_t end = 0; // cut after kPatternNameMax UTF-8 code points
    for (int chars = 0; end < name.size(); ++end)
        if ((static_cast<unsigned char>(name[end]) & 0xC0u) != 0x80u && chars++ == kPatternNameMax) // lint-ok: UTF-8 lead bytes
            break;
    next.patterns[static_cast<std::size_t>(pattern)].name = std::string(name.substr(0, end));
    return commit(bus, std::move(next), "PATTERN NAME");
}

bool setPatternColour(edit::CommandBus& bus, int pattern, int colour)
{
    auto next = bus.project().song;
    if (colour < -1 || colour > model::trk::kColourMax || ! ensurePattern(next, pattern))
        return false;
    next.patterns[static_cast<std::size_t>(pattern)].colour = colour;
    if (next == bus.project().song)
        return false;
    bus.execute(edit::makeSetValue("PATTERN COLOUR", songValue(), std::move(next), edit::Coalesce::Yes));
    return true;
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

Block block(int trackA, int rowA, int trackB, int rowB, int rows) noexcept
{
    const int lastRow = std::clamp(rows, 1, T::kMaxRows) - 1;
    Block b;
    b.track0 = std::clamp(std::min(trackA, trackB), 0, T::kTracks - 1);
    b.track1 = std::clamp(std::max(trackA, trackB), 0, T::kTracks - 1);
    b.row0 = std::clamp(std::min(rowA, rowB), 0, lastRow);
    b.row1 = std::clamp(std::max(rowA, rowB), 0, lastRow);
    return b;
}

namespace
{
bool inBlock(const model::TrkCell& c, const Block& b) noexcept
{
    return c.track >= b.track0 && c.track <= b.track1 && c.row >= b.row0 && c.row <= b.row1;
}
} // namespace

Clip copy(const model::TrkPattern& p, Block b)
{
    Clip clip;
    if (b.empty())
        return clip;
    b.row1 = std::min(b.row1, p.rows - 1);
    if (b.row1 < b.row0)
        return clip;
    clip.tracks = b.track1 - b.track0 + 1;
    clip.rows = b.row1 - b.row0 + 1;
    for (const auto& c : p.cells) // sorted by (track, column, row): the relative cells stay sorted
        if (inBlock(c, b))
        {
            auto r = c;
            r.track = static_cast<std::uint8_t>(c.track - b.track0);
            r.row = static_cast<std::uint16_t>(c.row - b.row0);
            clip.cells.push_back(r);
        }
    return clip;
}

int clearBlock(model::TrkPattern& p, Block b)
{
    if (b.empty())
        return 0;
    return static_cast<int>(std::erase_if(p.cells, [&](const model::TrkCell& c) { return inBlock(c, b); }));
}

bool paste(model::TrkPattern& p, int track, int row, const Clip& clip)
{
    if (clip.empty() || track < 0 || track >= T::kTracks || row < 0 || row >= p.rows)
        return false;
    const auto before = p.cells;
    Block target;
    target.track0 = track;
    target.track1 = std::min(track + clip.tracks - 1, T::kTracks - 1);
    target.row0 = row;
    target.row1 = std::min(row + clip.rows - 1, p.rows - 1);
    clearBlock(p, target);
    for (auto c : clip.cells)
    {
        const int t = track + c.track, r = row + c.row;
        if (t > target.track1 || r > target.row1)
            continue;
        c.track = static_cast<std::uint8_t>(t);
        c.row = static_cast<std::uint16_t>(r);
        setCell(p, c);
    }
    return p.cells != before;
}

int clearBlock(edit::CommandBus& bus, int pattern, Block b)
{
    const auto& song = bus.project().song;
    if (pattern < 0 || pattern >= static_cast<int>(song.patterns.size()))
        return 0;
    auto next = song;
    const int n = clearBlock(next.patterns[static_cast<std::size_t>(pattern)], b);
    if (n > 0)
        commit(bus, std::move(next), "CLEAR BLOCK");
    return n;
}

bool paste(edit::CommandBus& bus, int pattern, int track, int row, const Clip& clip)
{
    auto next = bus.project().song;
    if (! ensurePattern(next, pattern) || ! paste(next.patterns[static_cast<std::size_t>(pattern)], track, row, clip))
        return false;
    return commit(bus, std::move(next), "PASTE");
}
} // namespace domain::trk
