// The ARRANGER's data (view "arranger"; fork, tracker-first DESIGN-v2 §2c — Renoise's pattern sequencer): the song's
// order list, each position's pattern and length, where the song plays. Filled by app/views/track/Tracker.cpp.
// Null: one position playing pattern 00, stopped.
#pragma once

#include <array>
#include <cstdint>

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
    int playingPos = -1;    // the position playing (−1 = stopped or a JAM live loop)
    int playRow = -1;       // the row in it
    int liveLoop = -1;      // the pattern JAM loops live (−1 = none: the song plays)
    int editedPattern = 0;  // the pattern TRACKER edits
    int lpb = 4;            // the song's lines per beat
};
} // namespace gui::screens
