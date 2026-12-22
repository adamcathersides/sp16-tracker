// The TRACKER screen's pattern data (view "tracker"; fork: DESIGN-v2.md): every track's cells of the
// current scene / pattern as tracker rows, and the playing row. Filled by app/views/track/Tracker.cpp. Null: an empty
// 16-row pattern, nothing playing.
#pragma once

#include "core/Limits.h"

#include <array>
#include <cstdint>

namespace gui::screens
{
enum class TrackerCellKind : std::uint8_t { Empty, Full, Half, Param };

struct TrackerCellView
{
    TrackerCellKind kind = TrackerCellKind::Empty;
    std::int16_t note = -1;     // MIDI note the step plays, −1 = none (empty or PARAM step), −2 OFF, −3 CUT (song mode)
    std::uint8_t velocity = 0;  // 1–127 when the step holds a trigger
    std::int8_t instrument = -1; // INSTR 0–127 (its INSTRUMENT lock), −1 = none: the track's own sound
    std::uint8_t locks = 0;     // how many locks the step holds besides its note and INSTR locks
    std::uint8_t fxSlot = 0xFF; // the first of those locks (model LockSlot index), 0xFF = none
    float fxValue = 0;          // … and its value (the parameter's unit)
    std::int16_t slice = -1;    // Sxx (song cell fx1): the note plays from slice xx (0-based), −1 = none
    std::int16_t level = -1;    // VOL 0–128 (the track's instrument level from this row on), −1 = none
    char fxCommand = 0;         // the FX column (song cell fx1): 'S' slice, 'W' send amount, 0 = none
    std::uint8_t fxParam = 0;   // … its value 00–FF
};

struct TrackerTrackView
{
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
    // The project's instruments (INSTR 00–7F): how many slots, and each one's name ("" = empty slot) and state.
    static constexpr int kInstruments = 128;
    static constexpr std::size_t kNameChars = 16;
    static constexpr int kPhrasesPerInstrument = 16; // model::kPhrasesPerInstrument
    int instrumentCount = 0;
    std::array<std::array<char, kNameChars>, kInstruments> instrumentNames {};
    std::array<std::uint8_t, kInstruments> instrumentState {}; // 0 empty, 1 loading, 2 loaded, 3 missing
    enum class InstrumentKind : std::uint8_t { Sample, Plugin, Midi };
    std::array<InstrumentKind, kInstruments> instrumentKind {}; // what a slot holds (samples, plug-ins, 0.10.0: MIDI)
    std::array<std::int8_t, kInstruments> instrumentPhrases {}; // how many phrases each holds
    std::array<std::int8_t, kInstruments> instrumentPlaying {}; // the phrase its notes play, −1 = phrases off
    // Fork 0.10.0 (design §6.5): a MIDI slot's settings (model::MidiInstrument) and what its page tells about it.
    struct MidiPlay
    {
        int port = 0;                   // 0 DIN, 1 USB, 2 BOTH, 3 HOST (A7b: a USB host / desktop port by name)
        // HOST: the device's name (saved in the slot) and where it is in midiHostPorts (−1 = not connected now).
        // hostConnected: attached now (in the list, or as one of the DIN / USB slots on a desktop).
        int hostIndex = -1;
        bool hostConnected = false;
        std::array<char, 32> hostName {};
        int channel = 1;                // 1–16
        int program = -1, bankMsb = -1, bankLsb = -1; // −1 = none, 0–127
        int transpose = 0;              // −48…+48
        bool mono = false;              // VOICES MONO (else POLY)
        int audioIn = 1;                // 0 OFF, 1 STEREO, 2 L, 3 R
        int sendEarly = 0;              // SEND EARLY in 0.1 ms (0–1000)
        // Its audio return (engine::sources::planReturns over the pool): kReturnOwn = its own on `returnTrack`,
        // kReturnShared = slot `returnOwner`'s on `returnTrack` (that slot's FX run on it), kReturnClash = refused:
        // LINE IN plays on `returnTrack` already (another slot's return).
        static constexpr int kReturnOff = 0, kReturnOwn = 1, kReturnShared = 2, kReturnClash = 3;
        int returnState = kReturnOff, returnTrack = 0, returnOwner = -1;
        // MEASURE: the last result — hits 0–5 (≥ 3 wrote SEND EARLY), kMeasuring, kNotMeasured, or the engine's
        // refused (−1) / cancelled (−2); latencyTenths = the median round trip in 0.1 ms (may exceed SEND EARLY's 100 ms).
        // kNoResult: no result came within 8 s of MEASURE (the app gave up waiting; MEASURE may be pressed again).
        static constexpr int kNotMeasured = -4, kMeasuring = -3, kNoResult = -5;
        int latencyHits = kNotMeasured, latencyTenths = 0;
    };
    // trk.insParam's field numbers for a MIDI slot (= domain::InstrumentField; app/views/track/Tracker.cpp asserts it).
    struct MidiField
    {
        static constexpr int kOutputTrack = 13, kPort = 14, kChannel = 15, kProgram = 16, kBankMsb = 17, kBankLsb = 18,
                             kTranspose = 19, kVoices = 20, kAudioIn = 21, kSendEarly = 22,
                             kHostPort = 23; // A7b: c = the index in midiHostPorts (the app names it)
    };
    // Fork, tracker-first M2: each instrument's playback settings (INSTRUMENT page). Positions in frames of its sample;
    // frames 0 = not loaded (positions cannot be shown as a share of it yet).
    struct InstrumentPlay
    {
        std::int64_t frames = 0, start = 0, end = 0, loopStart = 0;
        bool loop = false, reverse = false;
        int transpose = 0, fine = 0, volume = 127;
        bool envelope = false; // M2.2: its own envelope (display indices as env.*)
        int attack = 0, hold = 128, release = 0;
        int slices = 0; // M2.3: 0 = off
        int area = 0;   // P3 JAM: SET SLICE's AREA (SLICE pads play 16 · area + pad)
        int outputTrack = 0; // M3: a PLUGIN instrument's OUTPUT TRACK 0–15
        int entryVelocity = 0; // ENTRY VEL (AMP ENVELOPE knob 6): 0 = the pad's velocity, else every entered note's
        MidiPlay midi {};      // 0.10.0: a MIDI slot's (InstrumentKind::Midi)
    };
    std::array<InstrumentPlay, kInstruments> instrumentPlay {};
    // 0.10.0: the MIDI ports a MIDI slot's PORT names — [0] "DIN", [1] "USB" (the port's name, "" = none connected);
    // the transport plays (MEASURE waits for a stop); the input monitor is on while a return is live (heard twice).
    std::array<std::array<char, 32>, 2> midiPortNames {};
    // A7b: the further MIDI output ports attached now (a USB device on the USB-A host port, the desktop's ports), PORT's
    // choices after DIN · USB · BOTH (MidiHost::hostPortNames).
    static constexpr int kHostPorts = 8;
    std::array<std::array<char, 32>, kHostPorts> midiHostPorts {};
    int midiHostCount = 0;
    bool playing = false;
    bool inputMonitored = false;
    // P3 JAM: the instrument each pad plays in KIT (PLAY mode), resolved (the kit's, else slot n).
    std::array<std::int16_t, core::kPads> kit = [] {
        std::array<std::int16_t, core::kPads> k {};
        for (int i = 0; i < core::kPads; ++i)
            k[static_cast<std::size_t>(i)] = static_cast<std::int16_t>(i);
        return k;
    }();
    std::array<TrackerTrackView, core::kTracks> tracks {};
    static constexpr int kMaxRows = 256; // fork, tracker-first: a song pattern's rows (model::trk::kMaxRows)
    std::array<std::array<TrackerCellView, kMaxRows>, core::kTracks> cells {}; // [track][row]
    bool songMode = false; // tracker mode: the cells are the song pattern's (INS / VOL are cell columns)
    // P3c (JAM): the pattern playing as a live loop (−1 = the song), the queued one (−2 = none, −1 = the song), and
    // which of patterns 0–63 hold notes.
    int livePlaying = -1, liveQueued = -2;
    std::uint64_t patternUsed = 0;
    std::array<std::int32_t, 64> patternColour = [] { // patterns 0–63's COLOUR (LIVE's STEP lamps; −1 = none)
        std::array<std::int32_t, 64> c {};
        c.fill(-1);
        return c;
    }();
    int songPattern = 0;   // the song pattern shown
    int lpb = 4;           // the song's lines per beat (TRACKER's PATTERN knob page)
    int songPatternColour = -1;                // its COLOUR (ARRANGER; −1 = none, else 0xRRGGBB)
    std::array<char, 68> songPatternName {};   // its NAME (ARRANGER; empty = none)
};
} // namespace gui::screens
