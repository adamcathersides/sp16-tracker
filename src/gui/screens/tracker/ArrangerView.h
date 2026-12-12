// The ARRANGER's data (view "arranger"; fork, tracker-first DESIGN-v2 §2c): the song's
// order list, each position's pattern and length, where the song plays. Filled by app/views/track/Tracker.cpp.
// Null: one position playing pattern 00, stopped.
#pragma once

#include <array>
#include <cstdint>
#include <functional>
#include <string_view>

namespace gui::screens
{
struct ArrangerView
{
    static constexpr int kMaxPositions = 256; // model::trk::kMaxOrder
    int count = 1;          // positions shown (≥ 1: an empty order list shows the looped pattern as position 00)
    bool implicit = true;   // the order list is empty (position 00 = the pattern TRACKER edits, looped)
    std::array<std::int16_t, kMaxPositions> pattern {};  // each position's pattern
    std::array<std::int16_t, kMaxPositions> rows {};     // … its length
    std::array<std::uint8_t, kMaxPositions> hasNotes {}; // … 1 when it holds notes
    std::array<std::int32_t, kMaxPositions> colour = [] { // … its pattern's COLOUR (−1 = none, else 0xRRGGBB)
        std::array<std::int32_t, kMaxPositions> c {};
        c.fill(-1);
        return c;
    }();
    std::array<std::array<char, 68>, kMaxPositions> name {}; // … its pattern's NAME (UTF-8, ≤ 16 characters)
    int playingPos = -1;    // the position playing (−1 = stopped or a LIVE loop)
    int playRow = -1;       // the row in it
    int liveLoop = -1;      // the pattern LIVE loops now (−1 = none: the song plays)
    // The mode (Developer 2026-12-11): ARRANGEMENT (the order list) or LIVE (a pattern loops, STEP keys queue the next).
    int live = -1;          // the LIVE pattern asked for (setting tracker.livePattern; −1 = ARRANGEMENT)
    int queued = -2;        // queued in the engine: a pattern, −1 = back to ARRANGEMENT, −2 = nothing
    int songPattern = 0;    // the pattern the arrangement plays now (stopped: the one TRACKER edits)
    int loopStart = -1, loopEnd = -1; // ARRANGER LOOP (0.3.0): the positions that repeat (inclusive), −1 = no loop
    int cuePos = -1;        // ARRANGER JUMP while stopped: the position PLAY starts from (−1 = the song's start)
    std::function<void(int pattern, std::string_view name)> setName; // ARRANGER's NAME (text: no UiCommand)
    // The colours picked last in the colour picker (newest first; a preference, shared by every project).
    static constexpr int kRecentColours = 8;
    std::array<std::int32_t, kRecentColours> recent {}; // 0xRRGGBB
    int recentCount = 0;
    int editedPattern = 0;  // the pattern TRACKER edits
    int lpb = 4;            // the song's lines per beat
};
} // namespace gui::screens
