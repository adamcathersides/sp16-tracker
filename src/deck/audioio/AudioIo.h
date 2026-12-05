// An app's audio devices as one set of logical channels. The app declares how many logical inputs and outputs it has
// (what they mean is the app's); each device carries a patch (bridge::BridgeRoute, the same shape for every device):
// which device inputs feed which logical inputs, which logical output (× gain) each device output plays.
//
//   master       the device that paces the app (openMaster): its period thread runs the client. A master off the
//                client's rate gets the fixed-ratio converter in front (MasterRateConverter), so the client always
//                runs at its own rate. setMasterPatch() may change its patch at any time (taken at a period start).
//   secondaries  other devices (USB interfaces, other cards), joined through bridges: devices() is their manager
//                (which to run, their patch, hot-plug, events, status).
//   the client   once per period, Block: every logical input and output channel, or null when no running device is
//                patched to it — the client treats a null channel as absent. A logical output the master plays
//                once at unity is the device's own buffer (no copy); one played by a secondary only gets a buffer of
//                ours. Master device channels no logical output plays are silent.
//
// Threads: open, start, stop, setMasterPatch and devices() on the message thread; the client's process() on the
// master's period thread (real-time).
#pragma once

#include "deck/audioio/DeviceManager.h"
#include "deck/audioio/MasterRateConverter.h"
#include "deck/audioio/bridge/BridgeSet.h"
#include "deck/base/Result.h"
#include "deck/base/rt/SeqLock.h"
#include "deck/hal/Audio.h"

#include <array>
#include <cstdint>
#include <memory>
#include <vector>

namespace deck::audioio
{
inline constexpr int kMaxLogical = 64; // logical inputs, logical outputs (channel masks are 64-bit)

using Patch = bridge::BridgeRoute;

// One period of the client's logical channels.
struct Block
{
    const float* const* in = nullptr; // numIn logical inputs, null = absent
    int numIn = 0;
    float* const* out = nullptr; // numOut logical outputs, null = absent; the client writes every frame of the others
    int numOut = 0;
    int frames = 0;
    std::uint64_t periodIndex = 0;
    std::int64_t wakeNs = 0; // monotonic time the master's period thread woke
};

class Client
{
public:
    virtual ~Client() = default;
    // Before start: the client's rate and the longest period it will be called with.
    virtual void prepare(double rate, int maxFrames) { (void) rate, (void) maxFrames; }
    virtual void process(const Block& block) noexcept = 0; // [rt]
    virtual void stopped() noexcept {}                     // [rt] the master device stopped on its own
};

class AudioIo
{
public:
    struct Options
    {
        double clientRate = 44100.0;
        int inputs = 0, outputs = 0;  // the client's logical channels (≤ kMaxLogical each)
        DeviceManager::Clock clock;   // monotonic ns (tests inject one); default the OS clock
        EndpointPolicy policy {};     // how secondaries are opened
    };

    AudioIo(hal::AudioSystem& system, Options options);
    ~AudioIo(); // stops the master; the secondaries close with their manager
    AudioIo(const AudioIo&) = delete;
    AudioIo& operator= (const AudioIo&) = delete;

    // ---- the master ----
    base::Result<void> openMaster(const hal::AudioRequest& request);
    hal::AudioDevice* master() noexcept { return master_.get(); }
    const hal::AudioDevice* master() const noexcept { return master_.get(); }
    bool converting() const noexcept { return converter_ != nullptr; } // a rate converter runs in front of the client
    // The client's period, in its frames (the device period scaled by the converter's ratio).
    int clientPeriod() const noexcept { return clientPeriod_; }
    void setMasterPatch(const Patch& patch) noexcept { masterPatch_.store(patch); }
    Patch masterPatch() const noexcept { return masterPatch_.load(); }
    base::Result<void> start(Client& client);
    void stop();

    // ---- the secondaries ----
    DeviceManager& devices() noexcept { return *devices_; }
    const DeviceManager& devices() const noexcept { return *devices_; }

    const Options& options() const noexcept { return options_; }

private:
    class Port; // the master's callback: patches, bridges, the client

    hal::AudioSystem& system_;
    Options options_;
    bridge::BridgeSet bridges_;
    std::unique_ptr<DeviceManager> devices_;
    base::rt::SeqLock<Patch> masterPatch_;
    std::unique_ptr<Port> port_;
    std::unique_ptr<hal::AudioDevice> master_;
    std::unique_ptr<MasterRateConverter> converter_;
    int clientPeriod_ = 0;
};
} // namespace deck::audioio
