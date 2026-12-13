// The PHRASE screen's data (view "tracker.phrase"; fork: DESIGN-v2.md appendix A2): the phrase being edited — the instrument and
// phrase chosen with trk.phraseFocus — its properties and lines. Filled by app/views/track/Tracker.cpp.
#pragma once

#include <array>
#include <cstdint>

namespace gui::screens
{
struct PhraseView
{
    static constexpr int kMaxLines = 64;
    static constexpr std::int8_t kNoNote = -1, kNoteOff = -2;
    int instrument = -1;  // the instrument being edited (−1 = none chosen / empty slot)
    int phrase = -1;      // the phrase being edited (−1 = it has none yet)
    int phraseCount = 0;  // the instrument's phrases
    int playing = -1;     // the phrase its notes play (−1 = phrases off)
    std::array<char, 16> name {}; // the instrument's name
    int lines = 16, lpb = 4, baseNote = 60;
    bool loop = true;
    std::array<std::int8_t, kMaxLines> note {};      // per line: MIDI note, kNoNote, kNoteOff
    std::array<std::uint8_t, kMaxLines> velocity {};
};
} // namespace gui::screens
