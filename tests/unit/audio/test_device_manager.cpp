// audio/DeviceManager with a fake hal::AudioSystem and an injected clock: plug → open at the preferred rate → Running
// in the master's BridgeSet; a failed open retries another rate only after the 4 s hold-off; unplug → Lost → out of
// the BridgeSet → closed after two master periods; re-plug seeded with the stored DRIFT; an unwanted device fades out
// and closes; hot-plug changes reconcile at once, otherwise every 2 s.
#include "audio/DeviceManager.h"

#include <catch_amalgamated.hpp>

#include <deque>

using audio::DeviceEvent;
using audio::DeviceManager;
using audio::DeviceState;

namespace
{
struct FakeSystem;

struct FakeDevice final : hal::AudioDevice
{
    FakeDevice(FakeSystem& sys, const hal::AudioRequest& rq);
    ~FakeDevice() override;
    const hal::AudioDeviceInfo& info() const noexcept override { return info_; }
    const hal::AudioFormat& format() const noexcept override { return format_; }
    std::span<const hal::ChannelInfo> inputs() const noexcept override { return {}; }
    std::span<const hal::ChannelInfo> outputs() const noexcept override { return {}; }
    base::Result<void> start(hal::AudioCallback& cb) override
    {
        callback = &cb;
        cb.prepare(format_);
        return {};
    }
    void stop() override;
    hal::AudioStats stats() const noexcept override { return {}; }
    bool lost() const noexcept override;

    FakeSystem& sys_;
    hal::AudioDeviceInfo info_;
    hal::AudioFormat format_;
    hal::AudioCallback* callback = nullptr;
};

struct FakeSystem final : hal::AudioSystem
{
    std::vector<hal::AudioDeviceInfo> devices;
    std::uint64_t changes = 0;
    int lists = 0, opens = 0, stops = 0, alive = 0;
    std::vector<double> openedRates;
    std::deque<bool> failNext; // per open: true = refuse
    bool unplugged = false;

    std::vector<hal::AudioDeviceInfo> list() override
    {
        ++lists;
        return devices;
    }
    base::Result<std::unique_ptr<hal::AudioDevice>> open(const hal::AudioRequest& rq) override
    {
        ++opens;
        openedRates.push_back(rq.rate);
        if (! failNext.empty() && failNext.front())
        {
            failNext.pop_front();
            return base::Result<std::unique_ptr<hal::AudioDevice>>::failure("busy");
        }
        if (! failNext.empty())
            failNext.pop_front();
        return std::unique_ptr<hal::AudioDevice>(std::make_unique<FakeDevice>(*this, rq));
    }
    std::uint64_t changeCount() noexcept override { return changes; }

    void plug()
    {
        hal::AudioDeviceInfo d;
        d.id = "usb:AudioFuse|1c75:af02";
        d.name = "AudioFuse";
        d.kind = hal::AudioDeviceKind::Usb;
        for (const double r : {44100.0, 48000.0, 88200.0, 96000.0})
            d.layouts.push_back({r, 18, 18, {hal::SampleFormat::S24_3LE}});
        for (const double r : {176400.0, 192000.0})
            d.layouts.push_back({r, 10, 10, {hal::SampleFormat::S24_3LE}});
        devices = {d};
        unplugged = false;
        ++changes;
    }
    void unplug()
    {
        devices.clear();
        unplugged = true;
        ++changes;
    }
};

FakeDevice::FakeDevice(FakeSystem& sys, const hal::AudioRequest& rq) : sys_(sys)
{
    info_.id = rq.id;
    format_.rate = rq.rate;
    format_.periodFrames = rq.periodFrames;
    format_.periods = rq.periods;
    format_.inputChannels = rq.inputChannels;
    format_.outputChannels = rq.outputChannels;
    ++sys_.alive;
}
FakeDevice::~FakeDevice() { --sys_.alive; }
void FakeDevice::stop() { ++sys_.stops; }
bool FakeDevice::lost() const noexcept { return sys_.unplugged; }

struct Rig
{
    FakeSystem sys;
    audio::bridge::BridgeSet master;
    std::int64_t now = 1'000'000'000;
    DeviceManager mgr {sys, master, [this] { return now; }};
    std::uint64_t period = 0;

    void masterPeriods(int n)
    {
        for (int i = 0; i < n; ++i, ++period)
        {
            master.beginPeriod(256, period, now);
            const float* in[36] = {};
            master.collectInputs(in, 36);
            const float* out[12] = {};
            master.endPeriod(out, 12, 256);
        }
    }
    DeviceState state()
    {
        const auto s = mgr.status();
        return s.empty() ? DeviceState::Absent : s.front().state;
    }
    bool has(DeviceEvent::Kind k)
    {
        for (const auto& e : mgr.takeEvents())
            if (e.kind == k)
                return true;
        return false;
    }
};
const std::string kFuse = "usb:AudioFuse|1c75:af02";
} // namespace

TEST_CASE("devices: a wanted interface opens rate first and joins the master", "[audio][devices]")
{
    Rig r;
    r.mgr.setWanted({kFuse}, kFuse);
    r.mgr.setUsbInputMask(0b11);
    r.sys.plug();
    r.mgr.poll();
    REQUIRE(r.sys.opens == 1);
    CHECK(r.sys.openedRates.front() == 44100.0);
    CHECK(r.state() == DeviceState::Running);
    const auto st = r.mgr.status().front();
    CHECK(st.inputs == 18);
    CHECK(st.rate == 44100.0);
    CHECK(st.bridge.outputLatencyMs > 128.0 * 4 / 44100.0 * 1000.0); // ring + converter + the device's queue
    const auto ev = r.mgr.takeEvents();
    REQUIRE(ev.size() == 2);
    CHECK(ev[0].kind == DeviceEvent::Kind::Connected);
    CHECK(ev[1].kind == DeviceEvent::Kind::Running);
    r.masterPeriods(4);
    CHECK(r.mgr.status().front().bridge.masterPeriods == 4); // the master runs it
}

TEST_CASE("devices: a failed open retries another rate after the 4 s hold-off", "[audio][devices]")
{
    Rig r;
    r.mgr.setWanted({kFuse}, kFuse);
    r.sys.failNext = {true};
    r.sys.plug();
    r.mgr.poll();
    CHECK(r.sys.opens == 1);
    CHECK(r.has(DeviceEvent::Kind::OpenFailed));
    r.now += 3'000'000'000;
    r.mgr.poll();
    CHECK(r.sys.opens == 1); // hold-off
    r.now += 1'000'000'000;
    r.mgr.poll();
    REQUIRE(r.sys.opens == 2);
    CHECK(r.sys.openedRates[1] == 88200.0); // one rate per attempt; the failed one is skipped once
    CHECK(r.state() == DeviceState::Running);
}

TEST_CASE("devices: unplug retires the device after the master let go; re-plug is seeded", "[audio][devices]")
{
    Rig r;
    r.mgr.setWanted({kFuse}, kFuse);
    r.sys.plug();
    r.mgr.poll();
    r.masterPeriods(10);
    r.mgr.takeEvents();
    r.sys.unplug();
    r.mgr.poll();
    CHECK(r.state() == DeviceState::Lost);
    CHECK(r.has(DeviceEvent::Kind::Disconnected));
    CHECK(r.sys.alive == 1); // not closed while the master may still be inside it
    r.masterPeriods(1);      // the bridge sees the loss and is silent
    r.mgr.poll();            // out of the master's set
    CHECK(r.sys.alive == 1);
    r.masterPeriods(2);
    r.mgr.poll();
    CHECK(r.sys.alive == 0);
    CHECK(r.sys.stops == 1);
    CHECK(r.state() == DeviceState::Absent);
    // Re-plug at once: the hold-off counts from the loss.
    r.sys.plug();
    r.mgr.poll();
    CHECK(r.has(DeviceEvent::Kind::Connected));
    CHECK(r.sys.opens == 1);
    r.now += DeviceManager::kHoldOffNs;
    r.mgr.poll();
    CHECK(r.sys.opens == 2);
    CHECK(r.state() == DeviceState::Running);
}

TEST_CASE("devices: an unwanted device fades out and closes; reconcile timing", "[audio][devices]")
{
    Rig r;
    r.mgr.setWanted({kFuse}, kFuse);
    r.sys.plug();
    r.mgr.poll();
    const int lists = r.sys.lists;
    r.mgr.poll();
    CHECK(r.sys.lists == lists); // no change, < 2 s: no list()
    r.now += DeviceManager::kReconcileNs;
    r.mgr.poll();
    CHECK(r.sys.lists == lists + 1);
    r.mgr.setWanted({}, "");
    r.mgr.poll();
    CHECK(r.state() == DeviceState::Retiring);
    r.masterPeriods(2); // the 256-sample stop fade
    r.mgr.poll();
    r.masterPeriods(2);
    r.mgr.poll();
    CHECK(r.sys.alive == 0);
    CHECK(r.state() == DeviceState::Present); // still plugged, just not used
}
