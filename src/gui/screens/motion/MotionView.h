// What TRACK MENU's MOTION bar and the MOTION page know of the recorded motion (v1 ui/screens/motion/MotionLanes.h,
// which read the document's pattern): view "motion" — the selected track's locks in the current pattern. The app
// fills it from the model; null = no motion (NO MOTION).
#pragma once

#include <cstdint>

namespace gui::screens
{
struct MotionView
{
    int length = 16;             // lint-ok: a default pattern length, not a count. The pattern's steps (≤ 64)
    std::uint64_t lanes = 0;     // bit s = lock slot s holds a lock on one of the pattern's steps
    std::uint64_t stepsMask = 0; // bit s = step s (0-based) holds at least one lock
};
} // namespace gui::screens
