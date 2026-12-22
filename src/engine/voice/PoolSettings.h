// Fork: how a pool instrument's sample plays, as the engine reads it (P1 one pool, DESIGN-v2 §2a): freesp16's own
// sound settings of the instrument — playback (region, loop, reverse, pitch, bypass, stretch), amp envelope and slice
// table (built for its loaded sample). A note whose INSTRUMENT lock names the instrument plays its buffer with these
// on the note's track (the track's voice and envelope lane take the instrument's sound; the track's FX apply).
#pragma once

#include "engine/fx/FxSlotState.h"
#include "engine/mod/AmpEnvelopeParams.h"
#include "engine/mod/LfoStage.h"
#include "engine/voice/PlaybackParams.h"
#include "engine/voice/SliceMap.h"

#include <array>
#include <cstdint>

namespace engine::voice
{
// Fork (0.10.0): a MIDI pool slot (design §6.1): its notes go out as MIDI, no sample voice starts. portMask bit 0 =
// the DIN port, bit 1 = the USB port; channel 0–15; −1 = no program / bank message. hostMask (A7b): the hub slots
// (bit = slot) of a USB host / desktop port the app resolved the slot's port name to — 0 = not connected (or not a
// host port); the app re-resolves it when the ports change.
struct PoolMidi
{
    bool on = false;
    std::uint8_t portMask = 1;
    std::uint8_t channel = 0;
    std::int16_t program = -1, bankMsb = -1, bankLsb = -1;
    std::int8_t transpose = 0;
    bool mono = false;
    std::uint8_t audioIn = 0; // model::AudioReturn
    std::uint16_t sendEarlyTenthsMs = 0;
    std::uint32_t hostMask = 0;
    friend bool operator== (const PoolMidi&, const PoolMidi&) = default;
};

struct PoolSettings
{
    PlaybackParams playback {}; // step locks resolve on top of it, as on a track's settings
    mod::AmpEnvParams env {};
    SliceMap slices {};         // built for its sample's frames (another length: the default grid, SliceMap.h)
    bool sliceNotes = false;    // note semitone n (C-4 = 0) plays slice n, untransposed; outside the slices: silent
    int outputTrack = 0;        // M3: a PLUGIN instrument's OUTPUT TRACK (0–15): its audio plays through that track
    // DESIGN-v2 §2b: its FX1 / FX2 as the instrument FX bank's settings (loaded into the lane of the track that plays
    // it, Engine::loadInstrumentFx).
    std::array<fxbank::FxSlotSettings, fxbank::kInsertUnits> fx {};
    mod::LfoParams lfo {}; // its LFO (destination resolved): the lane's LFO while the track plays it
    PoolMidi midi {}; // fork (0.10.0): on = a MIDI slot
    friend bool operator== (const PoolSettings&, const PoolSettings&) = default;
};
} // namespace engine::voice
