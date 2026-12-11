// The hal contract: what every platform promises, run against the platform this build selected (hal::createPlatform,
// as an app creates it). A platform is done when it passes the same suite as sp16, linux and headless.
//
// Optional real devices are tried only where they exist: the platform's display when it has one, the loopback MIDI
// ports when it offers them, the default sound card only with DECK_CONTRACT_AUDIO=1 (CI runners have none). On the
// SP-16 the platform owns the panel and the codecs, so the suite runs there only with DECK_CONTRACT_DEVICE=1.
#include "deck/Config.h"
#include "deck/hal/Platform.h"
#include "deck/os/Process.h"
#include "deck/os/Time.h"

#include <catch_amalgamated.hpp>

#include <algorithm>
#include <array>
#include <atomic>
#include <cstdio>
#include <filesystem>
#include <memory>
#include <string>

namespace hal = deck::hal;

namespace
{
bool enabled(const char* variable) { return deck::base::os::environment(variable).value_or("") == "1"; }

bool skipOnDevice()
{
#if DECK_PLATFORM_sp16
    return ! enabled("DECK_CONTRACT_DEVICE");
#else
    return false;
#endif
}

std::unique_ptr<hal::Platform> platform()
{
    // No window: CI has no display, and the display test opens a surface itself where a display exists.
    hal::PlatformSettings s {{"display", "none"}, {"data_root", std::string(DECK_ARTIFACT_DIR) + "/contract"}};
    if (const auto d = deck::base::os::environment("DECK_CONTRACT_DISPLAY"))
        s["display"] = *d;
    auto created = hal::createPlatform({"deck-contract", "deck contract"}, s);
    REQUIRE(created.ok());
    return std::move(created.value());
}

// Counts periods, checks the shape of each one, writes silence.
struct Counter final : hal::AudioCallback
{
    std::atomic<int> periods {0}, badShape {0};
    hal::AudioFormat format;
    void prepare(const hal::AudioFormat& f) override { format = f; }
    void process(const hal::AudioIO& io) noexcept override
    {
        if (io.frames != format.periodFrames || static_cast<int>(io.outputs.size()) != format.outputChannels)
            ++badShape;
        for (float* out : io.outputs)
            for (int i = 0; i < io.frames; ++i)
                out[i] = 0.0f;
        ++periods;
    }
};

bool waitFor(const std::atomic<int>& v, int atLeast, std::int64_t timeoutNs)
{
    const auto end = deck::base::os::monotonicNs() + timeoutNs;
    while (v.load() < atLeast && deck::base::os::monotonicNs() < end)
        deck::base::os::sleepForNs(1'000'000);
    return v.load() >= atLeast;
}

void runDevice(hal::AudioSystem& audio, const std::string& id)
{
    hal::AudioRequest rq;
    rq.id = id;
    rq.periodFrames = 64;
    rq.inputChannels = 0;
    rq.outputChannels = 2;
    auto opened = audio.open(rq);
    REQUIRE(opened.ok());
    auto& device = *opened.value();
    Counter c;
    REQUIRE(device.start(c).ok());
    CHECK(waitFor(c.periods, 20, 2'000'000'000));
    device.stop();
    const int first = c.periods.load();
    CHECK(c.badShape == 0);
    CHECK(device.stats().periods >= static_cast<std::uint64_t>(first > 0 ? 1 : 0));
    // start, stop, start: a device is reusable.
    REQUIRE(device.start(c).ok());
    CHECK(waitFor(c.periods, first + 10, 2'000'000'000));
    device.stop();
    CHECK_FALSE(device.lost());
}
} // namespace

TEST_CASE("contract: the platform names itself, its board and its thread map")
{
    if (skipOnDevice())
        SKIP("the SP-16's devices: DECK_CONTRACT_DEVICE=1 on a unit");
    auto p = platform();
    CHECK_FALSE(p->id().empty());
    CHECK_FALSE(p->describe().empty());
    CHECK_FALSE(p->board().id.empty());
    CHECK(hal::appIdentity().id == "deck-contract");
    CHECK_FALSE(p->threadMap().describe().empty());
}

TEST_CASE("contract: the clock is monotonic and sleeps until the time asked")
{
    if (skipOnDevice())
        SKIP("the SP-16's devices: DECK_CONTRACT_DEVICE=1 on a unit");
    auto p = platform();
    auto& clock = p->clock();
    std::int64_t last = clock.monotonicNs();
    for (int i = 0; i < 10000; ++i)
    {
        const auto now = clock.monotonicNs();
        REQUIRE(now >= last);
        last = now;
    }
    const auto target = clock.monotonicNs() + 2'000'000;
    clock.sleepUntilNs(target);
    CHECK(clock.monotonicNs() >= target);
}

TEST_CASE("contract: the null audio device runs 64-frame periods, and starts again after a stop")
{
    if (skipOnDevice())
        SKIP("the SP-16's devices: DECK_CONTRACT_DEVICE=1 on a unit");
    auto p = platform();
    bool listed = false;
    for (const auto& d : p->audio().list())
        listed = listed || d.id == "null";
    REQUIRE(listed);
    runDevice(p->audio(), "null");
}

TEST_CASE("contract: the default sound card runs 64-frame periods")
{
    if (skipOnDevice())
        SKIP("the SP-16's devices: DECK_CONTRACT_DEVICE=1 on a unit");
    if (! enabled("DECK_CONTRACT_AUDIO"))
        SKIP("no sound card asked for (DECK_CONTRACT_AUDIO=1)");
    auto p = platform();
    runDevice(p->audio(), "default");
}

TEST_CASE("contract: a loopback MIDI port round-trips SysEx")
{
    if (skipOnDevice())
        SKIP("the SP-16's devices: DECK_CONTRACT_DEVICE=1 on a unit");
    auto p = platform();
    bool loop = false;
    for (const auto& info : p->midi().list())
        loop = loop || info.id == "loop:1";
    if (! loop)
        SKIP("this platform offers no loopback MIDI port");
    auto port = p->midi().open("loop:1");
    REQUIRE(port.ok());
    const std::array<std::uint8_t, 6> sysex {0xF0, 0x7D, 0x01, 0x02, 0x03, 0xF7};
    REQUIRE(port.value()->write(sysex) == static_cast<int>(sysex.size()));
    std::array<std::uint8_t, 64> in {};
    std::int64_t t = 0;
    int got = 0;
    const auto end = deck::base::os::monotonicNs() + 1'000'000'000;
    while (got < static_cast<int>(sysex.size()) && deck::base::os::monotonicNs() < end)
    {
        const int n = port.value()->read(std::span(in).subspan(static_cast<std::size_t>(got)), t);
        if (n > 0)
            got += n;
        else
            deck::base::os::sleepForNs(1'000'000);
    }
    REQUIRE(got == static_cast<int>(sysex.size()));
    CHECK(std::equal(sysex.begin(), sysex.end(), in.begin()));
}

TEST_CASE("contract: the storage folders exist and are writable")
{
    if (skipOnDevice())
        SKIP("the SP-16's devices: DECK_CONTRACT_DEVICE=1 on a unit");
    auto p = platform();
    const auto paths = p->storage().paths();
    for (const auto& dir : {paths.data, paths.config, paths.cache, paths.logs, paths.temp})
    {
        INFO(dir);
        REQUIRE_FALSE(dir.empty());
        std::filesystem::create_directories(dir);
        const auto probe = std::filesystem::path(dir) / "deck-contract.probe";
        {
            std::FILE* f = std::fopen(probe.c_str(), "wb");
            REQUIRE(f != nullptr);
            CHECK(std::fputs("ok", f) >= 0);
            CHECK(std::fclose(f) == 0);
        }
        CHECK(std::filesystem::remove(probe));
    }
}

TEST_CASE("contract: a display presents a software frame")
{
    if (skipOnDevice())
        SKIP("the SP-16's devices: DECK_CONTRACT_DEVICE=1 on a unit");
    auto p = platform();
    auto* display = p->display();
    if (display == nullptr)
        SKIP("no display (DECK_CONTRACT_DISPLAY=<the platform's display setting> to try one)");
    CHECK(display->mode().size.width > 0);
    auto surface = display->createSurface(hal::RenderBackend::Soft);
    REQUIRE(surface.ok());
    auto* fb = surface.value()->backBuffer();
    REQUIRE(fb != nullptr);
    CHECK(fb->size.width > 0);
    surface.value()->present({});
}
