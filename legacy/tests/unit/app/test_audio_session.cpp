// app/AudioSession: INTERNAL by default, a USB interface by name, the live switch, the fall-back to INTERNAL when the
// interface in use goes away, and the hot-plug events the popups come from (external USB audio interface plan §3.4,
// §5). Fake platform and devices: no ALSA, no thread.
#include "app/AudioSession.cpp"

#include <catch2/catch_test_macros.hpp>

#include <atomic>
#include <memory>
#include <string>
#include <vector>

namespace
{
struct Counters
{
    int prepares = 0, processes = 0;
};

class Engine final : public engine::AudioProcessor
{
public:
    explicit Engine(Counters& c) : c_(c) {}
    void prepare(double, int) override { ++c_.prepares; }
    void process(const engine::AudioIO&) noexcept override { ++c_.processes; }

private:
    Counters& c_;
};

struct DeviceLog
{
    std::vector<std::string> started, stopped;
};

class FakeDevice final : public platform::AudioDevice
{
public:
    FakeDevice(std::string name, bool works, std::uint64_t mask, DeviceLog& log, std::atomic<bool>* lostFlag = nullptr,
               std::atomic<bool>* bridgeLostFlag = nullptr)
        : name_(std::move(name)), works_(works), mask_(mask), log_(log), lost_(lostFlag), bridgeLost_(bridgeLostFlag)
    {
    }
    ~FakeDevice() override { stop(); }
    std::string_view id() const noexcept override { return name_; }
    std::span<const platform::PortInfo> ports() const noexcept override { return {}; }
    bool start(const platform::AudioConfig& c, engine::AudioProcessor& p, std::string& info) override
    {
        if (! works_)
        {
            info = name_ + ": no";
            return false;
        }
        p.prepare(c.sampleRate, static_cast<int>(c.periodFrames));
        processor_ = &p;
        running_ = true;
        log_.started.push_back(name_);
        info = name_;
        return true;
    }
    void stop() override
    {
        if (running_)
            log_.stopped.push_back(name_);
        running_ = false;
    }
    platform::AudioStats stats() const noexcept override { return {0, 0, 44100, 256, false}; }
    bool lost() const noexcept override { return lost_ != nullptr && lost_->load(); }
    bool bridgeLost() const noexcept override { return bridgeLost_ != nullptr && bridgeLost_->load(); }
    std::uint64_t inputMask() const noexcept override { return mask_; }
    void tick() { processor_->process({nullptr, 0, nullptr, 0, 0, 0}); }

private:
    std::string name_;
    bool works_;
    std::uint64_t mask_;
    DeviceLog& log_;
    std::atomic<bool>* lost_;
    std::atomic<bool>* bridgeLost_;
    engine::AudioProcessor* processor_ = nullptr;
    bool running_ = false;
};

class FakePlatform final : public platform::Platform
{
public:
    std::vector<platform::AudioInterface> connected;
    bool usbWorks = true;
    std::atomic<bool> usbLost {false}, bridgeLost {false};
    bool bridgeWorks = true;
    DeviceLog log;
    std::vector<std::string> requests;

    std::string_view id() const noexcept override { return "fake"; }
    std::string describe() const override { return "fake"; }
    bool detect() const override { return true; }
    platform::Paths paths() const override { return {}; }
    std::vector<std::unique_ptr<platform::AudioDevice>> audioDevices() override { return audioDevicesFor({}); }
    std::vector<std::unique_ptr<platform::AudioDevice>> audioDevicesFor(const platform::AudioRequest& r) override
    {
        requests.push_back(r.usbPcm);
        std::vector<std::unique_ptr<platform::AudioDevice>> out;
        if (r.usb() && ! r.hybrid)
        {
            usbLost = false;
            out.push_back(std::make_unique<FakeDevice>("usb " + r.usbPcm, usbWorks, 0x3FFull << 4, log, &usbLost));
        }
        if (r.usb() && r.hybrid) // the codec with the interface bridged beside it
        {
            bridgeLost = ! bridgeWorks;
            out.push_back(std::make_unique<FakeDevice>("codec+" + r.usbPcm, true, 0x3 | (0x3FFull << 4), log, nullptr,
                                                       &bridgeLost));
        }
        out.push_back(std::make_unique<FakeDevice>("codec", true, 0x3, log));
        return out;
    }
    std::vector<platform::AudioInterface> audioInterfaces() override { return connected; }
    std::vector<std::unique_ptr<io::ControlSource>> controlSources(const platform::ControlEnv&) override { return {}; }
    std::unique_ptr<io::LampSink> lamps() override { return nullptr; }
    std::unique_ptr<platform::DisplayDevice> display(std::string&) override { return nullptr; }
};

platform::AudioInterface scarlett()
{
    platform::AudioInterface i;
    i.card = 2;
    i.id = "USB";
    i.name = "Scarlett 8i6 USB";
    i.usbid = "1235:8213";
    i.path = "usb-fsl-ehci.0-1.1";
    i.inputs = 10;
    i.outputs = 6;
    i.rate44k = true;
    return i;
}

int count(const std::vector<app::AudioEvent>& events, app::AudioEvent::Kind k)
{
    int n = 0;
    for (const auto& e : events)
        n += e.kind == k ? 1 : 0;
    return n;
}
} // namespace

TEST_CASE("audio.session: INTERNAL by default; a connected interface by name; the engine prepared once",
          "[app][audio-session]")
{
    Counters c;
    Engine engine(c);
    FakePlatform machine;
    machine.connected = {scarlett()};
    app::AudioSession session(machine, engine);
    REQUIRE(session.start(""));
    CHECK_FALSE(session.usb());
    CHECK(session.device()->id() == "codec");
    CHECK(session.inputMask() == 0x3); // LINE IN
    CHECK(session.describe().rfind("INTERNAL", 0) == 0);
    CHECK(c.prepares == 1);

    REQUIRE(session.select(scarlett().key()));
    CHECK(session.usb());
    CHECK(session.current().name == "Scarlett 8i6 USB");
    CHECK(session.device()->id() == "usb hw:USB,0");
    CHECK(session.inputMask() == (0x3FFull << 4));
    CHECK(machine.log.stopped == std::vector<std::string> {"codec"}); // the old device stopped before
    CHECK(c.prepares == 1); // same rate: the engine (and its transport) is left alone
    CHECK(session.describe() == "Scarlett 8i6 USB \xC2\xB7 10 IN / 6 OUT");

    CHECK(session.select(scarlett().key())); // already running: nothing restarts
    CHECK(machine.log.started.size() == 2);
    REQUIRE(session.select(""));
    CHECK(session.device()->id() == "codec");
}

TEST_CASE("audio.session: an absent interface, one without 44.1 kHz, or one that fails to open runs INTERNAL",
          "[app][audio-session]")
{
    Counters c;
    Engine engine(c);
    FakePlatform machine;
    app::AudioSession session(machine, engine);
    REQUIRE(session.start(scarlett().key())); // saved, but not plugged in
    CHECK_FALSE(session.usb());
    CHECK(session.device()->id() == "codec");

    auto slow = scarlett();
    slow.name = "48k Only";
    slow.rate44k = false;
    machine.connected = {slow};
    session.poll(0);
    CHECK_FALSE(session.select(slow.key()));
    CHECK(session.device()->id() == "codec");

    machine.connected = {scarlett()};
    machine.usbWorks = false;
    session.poll(5000);
    CHECK_FALSE(session.select(scarlett().key()));
    CHECK_FALSE(session.usb());
    CHECK(session.device()->id() == "codec"); // the platform's next device
}

TEST_CASE("audio.session: the interface in use is lost — INTERNAL at once, one Lost event, then it comes back",
          "[app][audio-session]")
{
    Counters c;
    Engine engine(c);
    FakePlatform machine;
    machine.connected = {scarlett()};
    app::AudioSession session(machine, engine);
    REQUIRE(session.start(scarlett().key()));
    REQUIRE(session.usb());
    CHECK(session.poll(0).empty()); // the same interfaces as at start: nothing to say

    // Unplugged: the device reports lost() before the listing changes.
    machine.usbLost = true;
    auto events = session.poll(100); // the card is still listed (the kernel frees it when the handles close)
    CHECK(count(events, app::AudioEvent::Kind::Lost) == 1);
    CHECK(events.front().interface.name == "Scarlett 8i6 USB");
    CHECK_FALSE(session.usb());
    CHECK(session.device()->id() == "codec");
    CHECK(count(events, app::AudioEvent::Kind::Connected) == 0); // not "connected" again while it is still listed
    machine.connected.clear();
    events = session.poll(1100); // the listing agrees now: no second popup
    CHECK(events.empty());

    // Plugged back in: one Connected event; nothing switches by itself.
    machine.connected = {scarlett()};
    CHECK(session.poll(1500).empty()); // within the poll interval
    events = session.poll(2200);
    REQUIRE(count(events, app::AudioEvent::Kind::Connected) == 1);
    CHECK_FALSE(session.usb());
    REQUIRE(session.select(events.front().interface.key()));
    CHECK(session.usb());
    CHECK(c.prepares == 1);
}

TEST_CASE("audio.session: a lost interface that stays listed (a stall) is offered again after 5 s", "[app][audio-session]")
{
    Counters c;
    Engine engine(c);
    FakePlatform machine;
    machine.connected = {scarlett()};
    app::AudioSession session(machine, engine);
    REQUIRE(session.start(scarlett().key()));
    machine.usbLost = true;
    CHECK(count(session.poll(0), app::AudioEvent::Kind::Lost) == 1);
    CHECK(session.poll(1000).empty());
    CHECK(session.poll(4000).empty());
    CHECK(count(session.poll(6000), app::AudioEvent::Kind::Connected) == 1);
}

TEST_CASE("audio.session: the listing loses the interface in use before the device notices", "[app][audio-session]")
{
    Counters c;
    Engine engine(c);
    FakePlatform machine;
    machine.connected = {scarlett()};
    app::AudioSession session(machine, engine);
    REQUIRE(session.start(scarlett().key()));
    machine.connected.clear();
    const auto events = session.poll(0);
    CHECK(count(events, app::AudioEvent::Kind::Lost) == 1);
    CHECK(count(events, app::AudioEvent::Kind::Disconnected) == 0);
    CHECK(session.device()->id() == "codec");

    // Another interface coming and going while INTERNAL runs: Connected, then Disconnected.
    auto other = scarlett();
    other.name = "USB Audio CODEC";
    other.usbid = "08bb:2902";
    machine.connected = {other};
    CHECK(count(session.poll(2000), app::AudioEvent::Kind::Connected) == 1);
    machine.connected.clear();
    CHECK(count(session.poll(4000), app::AudioEvent::Kind::Disconnected) == 1);
}

TEST_CASE("audio.session: two identical interfaces are told apart by their USB path", "[app][audio-session]")
{
    Counters c;
    Engine engine(c);
    FakePlatform machine;
    auto a = scarlett();
    auto b = scarlett();
    b.id = "USB_1";
    b.card = 3;
    b.path = "usb-fsl-ehci.0-1.3";
    machine.connected = {a, b};
    app::AudioSession session(machine, engine);
    REQUIRE(session.start(""));
    CHECK(session.find(a.key()) == 0);
    CHECK(session.find(a.key(), "usb-fsl-ehci.0-1.3") == 1);
    REQUIRE(session.select(a.key(), "usb-fsl-ehci.0-1.3"));
    CHECK(session.device()->id() == "usb hw:USB_1,0");
}

TEST_CASE("audio.session: HYBRID bridges the interface beside the internal audio; losing it stops nothing",
          "[app][audio-session][hybrid]")
{
    Counters c;
    Engine engine(c);
    FakePlatform machine;
    auto slow = scarlett();
    slow.rate44k = false; // HYBRID converts: 48 kHz-only interfaces are fine
    machine.connected = {slow};
    app::AudioSession session(machine, engine);
    REQUIRE(session.start(""));
    REQUIRE(session.select(slow.key(), {}, true));
    CHECK(session.usb());
    CHECK(session.hybrid());
    CHECK(session.device()->id() == "codec+hw:USB,0");
    CHECK(session.inputMask() == (0x3 | (0x3FFull << 4))); // LINE IN and USB 1 … 10 together
    CHECK(session.describe() == "Scarlett 8i6 USB \xC2\xB7 10 IN / 6 OUT + INTERNAL");
    const auto starts = machine.log.started.size();

    // Unplugged: one Lost event, the same device keeps running (no restart, no gap).
    machine.bridgeLost = true;
    auto events = session.poll(100);
    CHECK(count(events, app::AudioEvent::Kind::Lost) == 1);
    CHECK_FALSE(session.usb());
    CHECK(machine.log.started.size() == starts);
    CHECK(session.device()->id() == "codec+hw:USB,0");
    machine.connected.clear();
    CHECK(session.poll(1200).empty());

    // A bridge that does not open: INTERNAL runs (the codec), select() says no.
    machine.connected = {slow};
    session.poll(2400);
    machine.bridgeWorks = false;
    CHECK_FALSE(session.select(slow.key(), {}, true));
    CHECK_FALSE(session.usb());
}
