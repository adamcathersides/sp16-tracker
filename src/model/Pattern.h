// Patterns of a scene (plan §4.1). The tracker's notes live in the song (model/TrackerSong.h); what is left of the old
// step sequencer's pattern is what the mixer still reads of the current one: its length (the switcher's pass, the
// mute latch's boundary), the pattern mutes / solos and the XFADER groups. Its steps, locks and track lengths went in
// the 0.9.0 clean-up (tags retired in fields.def).
#pragma once

#include "core/Limits.h"
#include "model/Enums.h"
#include "model/Unknown.h"

#include <array>

namespace model
{
struct Pattern
{
    int length = 16; // 4–64 (A p.83); files may hold 1–64
    std::array<bool, core::kTracks> trackMutes {}, trackSolos {};
    // XFADER: the tracks in the crossfader's group B (the others are in A); a pattern never set: 9–16 in B.
    std::array<bool, core::kTracks> xfadeB {false, false, false, false, false, false, false, false,
                                            true,  true,  true,  true,  true,  true,  true,  true};
    Unknown unknown {};
    friend bool operator== (const Pattern&, const Pattern&) = default;
};
} // namespace model
