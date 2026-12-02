// The DJS-1000 on the SP-16's i.MX6 platform (Jérémi Panneton's port): its panel frames, its lamp and flag bytes, the
// audio mute the panel holds until a stream runs, and which unit the platform drives.
#include "deck/boards/djs1000/Board.h"
#include "deck/boards/sp16/Controls.h"
#include "deck/platforms/sp16/io/LampSchedule.h"
#include "deck/platforms/sp16/io/PanelCodec.h"
#include "deck/platforms/sp16/io/TouchDecoder.h"
#include "deck/platforms/sp16/io/Unit.h"

#include <catch_amalgamated.hpp>

#include <array>

using namespace deck::platform::imx6::io;
namespace djs = deck::djs1000;

namespace
{
constexpr std::int64_t kMs = 1'000'000;
}

TEST_CASE("djs1000 panel: little-endian words and the DJS pad-mode row")
{
    DecoderConfig config;
    config.unit = Unit::Djs1000;
    PanelDecoder decoder(config);
    std::array<std::uint8_t, kFrameBytes> frame {};
    frame[1] = 1 << 4;  // MUTE (the SP-16's TRACK bit)
    frame[6] = 1 << 5;  // SYNC, in the DJ section's byte
    frame[0x58] = 0x34; // the tempo fader, little-endian 0x234
    frame[0x59] = 0x02;
    EventBatch batch;
    decoder.decode(frame.data(), 0, batch);
    bool mute = false, sync = false, tempo = false;
    for (int i = 0; i < batch.count; ++i)
    {
        const auto& e = batch.events[static_cast<std::size_t>(i)];
        REQUIRE(e.control != djs::Control::PadModeTrack);
        mute = mute || (e.control == djs::Control::PadModeMute && e.kind == deck::hal::ControlEvent::Kind::Press);
        sync = sync || (e.control == djs::Control::Sync && e.kind == deck::hal::ControlEvent::Kind::Press);
        tempo = tempo || (e.control == djs::Control::TempoFader && e.value == 0x234);
    }
    CHECK(mute);
    CHECK(sync);
    CHECK(tempo);
}

TEST_CASE("djs1000 panel: the SP-16 map is untouched (big-endian, five button bytes)")
{
    PanelDecoder decoder; // Unit::Sp16
    std::array<std::uint8_t, kFrameBytes> frame {};
    frame[1] = 1 << 4; // TRACK on the SP-16
    frame[6] = 0xff;   // not a button byte on the SP-16
    EventBatch batch;
    decoder.decode(frame.data(), 0, batch);
    bool track = false;
    for (int i = 0; i < batch.count; ++i)
    {
        const auto& e = batch.events[static_cast<std::size_t>(i)];
        track = track || e.control == deck::sp16::Control::PadModeTrack;
        CHECK(e.control != djs::Control::Sync);
    }
    CHECK(track);
}

TEST_CASE("djs1000 TX: standby and mute are separate bits of one byte, no SP-16 marker")
{
    TxFrame frame(Unit::Djs1000);
    frame.setStartup(true);
    frame.setHardMute(true);
    frame.setStandby(true);
    frame.setStartup(false);
    frame.finish();
    CHECK(frame.data()[djs1000::kTxFlagsOffset] == (djs1000::kFlagMute | djs1000::kFlagStandby));
    CHECK(frame.data()[djs1000::kTxBrightnessOffset] == 4);
    CHECK(frame.data()[kTxMarkerOffset] == 0);
    frame.setHardMute(false);
    CHECK(frame.standby());
    CHECK_FALSE(frame.hardMuted());
}

TEST_CASE("djs1000 TX: a key lamp is two bits, bright or dim")
{
    TxFrame frame(Unit::Djs1000);
    REQUIRE(frame.setLamp(djs::Control::Sync, {255, 255, 255}, 255)); // lamp 0x1b: byte 0x6a, bits 0-1
    CHECK((frame.data()[0x6a] & 3) == 1);
    REQUIRE(frame.setLamp(djs::Control::Sync, {255, 255, 255}, 40));
    CHECK((frame.data()[0x6a] & 3) == 3);
    REQUIRE(frame.setLamp(djs::Control::Sync, {0, 0, 0}, 0));
    CHECK((frame.data()[0x6a] & 3) == 0);
    CHECK_FALSE(frame.setLamp(djs::Control::PadModeTrack, {255, 255, 255}, 255)); // no TRACK key
    CHECK_FALSE(TxFrame {}.setLamp(djs::Control::Sync, {255, 255, 255}, 255));    // the SP-16 has no SYNC
}

TEST_CASE("djs1000 touch: little-endian words at its own offsets")
{
    TouchDecoder sp16;
    TouchDecoder djs1000({}, Unit::Djs1000);
    std::array<std::uint8_t, kFrameBytes> frame {};
    // 512 read little-endian (inside the contact rectangle); read big-endian these bytes would be 2 (outside).
    frame[djs1000::kTouchXOffset] = 0x00;
    frame[djs1000::kTouchXOffset + 1] = 0x02;
    frame[djs1000::kTouchYOffset] = 0x00;
    frame[djs1000::kTouchYOffset + 1] = 0x02;
    deck::hal::TouchEvent e;
    for (int i = 0; i < 6; ++i)
        (void) djs1000.decode(frame.data(), i * kMs, e);
    CHECK(djs1000.down());
    for (int i = 0; i < 6; ++i)
        (void) sp16.decode(frame.data(), i * kMs, e);
    CHECK_FALSE(sp16.down()); // nothing at the SP-16's offsets
}

TEST_CASE("djs1000 lamps: an audio mute change is sent before the heartbeat")
{
    LampSchedule schedule(Unit::Djs1000);
    TxFrame out(Unit::Djs1000);
    std::int64_t wait = 0;
    REQUIRE(schedule.take(0, out, wait, true));
    CHECK(out.hardMuted());
    REQUIRE(schedule.take(10 * kMs, out, wait, false));
    CHECK_FALSE(out.hardMuted());
    REQUIRE(schedule.take(20 * kMs, out, wait, true));
    CHECK(out.hardMuted());
    schedule.setHardMute(true);
    REQUIRE(schedule.take(30 * kMs, out, wait, false));
    CHECK(out.hardMuted());
}

TEST_CASE("djs1000 unit: the setting, then the boot menu, then the stock program")
{
    STATIC_REQUIRE(unitFrom("", "", false) == Unit::Sp16);
    STATIC_REQUIRE(unitFrom("", "", true) == Unit::Djs1000);
    STATIC_REQUIRE(unitFrom("", "sp16", true) == Unit::Sp16);
    STATIC_REQUIRE(unitFrom("djs1000", "sp16", false) == Unit::Djs1000);
    STATIC_REQUIRE_FALSE(unitFrom("", "xdj", false).has_value());
    STATIC_REQUIRE(unitName(Unit::Djs1000) == "djs1000");
}
