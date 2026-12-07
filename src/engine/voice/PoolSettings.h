// Fork, tracker-first M2: how a pool instrument's sample plays (model::TrackerInstrument's playback fields, as the
// engine reads them): its region and loop (frames, clamped against the buffer by the voice, PLY-001), its pitch
// offset and its gain. A note with the INSTRUMENT lock plays these instead of the track's playback settings; the
// track's envelope and FX still apply.
#pragma once

#include "engine/voice/PlaybackParams.h"

namespace engine::voice
{
struct PoolSettings
{
    Region region {};          // start, loopStart, length (kWholeSample = to the end), loop, reverse
    float pitchCents = 0.0f;   // transpose × 100 + fine
    float gain = 1.0f;         // volume / 127
    friend bool operator== (const PoolSettings&, const PoolSettings&) = default;
};
} // namespace engine::voice
