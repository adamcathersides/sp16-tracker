// Lossless audio → message-thread events (plan §5.1 step 14): recorded steps, erased steps, switch done,
// live-sampling marks, overloads. Trivially copyable; an SPSC queue carries them, drained once per UI frame.
#pragma once

#include <cstdint>
#include <type_traits>

namespace engine
{
struct EngineEvent
{
    enum class Kind : std::uint8_t
    {
        RecordedHit,
        ErasedStep,
        SwitchDone,
        LiveSampleMark,
        Overload
    } kind = Kind::RecordedHit;
    std::uint8_t track = 0, step = 0;
    std::int16_t value = 0;   // velocity, scene × kPatterns + pattern, mark index … per kind
    std::int8_t offset24 = 0; // micro-timing of a recorded hit, −24…+24 = ±1 step (SEQ-005)
    std::uint8_t origin = 0;  // RecordedHit: kOriginLive (a pad / MIDI hit) or kOriginRepeat (touch strip REPEAT)
    static constexpr std::uint8_t kOriginLive = 0, kOriginRepeat = 1;
    // RecordedHit: a pitched hit (a MIDI note, a SCALE pad) and the semitones it played at (NoteEvent::semitones);
    // the recorder stores them as the step's PITCH lock (SEQ-041: the step replays what was heard).
    std::int8_t semitones = 0;
    bool pitched = false;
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
