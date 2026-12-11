// The TX lamp frame and its schedule, the LCD touch debounce and calibration, the strip codec.
#include "PanelTestFrames.h"

#include "deck/boards/sp16/Controls.h"
#include "deck/platforms/sp16/io/LampSchedule.h"
#include "deck/platforms/sp16/io/PanelMap.h"
#include "deck/platforms/sp16/io/StripCodec.h"
#include "deck/platforms/sp16/io/TouchDecoder.h"

#include <catch_amalgamated.hpp>

#include <set>

using namespace deck::platform::imx6::io;

namespace
{
constexpr std::int64_t kMs = 1'000'000;
bool txOk(const TxFrame& f)
{
    const auto* b = f.data();
    return b[0] == kTxHeader && b[kTxMarkerOffset] == kTxMarker &&
           crcX25(b, kCrcOffset) == static_cast<std::uint16_t>(b[kCrcOffset] | b[kCrcOffset + 1] << 8);
}
} // namespace

TEST_CASE("sp16 lamps: every lamp control of the vocabulary that the panel has maps to one channel")
{
    std::set<int> rgb, mono;
    for (const auto& l : kLamps)
    {
        INFO(deck::sp16::nameOf(l.control));
        CHECK(deck::sp16::info(l.control).lamp != deck::hal::LampKind::None);
        CHECK((l.rgb ? rgb : mono).insert(l.channel).second); // no channel twice
        CHECK(l.rgb == (deck::sp16::info(l.control).lamp == deck::hal::LampKind::Rgb));
    }
    CHECK(rgb.size() == static_cast<std::size_t>(kRgbChannels));
    // The RGB channels' bytes never overlap the mono bytes, the flags or the trailer.
    std::set<int> bytes;
    for (int ch = 0; ch < kRgbChannels; ++ch)
        for (int k = 0; k < 3; ++k)
            CHECK(bytes.insert(rgbOffset(ch) + k).second);
    for (const auto& m : kMono)
    {
        CHECK(bytes.count(m.byte) == 0);
        CHECK(m.byte < kCrcOffset);
    }
}

TEST_CASE("sp16 lamps: colour x level is scaled to the panel's full scale, mono lamps light and dim")
{
    TxFrame f;
    REQUIRE(f.setLamp(deck::sp16::pad(1), {255, 128, 0}, 255));
    const auto* p = f.data() + rgbOffset(0x10);
    CHECK(p[0] == kRgbFullScale);
    CHECK(p[1] == 37);
    CHECK(p[2] == 0);
    REQUIRE(f.setLamp(deck::sp16::step(3), {1, 0, 0}, 1)); // a lit channel stays lit
    CHECK(f.data()[rgbOffset(2)] == 1);
    REQUIRE(f.setLamp(deck::sp16::Control::Play, {0, 255, 0}, 255));
    const auto& play = kMono[7];
    CHECK((f.data()[play.byte] >> play.bit & 1) == 1);
    CHECK((f.data()[play.flagByte] >> play.bit & 1) == 0);
    REQUIRE(f.setLamp(deck::sp16::Control::Play, {0, 255, 0}, 40)); // dim
    CHECK((f.data()[play.flagByte] >> play.bit & 1) == 1);
    REQUIRE(f.setLamp(deck::sp16::Control::Play, {0, 0, 0}, 255)); // black = off
    CHECK((f.data()[play.byte] >> play.bit & 1) == 0);
    CHECK_FALSE(f.setLamp(deck::sp16::Control::Knob1, {255, 255, 255}, 255)); // no lamp
    f.finish();
    CHECK(txOk(f));
    CHECK(f.data()[kTxBrightnessOffset] == 4);
}

TEST_CASE("sp16 lamps: the schedule sends on change at most every 10 ms, else the 4 Hz heartbeat")
{
    LampSchedule s;
    TxFrame out;
    std::int64_t wait = 0;
    REQUIRE(s.take(0, out, wait)); // the first frame at once
    CHECK(txOk(out));
    CHECK_FALSE(s.take(5 * kMs, out, wait));
    CHECK(wait >= 240 * kMs);
    TxFrame lit;
    lit.setLamp(deck::sp16::Control::Rec, {255, 0, 0}, 255);
    lit.finish();
    s.publish(lit);
    CHECK_FALSE(s.take(6 * kMs, out, wait)); // within 10 ms of the last frame
    CHECK(wait <= 4 * kMs);
    REQUIRE(s.take(10 * kMs, out, wait));
    CHECK(out == lit);
    s.publish(lit); // the same frame again is no change
    CHECK_FALSE(s.take(30 * kMs, out, wait));
    CHECK_FALSE(s.take(259 * kMs, out, wait));
    REQUIRE(s.take(260 * kMs, out, wait)); // heartbeat
    CHECK(out == lit);
}

TEST_CASE("sp16 lamps: HardMute marks every frame at once; standby sends dark frames with the flag for good")
{
    LampSchedule s;
    TxFrame out, lit;
    std::int64_t wait = 0;
    REQUIRE(s.take(0, out, wait));
    lit.setLamp(deck::sp16::pad(2), {255, 255, 255}, 255);
    lit.finish();
    s.publish(lit);
    REQUIRE(s.take(20 * kMs, out, wait));
    CHECK_FALSE(out.hardMuted());
    s.setHardMute(true);
    REQUIRE(s.take(31 * kMs, out, wait));
    CHECK(out.hardMuted());
    CHECK(txOk(out));
    CHECK(out.data()[rgbOffset(0x11)] == kRgbFullScale); // the lamps stay
    s.enterStandby();
    REQUIRE(s.take(42 * kMs, out, wait));
    CHECK(out.standby());
    CHECK(out.hardMuted());
    CHECK(out.data()[rgbOffset(0x11)] == 0);
    CHECK(txOk(out));
    s.publish(lit); // ignored from now on
    REQUIRE(s.take(300 * kMs, out, wait)); // resent on the heartbeat
    CHECK(out.standby());
    CHECK(out.data()[rgbOffset(0x11)] == 0);
    s.setHardMute(false); // standby keeps it
    REQUIRE(s.take(310 * kMs, out, wait));
    CHECK(out.hardMuted());
}

TEST_CASE("sp16 touch: Down after 4 stable samples, Move, Up after 2 samples outside, in 800 x 480 points")
{
    paneltest::RxFrame f;
    TouchDecoder d;
    deck::hal::TouchEvent e;
    auto [rx, ry] = paneltest::rawTouch(400, 240);
    f.touch(rx, ry);
    f.finish();
    for (int i = 0; i < 3; ++i)
        CHECK_FALSE(d.decode(f.b.data(), i, e));
    REQUIRE(d.decode(f.b.data(), 3, e));
    CHECK(e.kind == deck::hal::TouchEvent::Kind::Down);
    CHECK(e.x == 400);
    CHECK(e.y == 240);
    CHECK(e.timeNs == 3);
    CHECK_FALSE(d.decode(f.b.data(), 4, e)); // no motion
    std::tie(rx, ry) = paneltest::rawTouch(410, 250);
    f.touch(rx, ry);
    f.finish();
    REQUIRE(d.decode(f.b.data(), 5, e));
    CHECK(e.kind == deck::hal::TouchEvent::Kind::Move);
    CHECK(e.x == 410);
    CHECK(e.y == 250);
    f.touch(0, 0);
    f.finish();
    CHECK_FALSE(d.decode(f.b.data(), 6, e));
    REQUIRE(d.decode(f.b.data(), 7, e));
    CHECK(e.kind == deck::hal::TouchEvent::Kind::Up);
    CHECK(e.x == 410);
}

TEST_CASE("sp16 touch: jumps and single glitches never touch")
{
    paneltest::RxFrame f;
    TouchDecoder d;
    deck::hal::TouchEvent e;
    int k = 0;
    for (int i = 0; i < 12; ++i) // every sample far from the last: never stable
    {
        f.touch(i % 2 ? 200 : 800, 500);
        f.finish();
        CHECK_FALSE(d.decode(f.b.data(), k++, e));
    }
    f.touch(500, 500); // three stable samples, then a lift
    f.finish();
    for (int i = 0; i < 3; ++i)
        CHECK_FALSE(d.decode(f.b.data(), k++, e));
    f.touch(0, 0);
    f.finish();
    CHECK_FALSE(d.decode(f.b.data(), k++, e));
    CHECK_FALSE(d.down());
}

TEST_CASE("sp16 touch: the factory map matches v1's, setCalibration's affine map replaces it")
{
    const auto c = factoryTouchCalibration();
    int x = 0, y = 0;
    touchToScreen(c, 940, 87, x, y);
    CHECK((x == 40 && y == 29));
    touchToScreen(c, 72, 866, x, y);
    CHECK((x == 760 && y == 434));
    touchToScreen(c, 1023, 1023, x, y);
    CHECK((x >= 0 && x < 800 && y >= 0 && y < 480)); // lint-ok: screen size, not a count

    // Three calibration targets → the affine map; it reproduces them and is used by the decoder.
    const int screen[3][2] = {{100, 100}, {700, 100}, {400, 400}};
    int raw[3][2];
    for (int i = 0; i < 3; ++i)
    {
        auto [rx, ry] = paneltest::rawTouch(screen[i][0] + 5, screen[i][1] - 3); // a slightly shifted panel
        raw[i][0] = rx;
        raw[i][1] = ry;
    }
    deck::hal::TouchCalibration solved;
    REQUIRE(solveTouchCalibration(raw, screen, solved));
    for (int i = 0; i < 3; ++i)
    {
        touchToScreen(solved, raw[i][0], raw[i][1], x, y);
        CHECK(std::abs(x - screen[i][0]) <= 1);
        CHECK(std::abs(y - screen[i][1]) <= 1);
    }
    const int line[3][2] = {{0, 0}, {1, 1}, {2, 2}};
    CHECK_FALSE(solveTouchCalibration(line, screen, solved));

    TouchDecoder d;
    deck::hal::TouchCalibration shift;
    shift.c = 10; // identity + 10 px right
    d.setCalibration(shift);
    paneltest::RxFrame f;
    f.touch(300, 200);
    f.finish();
    deck::hal::TouchEvent e;
    for (int i = 0; i < 3; ++i)
        CHECK_FALSE(d.decode(f.b.data(), i, e));
    REQUIRE(d.decode(f.b.data(), 3, e));
    CHECK(e.x == 310);
    CHECK(e.y == 200);
}

TEST_CASE("sp16 strip: contact, moves and release from the 4-byte CDC frames")
{
    auto frame = [](int position, bool contact) {
        const unsigned word = static_cast<unsigned>(position) | (contact ? 0x8000u : 0u);
        return std::array<std::uint8_t, 4> {static_cast<std::uint8_t>(0x7f - (word & 0xff)),
                                            static_cast<std::uint8_t>(word >> 8), 0, 0};
    };
    for (int p : {0, 1, 64, 127})
    {
        const auto f = frame(p, true);
        const auto s = decodeStripFrame(f.data());
        CHECK(s.position == p);
        CHECK(s.contact);
    }
    StripDecoder d;
    deck::hal::StripEvent e;
    CHECK_FALSE(d.decode(frame(10, false).data(), 0, e));
    REQUIRE(d.decode(frame(10, true).data(), 1, e));
    CHECK((e.contact && e.position == 10 && e.timeNs == 1));
    CHECK_FALSE(d.decode(frame(10, true).data(), 2, e));
    REQUIRE(d.decode(frame(90, true).data(), 3, e));
    CHECK((e.contact && e.position == 90));
    // A lift is held kReleaseHoldNs: a contact back in time goes on (same place: no event)...
    CHECK_FALSE(d.decode(frame(0, false).data(), 4, e));
    CHECK(d.pendingNs(4) == StripDecoder::kReleaseHoldNs);
    CHECK_FALSE(d.decode(frame(90, true).data(), 5, e));
    CHECK(d.pendingNs(5) == -1);
    // ...else the release comes when it is due, timed at the lift.
    CHECK_FALSE(d.decode(frame(0, false).data(), 10, e));
    CHECK_FALSE(d.expire(10 + StripDecoder::kReleaseHoldNs - 1, e));
    REQUIRE(d.expire(10 + StripDecoder::kReleaseHoldNs, e));
    CHECK((! e.contact && e.position == 90 && e.timeNs == 10));
    CHECK_FALSE(d.expire(10 + 2 * StripDecoder::kReleaseHoldNs, e));
    CHECK_FALSE(d.decode(frame(0, false).data(), 20 + StripDecoder::kReleaseHoldNs, e));
}

TEST_CASE("sp16 touch: while down, a lone spike never moves the point and jitter under the deadband is quiet")
{
    paneltest::RxFrame f;
    TouchDecoder d;
    deck::hal::TouchEvent e;
    std::int64_t k = 0;
    const auto at = [&](int x, int y)
    {
        auto [rx, ry] = paneltest::rawTouch(x, y);
        f.touch(rx, ry);
        f.finish();
        return d.decode(f.b.data(), k++, e);
    };
    for (int i = 0; i < 3; ++i)
        CHECK_FALSE(at(400, 240));
    REQUIRE(at(400, 240));
    CHECK(e.kind == deck::hal::TouchEvent::Kind::Down);
    CHECK_FALSE(at(401, 241)); // 1 px of jitter
    CHECK_FALSE(at(700, 100)); // a spike far away...
    CHECK_FALSE(at(400, 240)); // ...and back: it never moved
    REQUIRE(at(420, 240));      // a real move
    CHECK(e.kind == deck::hal::TouchEvent::Kind::Move);
    CHECK(e.x == 420);
    CHECK_FALSE(at(700, 400)); // a jump the next sample confirms: moved then
    REQUIRE(at(700, 400));
    CHECK(e.x == 700);
}
