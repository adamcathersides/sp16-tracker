// The running audio device and the USB audio interfaces around it (external USB audio interface plan §3.4, §5):
// UTILITY › AUDIO DEVICE › AUDIO INTERFACE picks INTERNAL (the machine's own audio, the default) or a connected USB
// interface by name; the session starts it, switches live, watches the interfaces come and go (once a second, cheap
// /proc reads, no device opened) and falls back to INTERNAL by itself when the interface in use disappears.
//
//   select(key)   "" = INTERNAL, else an interface's key (name|usbid). Not connected, or no 44.1 kHz (plan D1) =
//                 INTERNAL. A device that fails to start falls through the platform's list (USB → codec → …).
//                 hybrid = HYBRID: the machine's own audio stays the clock and keeps every port, the interface runs
//                 beside it, bridged (any rate: the bridge converts); losing it leaves the internal audio playing.
//   poll(now)     each frame: a running device that reports lost() is stopped and INTERNAL started at once (the
//                 popup comes after, from the events); every second the interface list is compared with the last one.
//
// A switch keeps the engine as it is when the sample rate does not change (the engine runs fixed blocks behind any
// period, Engine::prepare would stop the transport): only the device changes, the pattern keeps playing after a gap of
// the switch's length. The old device's thread is stopped first (joined) so two threads never run the engine; a lost
// USB device's thread has already left run() (AlsaOutput: it returns right after flagging lost(), before touching the
// engine), and its PCMs are closed on a retire thread with the object alive until then, so a close that hangs in the
// kernel never blocks the UI nor runs into freed memory (technical review §4).
//
// Message thread only.
#pragma once

#include "engine/EngineApi.h"
#include "platform/Platform.h"

#include <cstdint>
#include <functional>
#include <memory>
#include <string>
#include <string_view>
#include <vector>

namespace app
{
struct AudioEvent
{
    enum class Kind : std::uint8_t
    {
        Connected,    // a USB interface appeared
        Disconnected, // one disappeared (not the running device, or after Lost)
        Lost,         // the running USB interface went away: INTERNAL runs now
        StartFailed,  // select() could not start the interface: INTERNAL (or the next device) runs
    } kind;
    platform::AudioInterface interface {};
    std::string detail {};
};

class AudioSession
{
public:
    using Log = std::function<void(const std::string&)>;
    AudioSession(platform::Platform& machine, engine::AudioProcessor& processor, Log log = {});
    ~AudioSession();
    AudioSession(const AudioSession&) = delete;
    AudioSession& operator= (const AudioSession&) = delete;

    void setConfig(const platform::AudioConfig& config) { config_ = config; }
    void setPollInterval(double ms) noexcept { pollMs_ = ms; }

    // Starts `key` ("" = INTERNAL); false when no device started at all. Lines for the DIAG block in diag().
    bool start(std::string_view key, std::string_view path = {}, bool hybrid = false);
    // Switches to `key` now (no-op when it already runs). Returns false when it could not be started (an event says
    // why); the session then runs whatever started instead.
    bool select(std::string_view key, std::string_view path = {}, bool hybrid = false);
    void stop();

    std::vector<AudioEvent> poll(double nowMs);

    platform::AudioDevice* device() const noexcept { return device_.get(); }
    bool usb() const noexcept { return ! current_.id.empty(); }
    bool hybrid() const noexcept { return usb() && hybrid_; } // the interface runs beside the internal audio
    const platform::AudioInterface& current() const noexcept { return current_; } // the running interface (usb())
    const std::vector<platform::AudioInterface>& interfaces() const noexcept { return interfaces_; }
    // Index in interfaces() of `key` (name|usbid; `path` breaks a tie between two identical ones); −1 = absent.
    int find(std::string_view key, std::string_view path = {}) const noexcept;
    std::uint64_t inputMask() const noexcept { return device_ ? device_->inputMask() : 0; }
    std::string describe() const;            // AUDIO DEVICE › DEVICE
    const std::string& lastInfo() const noexcept { return info_; } // the started device's start() info
    const std::vector<std::string>& diag() const noexcept { return diag_; }
    std::uint64_t switches() const noexcept { return switches_; }

private:
    class Processor;
    bool startRequest(const platform::AudioRequest& request, const platform::AudioInterface& iface, std::string* why);
    void forget(const platform::AudioInterface& gone, double nowMs); // after a loss: hold it out of the listing
    void retire(std::unique_ptr<platform::AudioDevice> device);
    void log(const std::string& line) const;

    platform::Platform& machine_;
    std::unique_ptr<Processor> processor_;
    Log log_;
    platform::AudioConfig config_ {};
    std::unique_ptr<platform::AudioDevice> device_;
    platform::AudioInterface current_ {};
    std::vector<platform::AudioInterface> interfaces_;
    std::vector<std::string> diag_;
    std::string info_;
    double pollMs_ = 1000.0, nextPoll_ = 0.0;
    // The interface just lost: the kernel lists its card until the last handle is closed, so it is held out of the
    // listing (no "connected" popup right after the "disconnected" one) until a listing without it, or 5 s (a stalled
    // interface that is still plugged in is offered again).
    platform::AudioInterface gone_ {};
    double goneUntil_ = 0.0;
    std::uint64_t switches_ = 0;
    bool hybrid_ = false;
};
} // namespace app
