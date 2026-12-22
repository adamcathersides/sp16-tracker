// Fork (0.10.0, design §6.4): MEASURE — the round trip of a MIDI pool slot's external synth. Audio thread only, no
// allocation; owned by the MIDI stage, run in step 8 just before the pool sender.
//
//   request     MidiMeasure (value = slot) while the transport is stopped (or paused). Refused (hits
//               kLatencyRefused) while playing / pre-counting, on a slot that is not MIDI, with AUDIO IN OFF or with no
//               port. The slot's held notes on its ports / channel end first (a pad held while stopped) and its
//               PROGRAM goes out when the last one sent differs, so the patch measured is the patch the song plays.
//   floor       100 ms of the return input: the peak of its quietest 10 ms (a passing sound does not count).
//               Threshold = max(that + 20 dB, −50 dBFS).
//   pings       5 × Note On (C-4 + TRANSPOSE, velocity 127) on the slot's ports / channel at a block start F, its Off at
//               F + 100 ms. The first sample of the return input (STEREO: either side, LEFT / RIGHT: that side; read
//               raw, before the return's FX) above the threshold at engine frame G ≥ F + the output lead + 1 block
//               (sooner is physically impossible: a transient, not the reply) is a hit: G − F. None within
//               1 s = a miss. The next ping waits ≥ 400 ms after the Off (≥ 500 ms after the On) and until the input
//               has been under the threshold for 20 ms (a ringing tail is not heard as the next reply); still loud
//               500 ms later = that ping is a miss, not sent. Nothing connected: done ≈ 5.1 s after the request.
//   result      EngineEvent::MidiLatency: hits and the median of the hits in 0.1 ms (fewer than 3: the app keeps SEND
//               EARLY). Its notes go straight to the scheduler (never the pool sender's held table, the song, the
//               mixer's record paths).
//   cancel      PLAY / STOP, MidiMeasure −1 or another slot, the slot's MIDI settings changed (or no longer MIDI), a
//               project load (requestPoolAllOff), one of its ports reconnected, a live note on the slot or on another
//               MIDI slot sharing its port + channel or listening on one of its LINE IN sides: the ping's
//               Off goes out at once (the old address), then hits = kLatencyCancelled.
//
// Timeline: F is the engine frame the Note On is scheduled at; the port writer puts it on the wire when frame F is
// heard (TimeAnchor: frame time + the output lead). G is the engine frame the return input carries the reply on —
// the same frames the return lane mixes into the OUTPUT TRACK. So G − F = wire → synth → LINE IN → engine, in the
// engine frames the song player schedules in: a song note sent G − F early comes back on its own row's frame.
#pragma once

#include "engine/midi_rt/OutScheduler.h"
#include "engine/midi_rt/PoolMidiOut.h"
#include "engine/notes/NoteEvent.h"
#include "engine/voice/PoolSettings.h"

#include <array>
#include <cstdint>
#include <span>

namespace engine::midi_rt
{
class LatencyProbe
{
public:
    static constexpr int kPings = 5;
    static constexpr int kMinHits = 3; // fewer: the app keeps SEND EARLY
    static constexpr double kFloorS = 0.1, kNoteS = 0.1, kTimeoutS = 1.0, kGapS = 0.4;
    static constexpr double kQuietS = 0.02, kQuietWaitS = 0.5;
    static constexpr double kFloorWindowS = 0.01; // the floor = the quietest window's peak
    static constexpr float kMarginDb = 20.0f, kMinDbfs = -50.0f;
    static constexpr int kVelocity = 127;
    static constexpr int kRefused = -1, kCancelled = -2; // = EngineEvent::kLatencyRefused / kLatencyCancelled

    struct Result
    {
        int instrument = -1, hits = 0, tenthsMs = 0;
    };

    // What the stage hands in per block.
    struct Block
    {
        std::int64_t start = 0;
        const PoolMidiLookup* lookup = nullptr;
        std::span<const notes::NoteEvent> events {}; // the router's block events (a live note on the slot cancels)
        const float* const* inputs = nullptr;        // the engine's inputs (LINE IN L / R = 0 / 1), null = silence
        int numInputs = 0;
        bool busy = false;   // playing / pre-count (refuses; cancels)
        bool abort = false;  // a stop edge, a project load, one of its ports reconnected (cancels)
        // The soonest a reply can come back: the output lead (the port writer sends frame F's message when F is
        // heard) + 1 block (the engine's inputs are one block late). Earlier = not the synth.
        std::int64_t minReplyFrames = 0;
        const PoolMidiOut* pool = nullptr; // for portsOf (the DIN / USB mapping)
        std::uint32_t portsOf(const voice::PoolMidi& m) const noexcept { return pool != nullptr ? pool->ports(m) : 0u; }
    };

    void prepare(double sampleRate) noexcept;
    // value = slot; < 0 = cancel. Takes effect in the next process().
    void request(int instrument) noexcept
    {
        request_ = instrument < 0 ? kCancelRequest : instrument;
    }
    bool active() const noexcept { return state_ != State::Idle; }
    int instrument() const noexcept { return active() ? instrument_ : -1; }
    std::uint32_t ports() const noexcept { return active() ? ports_ : 0u; }
    bool sounding() const noexcept { return onPorts_ != 0; } // a ping's Note On is on the wire without its Off

    // One block (before the pool sender). True = `out` holds a result to report.
    bool process(const Block& b, PoolMidiOut& pool, OutScheduler& sched, Result& out) noexcept;
    // App quit (the audio thread stopped): the ping's Off now, no result. Refused (the block is full): it stays owed
    // (sounding()) and goes out at the next end() or block.
    void end(std::int64_t at, OutScheduler& sched) noexcept;

private:
    enum class State : std::uint8_t { Idle, Floor, Pinging, Ending };
    static constexpr int kNoRequest = -1000, kCancelRequest = -1;

    bool start(const Block& b, int instrument, PoolMidiOut& pool, OutScheduler& sched, Result& out) noexcept;
    bool cancelWanted(const Block& b) const noexcept;
    bool sendOff(std::int64_t at, OutScheduler& sched) noexcept; // true = every port took it
    void sendOn(std::int64_t at, OutScheduler& sched) noexcept;
    float level(const Block& b, int i) const noexcept;
    void finish(Result& out) noexcept;

    double rate_ = 44100.0;
    std::int64_t floorFrames_ = 0, noteFrames_ = 0, timeoutFrames_ = 0, spacingFrames_ = 0, quietFrames_ = 0,
                 quietWaitFrames_ = 0;
    int request_ = kNoRequest;
    State state_ = State::Idle;
    int instrument_ = -1;
    voice::PoolMidi midi_ {}; // the slot's settings when it started (a change cancels)
    std::uint32_t ports_ = 0;
    std::uint8_t key_ = 60;
    bool programDone_ = false;
    // Floor / threshold.
    std::int64_t floorLeft_ = 0, windowFrames_ = 0, windowLeft_ = 0;
    float floorPeak_ = 0.0f, windowPeak_ = 0.0f, threshold_ = 1.0f;
    std::int64_t quiet_ = 0; // consecutive input frames under the threshold
    // Pings.
    int pings_ = 0, hits_ = 0;
    std::array<std::int64_t, kPings> hitFrames_ {};
    std::int64_t nextPing_ = 0, onAt_ = 0, offAt_ = 0;
    bool listening_ = false;
    std::uint32_t onPorts_ = 0;    // ports whose Note On went out and whose Off did not yet
    std::uint8_t onChannel_ = 0, onKey_ = 0;
    Result pending_ {};            // Ending: reported once the Off is out
    int queued_ = kNoRequest;      // a request for another slot while one ran: started after its cancel
};
} // namespace engine::midi_rt
