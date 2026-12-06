// The TRACKER screen's pattern data (view "tracker"; fork: freesp16-tracker DESIGN.md §5): every track's cells of the
// current scene / pattern as tracker rows, and the playing row. Filled by app/views/track/Tracker.cpp. Null: an empty
// 16-row pattern, nothing playing.
#pragma once

#include "core/Limits.h"

#include <array>
#include <cstdint>

namespace gui::screens
{
enum class TrackerCellKind : std::uint8_t { Empty, Full, Half, Param };
enum class TrackerTrackKind : std::uint8_t { Sample, Thru, Midi, As1, Plugin };

struct TrackerCellView
{
    TrackerCellKind kind = TrackerCellKind::Empty;
    std::int16_t note = -1;     // MIDI note the step plays, −1 = none (empty or PARAM step)
    std::uint8_t velocity = 0;  // 1–127 when the step holds a trigger
    std::uint8_t locks = 0;     // how many locks the step holds besides its note lock
    std::uint8_t fxSlot = 0xFF; // the first of those locks (model LockSlot index), 0xFF = none
    float fxValue = 0;          // … and its value (the parameter's unit)
};

struct TrackerTrackView
{
    TrackerTrackKind kind = TrackerTrackKind::Sample;
    bool muted = false;
    std::uint8_t length = 0; // TRACK LENGTH, 0 = the pattern's
    std::int16_t noteMin = 36, noteMax = 84;
};

struct TrackerView
{
    int patternLength = 16;                                   // 1–64 rows
    int playStep = 0;                                         // the playing row 1–64, 0 = not playing this pattern
    float playFraction = 0;                                   // position inside the playing row 0–1
    int clipTracks = 0, clipRows = 0;                         // the BLOCK clipboard's size (0 = empty)
    std::array<TrackerTrackView, core::kTracks> tracks {};
    std::array<std::array<TrackerCellView, core::kStepsPerPattern>, core::kTracks> cells {}; // [track][row]
};
} // namespace gui::screens
