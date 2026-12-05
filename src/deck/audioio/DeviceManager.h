// The secondary devices' life cycle (plan §8.2, §8.5) — message thread (the devmgr thread or the app's tick). Which
// device channels feed or play which of the client's logical channels is the app's: its patch (setPatch) gives each
// running device its BridgeRoute; repatch() applies a changed patch to the running devices.
//
//   per device   Absent → Present → Opening → Running → Lost → Retiring → (Absent)
//   reconcile    on every hal::AudioSystem change (changeCount) and every 2 s: list() → present / absent
//   open         a wanted, present device: chooseEndpoint (rate first, one rate per attempt; a rate that failed is
//                skipped on the next attempt; at start-up only after it failed twice in a row, a first failure being
//                often the device not ready yet), open, SecondaryBridge (seeded with the device's stored ppm), its route
//                from the patch, start;
//                then the bridge is published to the master's BridgeSet. Never more than one reconfiguration of the
//                same device per 4 s (the AudioFuse needs that between rate changes).
//   start-up     only for the devices wanted by the first setWanted() (the interface chosen when the app starts),
//                opened within 10 s of the start: at boot the app and a bus-powered interface are both still starting,
//                and an interface opened too early can stream without working.
//     settle     they do not open in the manager's first 3 s;
//     watchdog   a running one is closed and opened again (as a manual INTERNAL → interface switch would) when its
//                thread runs no period for 5 s, or before it ever worked: its capture is still digital zero after 8 s
//                (it streams zeros and plays nothing), or its bridge has not started after 15 s. At most twice; once
//                it has worked (or the user chose another interface, or it was unplugged) it is an ordinary device.
//   A device chosen later, or plugged in later, opens at once and is never reopened by the manager (it may take a
//   few seconds to deliver audio; reopening it then only starts it over).
//   lost         the device's lost() (or the bridge's stopped()): the bridge fades its inputs out on its own; the
//                manager takes it out of the BridgeSet, waits two master periods (the master may still be inside it),
//                then closes the PCM and frees the bridge (Retiring). The device's DRIFT is kept as the seed for a
//                re-plug.
//   unwanted     requestStop(): the bridge fades out (Quiet), then the same retirement.
//   events       Connected / Disconnected / Running / OpenFailed for the GUI's popups (nothing switches without a
//                press: the app decides what to want).
//
// The master side is bridge::BridgeSet: a fixed table of bridge pointers the engine's audio thread walks once per period
// (beginPeriod / collectInputs / endPeriod), lock-free; it counts master periods for the retirement grace.
//
// The devices it manages: every listed device of kind Usb or System but the master (MasterInfo::id).
//
// Open: retirement runs on the manager's thread, not a separate nice-10 retire thread (device->stop() of a lost
// device returns at once; a stuck close would hold the manager).
#pragma once

#include "deck/audioio/Endpoint.h"
#include "deck/audioio/bridge/BridgeSet.h"
#include "deck/audioio/bridge/SecondaryBridge.h"
#include "deck/hal/Audio.h"

#include <array>
#include <atomic>
#include <cstdint>
#include <functional>
#include <map>
#include <memory>
#include <string>
#include <vector>

namespace deck::audioio
{
enum class DeviceState : std::uint8_t
{
    Absent,
    Present,  // listed, not (yet) opened
    Opening,  // an attempt is due (hold-off)
    Running,
    Lost,     // gone while running: fading out, waiting for the master to let go
    Retiring, // stop requested (unwanted): fading out
};

struct DeviceEvent
{
    enum class Kind : std::uint8_t
    {
        Connected,
        Disconnected,
        Running,
        OpenFailed,
        Restarting, // the watchdog closes the device to open it again (message: why)
    };
    Kind kind = Kind::Connected;
    std::string device;
    std::string message; // OpenFailed / Restarting: the reason; Running: the format opened
};

struct DeviceStatus
{
    std::string id, name;
    DeviceState state = DeviceState::Absent;
    double rate = 0.0;
    int inputs = 0, outputs = 0;
    bridge::BridgeStats bridge; // LATENCY (out includes the device's queue), DRIFT, DROPS
};

struct MasterInfo
{
    std::string id; // the master device (never managed as a secondary)
    double rate = 44100.0;
    int period = 256;
    AsrcQuality quality = AsrcQuality::Standard;
};

class DeviceManager
{
public:
    using Clock = std::function<std::int64_t()>; // monotonic ns (injected for tests)
    // A device's route: which of its channels feed the client's logical inputs, which logical outputs it plays.
    using PatchFn = std::function<bridge::BridgeRoute(const hal::AudioDeviceInfo&, const hal::AudioFormat&)>;

    DeviceManager(hal::AudioSystem& system, bridge::BridgeSet& master, Clock clock);
    ~DeviceManager();

    void setMaster(const MasterInfo& master) { master_ = master; }
    // The devices to run as secondaries.
    void setWanted(std::vector<std::string> ids);
    // The patch (no patch: nothing routed); repatch() gives every running device its route again (the patch changed).
    void setPatch(PatchFn patch);
    void repatch();
    void setPolicy(const EndpointPolicy& policy) { policy_ = policy; }

    // One step: reconcile, open, retire. Call every ~100 ms and whenever system.changeHandle() is readable.
    void poll();

    std::vector<DeviceEvent> takeEvents();
    std::vector<DeviceStatus> status() const;
    double storedPpm(const std::string& id) const;

    static constexpr std::int64_t kHoldOffNs = 4'000'000'000;
    static constexpr std::int64_t kReconcileNs = 2'000'000'000;
    // Start-up only (see above).
    static constexpr std::int64_t kStartupNs = 3'000'000'000;        // settle: from the manager's start
    static constexpr std::int64_t kStartupWindowNs = 10'000'000'000; // a first open later than this is not start-up
    static constexpr std::int64_t kStallNs = 5'000'000'000;          // watchdog: no device period
    static constexpr std::int64_t kSilentNs = 8'000'000'000;         // watchdog: capture still digital zero
    static constexpr std::int64_t kNoStartNs = 15'000'000'000;       // watchdog: the bridge never started
    static constexpr int kMaxRestarts = 2;

private:
    struct Entry
    {
        hal::AudioDeviceInfo info;
        DeviceState state = DeviceState::Absent;
        bool present = false;
        std::int64_t lastAttemptNs = 0;
        bool attempted = false;
        double failedRate = 0.0;     // skipped on the next attempt (failed twice in a row)
        double lastFailedRate = 0.0; // the rate of the last failed attempt
        // start-up watchdog
        bool startup = false; // armed: opened as the start-up interface and not yet worked
        std::int64_t openedNs = 0, progressNs = 0;
        std::uint64_t periodsSeen = 0;
        bool worked = false; // streamed, with signal on its inputs and its bridge running
        int restarts = 0;
        std::unique_ptr<hal::AudioDevice> device;
        std::unique_ptr<bridge::SecondaryBridge> bridge;
        std::uint64_t detachedAt = 0; // master period when it left the BridgeSet
        bool detached = false;
    };

    void reconcile(std::int64_t now);
    void tryOpen(Entry& e, std::int64_t now);
    void failedAt(Entry& e, double rate);
    void watch(Entry& e, std::int64_t now);
    void beginRetire(Entry& e);
    void finishRetire(Entry& e);
    bool wanted(const std::string& id) const;
    bool startupDevice(const std::string& id) const;
    void leaveStartup(Entry& e, const std::string& id);
    bridge::BridgeRoute routeOf(const Entry& e) const;

    hal::AudioSystem& system_;
    bridge::BridgeSet& master_set_;
    Clock clock_;
    MasterInfo master_ {};
    EndpointPolicy policy_ {};
    PatchFn patch_;
    std::vector<std::string> wanted_;
    std::map<std::string, Entry> devices_;
    std::map<std::string, double> ppm_; // DRIFT of each device as last seen (the seed for a re-plug)
    std::vector<DeviceEvent> events_;
    std::uint64_t lastChange_ = ~std::uint64_t {0};
    std::int64_t lastReconcileNs_ = 0;
    bool reconciled_ = false;
    std::int64_t startNs_ = 0;
    bool wantedSet_ = false;
    std::vector<std::string> startup_; // the devices wanted at start (until they worked, were dropped or unplugged)
};
} // namespace deck::audioio
