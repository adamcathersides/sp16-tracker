#include "deck/boards/sp16/Controls.h"
#include "deck/platforms/shared/Settings.h"
#include "deck/platforms/shared/display/MemorySurface.h"
#include "deck/platforms/shared/input/QueuedPanel.h"
#include "deck/platforms/shared/midi/LoopbackMidi.h"
#include "deck/platforms/shared/system/DesktopTuning.h"
#include "deck/platforms/shared/system/VirtualClock.h"

#include <catch_amalgamated.hpp>

#include <array>
#include <vector>

using namespace deck::platform::shared;

TEST_CASE("loopback MIDI returns what was written with its time")
{
    LoopbackMidiSystem midi(2);
    REQUIRE(midi.list().size() == 2);
    REQUIRE_FALSE(midi.open("loop:3").ok());
    auto port = midi.open("loop:1");
    REQUIRE(port.ok());
    auto& p = *port.value();
    REQUIRE(p.inputHandle() >= 0);
    const std::uint8_t msg[] = {0x90, 60, 100, 0xF8};
    REQUIRE(p.write(msg) == 4);
    std::array<std::uint8_t, 2> buf {};
    std::int64_t t = 0;
    REQUIRE(p.read(buf, t) == 2);
    REQUIRE(t > 0);
    REQUIRE(buf[0] == 0x90);
    REQUIRE(p.read(buf, t) == 2);
    REQUIRE(buf[1] == 0xF8);
    REQUIRE(p.read(buf, t) == 0);
    REQUIRE(p.writeRealtime(0xFA));
    REQUIRE(p.read(buf, t) == 1);
    REQUIRE(buf[0] == 0xFA);
}

namespace
{
struct Sink final : deck::hal::TriggerSink
{
    std::vector<int> hits, releases;
    void padHit(int pad, int velocity, std::int64_t) noexcept override
    {
        hits.push_back((pad + 1) * 1000 + velocity);
    }
    void padRelease(int pad, std::int64_t) noexcept override { releases.push_back(pad + 1); }
};
} // namespace

TEST_CASE("queued panel feeds the trigger sink and the UI queue")
{
    QueuedPanel panel {deck::hal::PanelCaps {}, deck::sp16::padIndex};
    Sink sink;
    REQUIRE(panel.start(&sink).ok());
    panel.tap(deck::sp16::pad(5), 90);
    panel.tap(deck::sp16::Control::Play);
    REQUIRE(sink.hits == std::vector<int> {5090});
    REQUIRE(sink.releases == std::vector<int> {5});
    deck::hal::ControlEvent e;
    int n = 0;
    while (panel.pop(e))
    {
        REQUIRE(e.timeNs > 0);
        REQUIRE(e.source == deck::hal::kSourceScript);
        ++n;
    }
    REQUIRE(n == 4);
    panel.stop();
    panel.tap(deck::sp16::pad(1));
    REQUIRE(sink.hits.size() == 1);
}

TEST_CASE("queued panel without a pad index has no fast path")
{
    QueuedPanel panel;
    Sink sink;
    REQUIRE(panel.start(&sink).ok());
    panel.tap(deck::sp16::pad(5), 90);
    REQUIRE(sink.hits.empty());
    deck::hal::ControlEvent e;
    REQUIRE(panel.pop(e)); // the UI still gets it
}

TEST_CASE("virtual clock only moves when told")
{
    VirtualClock c(100);
    REQUIRE(c.monotonicNs() == 100);
    c.sleepUntilNs(50);
    REQUIRE(c.monotonicNs() == 100);
    c.sleepUntilNs(1'000);
    REQUIRE(c.monotonicNs() == 1'000);
    c.advance(5);
    REQUIRE(c.monotonicNs() == 1'005);
    REQUIRE(c.wallTrusted());
}

TEST_CASE("memory display gives a soft surface")
{
    MemoryDisplay d({16, 8});
    REQUIRE_FALSE(d.createSurface(deck::hal::RenderBackend::Gles2).ok());
    auto s = d.createSurface(deck::hal::RenderBackend::Soft);
    REQUIRE(s.ok());
    auto* fb = s.value()->backBuffer();
    REQUIRE(fb->size == deck::hal::Size {16, 8});
    REQUIRE(fb->strideBytes == 64);
    static_cast<std::uint32_t*>(fb->pixels)[16 * 2 + 3] = 0xABCDEFu;
    const deck::hal::Rect r {1, 1, 2, 2};
    s.value()->present({&r, 1});
    auto& m = static_cast<MemorySurface&>(*s.value());
    REQUIRE(m.frames() == 1);
    REQUIRE(m.pixel(3, 2) == 0xABCDEFu);
    REQUIRE(m.lastDamage().size() == 1);
}

TEST_CASE("desktop tuning honours realtime=off and thread_map")
{
    deck::hal::PlatformSettings s {{"realtime", "off"}, {"thread_map", "worker:0@5"}};
    DesktopTuning t(s);
    auto map = t.threadMap();
    const auto report = t.apply(map);
    REQUIRE_FALSE(report.realtimeGranted);
    REQUIRE_FALSE(map[deck::base::threads::Role::Audio].realtime);
    REQUIRE(map[deck::base::threads::Role::Worker].priority == 5);
    REQUIRE(map[deck::base::threads::Role::Worker].cores == 1);
}

TEST_CASE("settings helpers")
{
    deck::hal::PlatformSettings s {{"a", "12"}, {"b", "x"}, {"c", "on"}};
    REQUIRE(settingInt(s, "a", 0) == 12);
    REQUIRE(settingInt(s, "b", 7) == 7);
    REQUIRE(settingBool(s, "c", false));
    REQUIRE(settingBool(s, "missing", true));
    REQUIRE(setting(s, "missing", "d") == "d");
}
