// Fork, tracker-first M2: how a pool instrument's sample plays (model::TrackerInstrument's playback fields, as the
// engine reads them): its region and loop (frames, clamped against the buffer by the voice, PLY-001), its pitch
// offset, its volume and (M2.2) its own amp envelope. A note with the INSTRUMENT lock plays these instead of the
// track's playback settings (and, with `envelope`, instead of the track's envelope); the track's FX still apply.
#pragma once

#include "engine/voice/PlaybackParams.h"

namespace engine::voice
{
struct PoolSettings
{
    Region region {};          // start, loopStart, length (kWholeSample = to the end), loop, reverse
    float pitchCents = 0.0f;   // transpose × 100 + fine
    int volume = 127;          // the envelope's level (env VELOCITY lock) for its notes; 127 = the track's own
    bool envelope = false;     // its own ATTACK / HOLD / RELEASE (locks), else the track's envelope
    int attack = 0, hold = 128, release = 0;
    int slices = 0;            // M2.3: 0 = off, else equal slices of the region; note semitone n (C-4 = 0) plays slice n
    int outputTrack = 0;       // M3: a PLUGIN instrument's OUTPUT TRACK (0–15): its audio plays through that track
    friend bool operator== (const PoolSettings&, const PoolSettings&) = default;
};
} // namespace engine::voice
