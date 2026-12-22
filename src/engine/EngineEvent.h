// Lossless audio → message-thread events (plan §5.1 step 14): switch done, live-sampling marks, overloads, MIDI,
// the mute latch. Trivially copyable; an SPSC queue carries them, drained once per UI frame.
#pragma once

#include <cstdint>
#include <type_traits>

namespace engine
{
struct EngineEvent
{
    enum class Kind : std::uint8_t
    {
        SwitchDone,
        LiveSampleMark,
        Overload,
        // The MIDI stage (engine/midi_rt, plan §9.4): what MIDI IN changed, for the model and the display.
        MidiParam,  // a received CC set a parameter: value = params::ParamId, step = scene, track; amount = the value
                    // in parameter units (already applied in the engine: the domain updates the model, no repost)
        SyncTempo,  // the followed tempo (MIDI clock / PRO DJ LINK) for BPM/QUANTIZE: amount = BPM (0 = none/lost)
        MidiActivity, // input on port `track` (at most every 50 ms per port): the MIDI indicator
        // Mute latch (engine/seq/ScenePatternSwitcher.h): origin kLatchLanded = the armed mutes landed in
        // (scene, pattern) at frame `step` of the block, value = the muted track bits (as std::uint16_t), unmuted =
        // the unmuted ones (already applied in the engine: the domain writes them into the model, one undo step).
        // kLatchCanceled: the transport stopped with tracks armed, nothing changed.
        MuteLatch
    } kind = Kind::SwitchDone;
    std::uint8_t track = 0, step = 0;
    std::int16_t value = 0;   // scene × kPatterns + pattern, mark index … per kind
    std::uint8_t origin = 0;  // MuteLatch: kLatchLanded / kLatchCanceled
    static constexpr std::uint8_t kLatchLanded = 0, kLatchCanceled = 1;
    std::int8_t scene = -1, pattern = -1; // MuteLatch: where the mutes landed
    float amount = 0.0f; // MidiParam / SyncTempo
    std::uint16_t unmuted = 0; // MuteLatch: the tracks the latch unmuted
};
static_assert(std::is_trivially_copyable_v<EngineEvent>);

// Where the engine's stages push events (the bridge's queue; tests use a vector). False = the queue is full (the
// event is dropped and counted by the queue).
class EventSink
{
public:
    virtual bool pushEvent(const EngineEvent&) noexcept = 0;

protected:
    ~EventSink() = default;
};
} // namespace engine
