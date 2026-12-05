// The SPI links' threads over a descriptor: the EBUSY rule of the driver configuration, the panel link end to end
// (RX frames in → control events, pad hits on the trigger sink, touch events; TX lamp frames out through the transfer
// request) and the strip link, over a SOCK_SEQPACKET socket pair standing in for the device.
#include "PanelTestFrames.h"

#include "deck/base/threads/ThreadMap.h"
#include "deck/boards/sp16/Controls.h"
#include "deck/os/Time.h"
#include "deck/platforms/sp16/io/CdcStrip.h"
#include "deck/platforms/sp16/io/PanelLink.h"

#include <catch_amalgamated.hpp>

#include <sys/socket.h>
#include <unistd.h>

#include <atomic>
#include <cerrno>
#include <cstring>
#include <mutex>
#include <vector>

using namespace deck::platform::imx6::io;

namespace
{
// The fake driver: records every request, refuses a chosen one with EBUSY while the timer runs.
struct FakeDriver
{
    std::mutex mutex;
    std::vector<std::pair<unsigned long, std::uint32_t>> calls; // request, argument value (TX: first byte)
    std::vector<std::array<std::uint8_t, kFrameBytes>> tx;
    bool timerOn = true; // the stock app left it on
    bool busyWhileTimer = true;
    void reset()
    {
        std::lock_guard lock(mutex);
        calls.clear();
        tx.clear();
        timerOn = true;
    }
};
FakeDriver gDriver;

int fakeIoctl(int, unsigned long req, void* arg) noexcept
{
    std::lock_guard lock(gDriver.mutex);
    std::uint32_t v = 0;
    if (req == kReqTransfer)
    {
        const auto* t = static_cast<const SpiTransfer*>(arg);
        std::array<std::uint8_t, kFrameBytes> f {};
        std::memcpy(f.data(), reinterpret_cast<const void*>(static_cast<std::uintptr_t>(t->txBuf)), kFrameBytes);
        gDriver.tx.push_back(f);
        v = t->bytes;
    }
    else if (req == kReqSetTimer || req == kReqSetEndian || req == kReqStripReset)
        v = *static_cast<std::uint8_t*>(arg);
    else if (req == kReqSetBits)
        v = *static_cast<std::uint16_t*>(arg);
    else
        v = *static_cast<std::uint32_t*>(arg);
    gDriver.calls.push_back({req, v});
    if (req == kReqSetTimer)
    {
        gDriver.timerOn = v != 0;
        return 0;
    }
    if (req != kReqTransfer && gDriver.timerOn && gDriver.busyWhileTimer)
    {
        errno = EBUSY;
        return -1;
    }
    return 0;
}

struct Pair
{
    int dev = -1, test = -1;
    Pair()
    {
        int fds[2];
        REQUIRE(::socketpair(AF_UNIX, SOCK_SEQPACKET, 0, fds) == 0);
        dev = fds[0];
        test = fds[1];
    }
    ~Pair()
    {
        if (test >= 0)
            ::close(test);
    }
};

struct Sink final : deck::hal::TriggerSink
{
    std::atomic<int> hits {0}, lastVelocity {0};
    void padHit(int, int velocity, std::int64_t) noexcept override
    {
        lastVelocity = velocity;
        ++hits;
    }
    void padRelease(int, std::int64_t) noexcept override {}
};

template <typename F>
bool waitFor(F f)
{
    for (int i = 0; i < 400; ++i)
    {
        if (f())
            return true;
        deck::base::os::sleepForNs(5'000'000);
    }
    return false;
}
} // namespace

TEST_CASE("sp16 links: configuration happens with the timer off, the timer goes on last and off before close")
{
    gDriver.reset();
    Pair pair;
    {
        SpiDevice dev("panel", "/dev/null", &fakeIoctl, pair.dev);
        REQUIRE(dev.open(kPanelSteps));
        std::lock_guard lock(gDriver.mutex);
        REQUIRE(gDriver.calls.size() == 6);
        CHECK(gDriver.calls.front() == std::pair {kReqSetTimer, 0u});
        CHECK(gDriver.calls[1] == std::pair {kReqSetBits, 32u});
        CHECK(gDriver.calls[3] == std::pair {kReqSetBytes, 128u});
        CHECK(gDriver.calls[4] == std::pair {kReqSetInterval, 3u});
        CHECK(gDriver.calls.back() == std::pair {kReqSetTimer, 1u});
        CHECK(gDriver.timerOn);
    }
    std::lock_guard lock(gDriver.mutex);
    CHECK(gDriver.calls.back() == std::pair {kReqSetTimer, 0u}); // closed: idle for the next owner
    CHECK_FALSE(gDriver.timerOn);
}

TEST_CASE("sp16 links: a refused step names the device, the step and the errno, and leaves the device idle")
{
    gDriver.reset();
    Pair pair;
    SpiDevice dev("touch strip", "/dev/null", +[](int fd, unsigned long req, void* arg) noexcept {
        if (req == kReqSetBytes)
        {
            (void) fakeIoctl(fd, req, arg);
            errno = EINVAL;
            return -1;
        }
        return fakeIoctl(fd, req, arg);
    }, pair.dev);
    const auto r = dev.open(kStripSteps);
    REQUIRE_FALSE(r);
    CHECK(r.error().detail.find("touch strip: set bytes (0x40047004) failed") != std::string::npos);
    CHECK_FALSE(dev.isOpen());
    CHECK_FALSE(gDriver.timerOn);
}

TEST_CASE("sp16 links: the strip opens at 32 bits a word, without the converter reset (a 2 s sleep in the driver)")
{
    gDriver.reset();
    Pair pair;
    SpiDevice dev("touch strip", "/dev/null", &fakeIoctl, pair.dev);
    REQUIRE(dev.open(kStripSteps));
    std::lock_guard lock(gDriver.mutex);
    bool bits = false;
    for (const auto& [req, value] : gDriver.calls)
    {
        CHECK(req != kReqStripReset);
        bits = bits || (req == kReqSetBits && value == 32);
    }
    CHECK(bits);
}

TEST_CASE("sp16 links: the panel link decodes frames, fast-paths pads, sends lamps and the standby flag")
{
    gDriver.reset();
    Pair pair;
    const auto map = deck::base::threads::desktopThreadMap();
    PanelLinkOptions o;
    o.ioctl = &fakeIoctl;
    o.adoptFd = pair.dev;
    PanelLink link(map, o);
    Sink sink;
    REQUIRE(link.start(&sink));
    CHECK(link.running());
    // The first TX frame goes out at once (dark lamps).
    REQUIRE(waitFor([] {
        std::lock_guard lock(gDriver.mutex);
        return ! gDriver.tx.empty();
    }));

    paneltest::RxFrame f;
    auto send = [&] { REQUIRE(::write(pair.test, f.finish(), kFrameBytes) == kFrameBytes); };
    send(); // the reference frame: pots report
    f.button(2, 3, true); // PLAY
    f.pad(4, PadCurve::emulatorWord(90), 512);
    send();
    std::vector<deck::hal::ControlEvent> events;
    REQUIRE(waitFor([&] {
        deck::hal::ControlEvent e;
        while (link.pop(e))
            events.push_back(e);
        return events.size() >= 5;
    }));
    CHECK(sink.hits == 1);
    CHECK(sink.lastVelocity == 90);
    bool play = false, pad = false;
    for (const auto& e : events)
    {
        play = play || (e.control == deck::sp16::Control::Play && e.kind == deck::hal::ControlEvent::Kind::Press);
        pad = pad || (e.control == deck::sp16::pad(4) && e.value == 90);
    }
    CHECK(play);
    CHECK(pad);

    // A corrupt frame is counted and ignored.
    f.b[3] ^= 0xff;
    REQUIRE(::write(pair.test, f.b.data(), kFrameBytes) == kFrameBytes);
    REQUIRE(waitFor([&] { return link.stats().badCrc == 1; }));
    f.b[3] ^= 0xff;

    // Touch: four stable samples → Down on the touch queue.
    auto [rx, ry] = paneltest::rawTouch(123, 321);
    f.touch(rx, ry);
    for (int i = 0; i < 4; ++i)
        send();
    deck::hal::TouchEvent te;
    REQUIRE(waitFor([&] { return link.touch().pop(te); }));
    CHECK(te.kind == deck::hal::TouchEvent::Kind::Down);
    CHECK(te.x == 123);
    CHECK(te.y == 321);

    // Lamps: staged on the UI thread, sent by the reader.
    link.setLamp(deck::sp16::pad(1), {255, 0, 0}, 255);
    link.commitLamps();
    REQUIRE(waitFor([] {
        std::lock_guard lock(gDriver.mutex);
        return gDriver.tx.back()[static_cast<std::size_t>(rgbOffset(0x10))] == kRgbFullScale;
    }));
    link.hardMute(true);
    REQUIRE(waitFor([] {
        std::lock_guard lock(gDriver.mutex);
        return (gDriver.tx.back()[kTxHardMuteOffset] & 1) == 1;
    }));
    REQUIRE(link.enterStandby());
    REQUIRE(waitFor([] {
        std::lock_guard lock(gDriver.mutex);
        const auto& b = gDriver.tx.back();
        return (b[kTxStandbyOffset] & 1) == 1 && b[static_cast<std::size_t>(rgbOffset(0x10))] == 0;
    }));
    {
        std::lock_guard lock(gDriver.mutex);
        for (const auto& b : gDriver.tx)
            CHECK(crcX25(b.data(), kCrcOffset) == static_cast<std::uint16_t>(b[kCrcOffset] | b[kCrcOffset + 1] << 8));
    }
    link.stop();
    CHECK_FALSE(link.running());
    CHECK_FALSE(link.enterStandby());
    std::lock_guard lock(gDriver.mutex);
    CHECK_FALSE(gDriver.timerOn);
}

TEST_CASE("sp16 links: setPadCurve reaches the decoder on the next frame")
{
    gDriver.reset();
    Pair pair;
    const auto map = deck::base::threads::desktopThreadMap();
    PanelLinkOptions o;
    o.ioctl = &fakeIoctl;
    o.adoptFd = pair.dev;
    PanelLink link(map, o);
    Sink sink;
    REQUIRE(link.start(&sink));

    // A light press: a hit at the factory threshold, below the threshold PAD THRESHOLD 16 sets.
    PadCalibration high;
    high.thresholdStep = 16;
    const PadCurve factory, raised(high);
    int light = 0;
    for (int w = 0; w <= PadCurve::kWordMax && light == 0; ++w)
        if (factory.velocity(w) > 0 && raised.velocity(w) == 0)
            light = w;
    REQUIRE(light > 0);

    paneltest::RxFrame f;
    auto send = [&] { REQUIRE(::write(pair.test, f.finish(), kFrameBytes) == kFrameBytes); };
    send(); // the reference frame
    link.setPadCurve(16, 8);
    f.pad(4, light, 512);
    send();
    f.pad(4, 0, 0);
    send();
    REQUIRE(waitFor([&] { return link.stats().frames >= 3; }));
    CHECK(sink.hits == 0);

    link.setPadCurve(1, 8); // back to the factory threshold: the same press is a hit
    f.pad(4, light, 512);
    send();
    REQUIRE(waitFor([&] { return sink.hits == 1; }));
    link.stop();
}

TEST_CASE("sp16 links: the strip link turns CDC frames into strip events")
{
    gDriver.reset();
    Pair pair;
    const auto map = deck::base::threads::desktopThreadMap();
    CdcStrip strip(map, "/dev/null", &fakeIoctl, pair.dev);
    REQUIRE(strip.start());
    const std::uint8_t touch[4] = {static_cast<std::uint8_t>(0x7f - 33), 0x80, 0, 0};
    const std::uint8_t lift[4] = {0x7f, 0x00, 0, 0};
    REQUIRE(::write(pair.test, touch, 4) == 4);
    REQUIRE(::write(pair.test, lift, 4) == 4);
    std::vector<deck::hal::StripEvent> events;
    REQUIRE(waitFor([&] {
        deck::hal::StripEvent e;
        while (strip.pop(e))
            events.push_back(e);
        return events.size() >= 2;
    }));
    CHECK((events[0].contact && events[0].position == 33));
    CHECK((! events[1].contact && events[1].position == 33));
    strip.stop();
    std::lock_guard lock(gDriver.mutex);
    CHECK_FALSE(gDriver.timerOn);
}
