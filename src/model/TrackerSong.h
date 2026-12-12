// Fork, tracker-first (docs/tracker/DESIGN-v2.md §3): the tracker's song — patterns of rows × tracks × columns, the
// order list, the tracks' column layout and the timing. Instruments are Project::instruments (TrackerInstrument).
//
// Expandable by design: a pattern holds only its non-empty cells (sparse, sorted by track, column, row), so its rows,
// the note / FX columns per track and the number of tracks are counts in the data, bounded only by the limits below
// (raise them, the file format stays).
#pragma once

#include "model/Unknown.h"

#include <cstdint>
#include <string>
#include <vector>

namespace model
{
namespace trk
{
inline constexpr int kTracks = 16;          // tracks (mixer strips) in a song
inline constexpr int kMaxRows = 256;        // rows per pattern
inline constexpr int kMaxNoteColumns = 4;   // note columns per track (1 to start)
inline constexpr int kMaxFxColumns = 2;     // effect columns per track
inline constexpr int kMaxPatterns = 256;    // patterns per song
inline constexpr int kMaxOrder = 256;       // entries in the order list
inline constexpr int kNoteNone = -1, kNoteOff = -2, kNoteCut = -3; // Cell::note besides MIDI 0–119
inline constexpr int kNone = -1;            // no instrument / no volume
inline constexpr int kColourMax = 0xFFFFFF; // TrkPattern::colour: −1 = none, 0–kColourMax = 0xRRGGBB
} // namespace trk

struct TrkFx
{
    std::uint8_t command = 0; // 0 = none; tracker letters/digits as ASCII ('0'…'9', 'A'…'Z')
    std::uint8_t param = 0;   // 00–FF
    friend bool operator== (const TrkFx&, const TrkFx&) = default;
};

struct TrkCell
{
    std::uint8_t track = 0, column = 0; // note column (fx columns travel with it)
    std::uint16_t row = 0;
    std::int8_t note = trk::kNoteNone;       // MIDI 0–119, kNoteOff, kNoteCut, kNoteNone
    std::int16_t instrument = trk::kNone;    // 0–127, kNone
    std::int16_t velocity = trk::kNone;      // VEL: the note's start velocity 0–128, kNone (= full)
    std::int16_t level = trk::kNone;         // VOL (Developer 2026-12-12): the track's instrument level 0–128 from this row
                                             // on (holds until the next VOL; with or without a note), kNone
    TrkFx fx1 {}, fx2 {};
    std::int8_t delay = 0;                   // micro timing, 1/24 row (−23…+23): live recording
    bool empty() const noexcept
    {
        return note == trk::kNoteNone && instrument == trk::kNone && velocity == trk::kNone && level == trk::kNone &&
               fx1.command == 0 &&
               fx2.command == 0;
    }
    friend bool operator== (const TrkCell&, const TrkCell&) = default;
};

struct TrkPattern
{
    std::string name {};            // ARRANGER's NAME (≤ 16 characters, empty = none)
    int rows = 64;                  // 1–trk::kMaxRows
    int colour = -1;                // ARRANGER's COLOUR: −1 = none, else 0xRRGGBB (trk::kColourMax)
    std::vector<TrkCell> cells {};  // sparse, sorted by (track, column, row), no empty cells
    Unknown unknown {};
    friend bool operator== (const TrkPattern&, const TrkPattern&) = default;
};

struct TrkTrack // a track's column layout (its mixer strip is the scene's Track: volume, FX, output …)
{
    std::string name {};
    int noteColumns = 1; // 1–trk::kMaxNoteColumns
    int fxColumns = 1;   // 0–trk::kMaxFxColumns
    Unknown unknown {};
    friend bool operator== (const TrkTrack&, const TrkTrack&) = default;
};

struct TrackerSong
{
    int lpb = 4;   // lines (rows) per beat
    int speed = 6; // ticks per row (effect commands)
    std::vector<TrkPattern> patterns {}; // ≤ trk::kMaxPatterns
    std::vector<int> order {};           // pattern indices, ≤ trk::kMaxOrder
    std::vector<TrkTrack> tracks {};     // ≤ trk::kTracks (missing = defaults)
    // P3 JAM KIT (DESIGN-v2 §2a): the pool instrument each pad plays in PLAY mode, on the pad's track (pad n = track
    // n: its strip, mute, FX). ≤ 16 entries; a missing one or −1 = slot n (pads 1–16 play instruments 01–16).
    std::vector<int> kit {};
    // ARRANGER LOOP (0.3.0): order positions loopStart–loopEnd (inclusive) repeat while the arrangement plays;
    // loopStart −1 = no loop.
    int loopStart = -1, loopEnd = -1;
    Unknown unknown {};
    friend bool operator== (const TrackerSong&, const TrackerSong&) = default;
};
} // namespace model
