// JACK MIDI (plan §13.2): the ports midi_in / midi_out of the JACK backend's client, served inside its process
// callback, offered to midi/ as one byte-stream hal::MidiPort "jack:midi".
//
//   input   every event of the period → a byte queue (whole events only; a full queue drops the event and counts it)
//           → the port's read(); an Event handle wakes the reader thread
//   output  write() → a byte queue → the process callback assembles complete messages (running status expanded,
//           SysEx up to 4 KB, realtime bytes on their own even inside SysEx) and writes them at frame 0 of the period
//           (midi/'s deadline writer does the timing, as on the other ports)
//
// The ports object is shared by the device and the hal::MidiPort; when the device goes, the port reports lost().
#pragma once

#include "base/os/Event.h"
#include "base/rt/SpscQueue.h"
#include "hal/Midi.h"
#include "platform/linux/audio/JackApi.h"

#include <array>
#include <atomic>
#include <cstdint>
#include <memory>

namespace platform::linux_desktop
{
inline constexpr const char* kJackMidiId = "jack:midi";

// Assembles MIDI messages from a byte stream (pure; tested). feed() returns the length of a completed message in
// message() (0 = none yet).
class MidiAssembler
{
public:
    static constexpr int kMaxSysex = 4096;
    int feed(std::uint8_t byte) noexcept;
    const std::uint8_t* message() const noexcept { return realtime_ ? &rt_ : buffer_.data(); }

private:
    std::array<std::uint8_t, kMaxSysex> buffer_ {};
    int length_ = 0, need_ = 0;
    std::uint8_t running_ = 0, rt_ = 0;
    bool sysex_ = false, realtime_ = false;
};

class JackMidiPorts
{
public:
    static constexpr std::size_t kQueueBytes = 1 << 14;

    JackMidiPorts(const jack::JackApi& api, jack::port_t* in, jack::port_t* out) noexcept
        : api_(api), in_(in), out_(out)
    {
    }

    // [rt] the JACK process callback, once per period.
    void process(jack::nframes_t frames) noexcept;
    // [message] the device starts again (a new process thread may take over the queues) / goes.
    void restart() noexcept;
    void markGone() noexcept { gone_.store(true, std::memory_order_relaxed); }

    static hal::MidiPortInfo portInfo();
    static std::unique_ptr<hal::MidiPort> openPort(std::shared_ptr<JackMidiPorts> ports);

    // The hal::MidiPort's side.
    int inputHandle() const noexcept { return wake_.nativeHandle(); }
    int read(std::span<std::uint8_t> buffer, std::int64_t& timeNs) noexcept;
    int write(std::span<const std::uint8_t> bytes) noexcept;
    bool gone() const noexcept { return gone_.load(std::memory_order_relaxed); }
    std::uint64_t droppedEvents() const noexcept { return dropped_.load(std::memory_order_relaxed); }

private:
    const jack::JackApi& api_;
    jack::port_t* in_;
    jack::port_t* out_;
    base::rt::SpscQueue<std::uint8_t, kQueueBytes> fromJack_, toJack_;
    base::os::Event wake_;
    MidiAssembler assembler_; // process thread only
    bool pendingWrite_ = false; // a message assembled but not yet written (the out buffer was full)
    int pendingLength_ = 0;
    std::atomic<bool> gone_ {false};
    std::atomic<std::uint64_t> dropped_ {0};
};
} // namespace platform::linux_desktop
