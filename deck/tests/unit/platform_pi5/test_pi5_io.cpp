// The Raspberry Pi 5's device-independent pieces (platforms/pi5): KMS mode choice, the evdev decoder and key table,
// the GPIO button specs, the core map, DIN MIDI on a serial line (a pseudo-terminal stands in for the UART).
#include "deck/boards/sp16/Controls.h"
#include "deck/boards/sp16/keyboard/KeyMap.h"
#include "deck/platforms/pi5/boards/Pi5Board.h"
#include "deck/platforms/pi5/display/KmsModes.h"
#include "deck/platforms/shared/linux/input/Evdev.h"
#include "deck/platforms/pi5/io/GpioButtons.h"
#include "deck/platforms/pi5/io/UartMidi.h"

#include <catch_amalgamated.hpp>

#include <fcntl.h>
#include <stdlib.h>
#include <unistd.h>

#include <array>
#include <vector>

using namespace deck::platform::pi5;
using namespace deck::platform::shared::linux_input;
namespace hal = deck::hal;

namespace
{
input_event ev(int type, int code, int value)
{
    input_event e {};
    e.type = static_cast<std::uint16_t>(type);
    e.code = static_cast<std::uint16_t>(code);
    e.value = value;
    return e;
}
} // namespace

TEST_CASE("pi5 kms: the mode asked for, else the preferred one, else the first")
{
    const std::array<KmsMode, 4> modes {{{1920, 1080, 60, true}, {1280, 720, 50, false}, {1280, 720, 60, false},
                                         {720, 1280, 60, false}}};
    CHECK(chooseKmsMode(modes, 1280, 720) == 2); // the fastest of the size asked for
    CHECK(chooseKmsMode(modes, 800, 480) == 0);  // not offered: the preferred one
    CHECK(chooseKmsMode(modes, 0, 0) == 0);
    const std::array<KmsMode, 2> none {{{1024, 600, 60, false}, {800, 480, 60, false}}};
    CHECK(chooseKmsMode(none, 0, 0) == 0);
    CHECK(chooseKmsMode(std::span<const KmsMode> {}, 0, 0) == -1);
}

TEST_CASE("pi5 evdev: multi-touch slots become Down, Move and Up in screen points")
{
    EvdevDecoder d;
    d.setAxes({0, 4095}, {0, 4095}, 800, 480);
    std::vector<hal::TouchEvent> t;
    d.feed(ev(EV_ABS, ABS_MT_SLOT, 0), 1, t);
    d.feed(ev(EV_ABS, ABS_MT_TRACKING_ID, 7), 1, t);
    d.feed(ev(EV_ABS, ABS_MT_POSITION_X, 4095), 1, t);
    d.feed(ev(EV_ABS, ABS_MT_POSITION_Y, 0), 1, t);
    REQUIRE(t.empty()); // published at SYN_REPORT
    d.feed(ev(EV_SYN, SYN_REPORT, 0), 1, t);
    REQUIRE(t.size() == 1);
    CHECK(t[0].kind == hal::TouchEvent::Kind::Down);
    CHECK(t[0].x == 799);
    CHECK(t[0].y == 0);
    CHECK(t[0].finger == 0);
    // A second finger in slot 1, the first one moves.
    d.feed(ev(EV_ABS, ABS_MT_SLOT, 1), 2, t);
    d.feed(ev(EV_ABS, ABS_MT_TRACKING_ID, 8), 2, t);
    d.feed(ev(EV_ABS, ABS_MT_POSITION_X, 0), 2, t);
    d.feed(ev(EV_ABS, ABS_MT_POSITION_Y, 4095), 2, t);
    d.feed(ev(EV_ABS, ABS_MT_SLOT, 0), 2, t);
    d.feed(ev(EV_ABS, ABS_MT_POSITION_X, 2048), 2, t);
    d.feed(ev(EV_SYN, SYN_REPORT, 0), 2, t);
    REQUIRE(t.size() == 3);
    CHECK(t[1].kind == hal::TouchEvent::Kind::Move);
    CHECK(t[1].finger == 0);
    CHECK(t[1].x == 399);
    CHECK(t[2].kind == hal::TouchEvent::Kind::Down);
    CHECK(t[2].finger == 1);
    CHECK(t[2].y == 479);
    // Lifting the first finger.
    d.feed(ev(EV_ABS, ABS_MT_TRACKING_ID, -1), 3, t);
    d.feed(ev(EV_SYN, SYN_REPORT, 0), 3, t);
    REQUIRE(t.size() == 4);
    CHECK(t[3].kind == hal::TouchEvent::Kind::Up);
    CHECK(t[3].finger == 0);
}

TEST_CASE("pi5 evdev: a single-touch device (BTN_TOUCH, ABS_X/Y)")
{
    EvdevDecoder d;
    d.setAxes({100, 900}, {100, 500}, 800, 480);
    std::vector<hal::TouchEvent> t;
    d.feed(ev(EV_KEY, BTN_TOUCH, 1), 1, t);
    d.feed(ev(EV_ABS, ABS_X, 100), 1, t);
    d.feed(ev(EV_ABS, ABS_Y, 500), 1, t);
    d.feed(ev(EV_SYN, SYN_REPORT, 0), 1, t);
    d.feed(ev(EV_KEY, BTN_TOUCH, 0), 2, t);
    d.feed(ev(EV_SYN, SYN_REPORT, 0), 2, t);
    REQUIRE(t.size() == 2);
    CHECK(t[0].kind == hal::TouchEvent::Kind::Down);
    CHECK(t[0].x == 0);
    CHECK(t[0].y == 479);
    CHECK(t[1].kind == hal::TouchEvent::Kind::Up);
}

TEST_CASE("pi5 evdev: keys map to the keyboard map's codes, modifiers to its bits")
{
    using namespace deck::sp16::keyboard;
    CHECK(evdevKeyCode(KEY_Z) == 'z');
    CHECK(evdevKeyCode(KEY_A) == 'a');
    CHECK(evdevKeyCode(KEY_Q) == 'q');
    CHECK(evdevKeyCode(KEY_1) == '1');
    CHECK(evdevKeyCode(KEY_0) == '0');
    CHECK(evdevKeyCode(KEY_F1) == kKeyF1);
    CHECK(evdevKeyCode(KEY_F12) == kKeyF1 + 11);
    CHECK(evdevKeyCode(KEY_LEFT) == kKeyLeft);
    CHECK(evdevKeyCode(KEY_ENTER) == kKeyReturn);
    CHECK(evdevKeyCode(KEY_SPACE) == ' ');
    CHECK(evdevKeyCode(KEY_SEMICOLON) == ';');
    CHECK(evdevKeyCode(KEY_POWER) == 0);
    CHECK(evdevModifier(KEY_RIGHTSHIFT) == kModShift);
    CHECK(evdevModifier(KEY_LEFTMETA) == kModCmd);
    CHECK(evdevModifier(KEY_A) == 0u);
}

TEST_CASE("pi5 gpio: button specs name a chip, a line and an SP-16 control")
{
    std::string bad;
    const auto s = parseGpioButtons("gpiochip0:17:play, /dev/gpiochip4:27:pad.1:high,gpiochip0:x:stop,gpiochip0:5:nope,"
                                    "gpiochip0:6",
                                    bad);
    REQUIRE(s.size() == 2);
    CHECK(s[0].chip == "/dev/gpiochip0");
    CHECK(s[0].line == 17u);
    CHECK(s[0].control == deck::sp16::Control::Play);
    CHECK_FALSE(s[0].activeHigh);
    CHECK(s[1].chip == "/dev/gpiochip4");
    CHECK(s[1].control == deck::sp16::pad(1));
    CHECK(s[1].activeHigh);
    CHECK(bad == "gpiochip0:x:stop, gpiochip0:5:nope, gpiochip0:6");
    GpioButtons none;
    std::string note;
    CHECK_FALSE(none.open({{"/dev/no-such-gpiochip", 1, deck::sp16::Control::Play, false}}, note));
    CHECK(note.find("/dev/no-such-gpiochip") != std::string::npos);
    CHECK(none.empty());
}

TEST_CASE("pi5 board: audio on core 3, its DSP helper on core 1, MIDI on core 2")
{
    using deck::base::threads::Role;
    const auto m = pi5ThreadMap();
    CHECK(m[Role::Audio].cores == 0b1000);
    CHECK(m[Role::Dsp].cores == 0b0010);
    CHECK(m[Role::MidiIn].cores == 0b0100);
    CHECK(m[Role::Ui].cores == 0b0001);
    CHECK(m[Role::Audio].realtime);
    CHECK(kPi5Board.hasOutput(static_cast<int>(deck::sp16::OutputPort::Main)));
    CHECK_FALSE(kPi5Board.analogLoop);
}

TEST_CASE("pi5 uart midi: 31,250 baud raw on a serial line, bytes both ways; a file is refused")
{
    CHECK_FALSE(openUartMidi("/dev/null").ok());
    CHECK_FALSE(openUartMidi("/dev/no-such-uart").ok());
    const int master = ::posix_openpt(O_RDWR | O_NOCTTY);
    if (master < 0 || ::grantpt(master) != 0 || ::unlockpt(master) != 0)
        SKIP("no pseudo-terminal");
    const std::string slave = ::ptsname(master);
    auto port = openUartMidi(slave);
    if (! port)
    {
        ::close(master);
        SKIP("the pseudo-terminal refuses a custom rate: " + port.error().detail);
    }
    auto& p = *port.value();
    CHECK(p.info().id == "uart:" + slave);
    CHECK(p.info().kind == hal::MidiPortKind::DinUart);
    CHECK(p.info().bytesPerSecond == 3125);
    const std::uint8_t note[] = {0x90, 60, 100};
    CHECK(p.write(note) == 3);
    std::uint8_t got[8] {};
    ssize_t n = 0;
    for (int i = 0; i < 100 && n <= 0; ++i, ::usleep(1000))
        n = ::read(master, got, sizeof got);
    REQUIRE(n == 3);
    CHECK(got[0] == 0x90);
    const std::uint8_t back[] = {0x80, 60, 0};
    CHECK(::write(master, back, sizeof back) == 3);
    std::int64_t t = 0;
    int r = 0;
    for (int i = 0; i < 100 && r <= 0; ++i, ::usleep(1000))
        r = p.read(got, t);
    CHECK(r == 3);
    CHECK(got[0] == 0x80);
    CHECK(t > 0);
    ::close(master);
}

TEST_CASE("usb boot keyboard: reports become presses and releases (modifiers, keys, rollover), HID usages evdev keys")
{
    CHECK(hidUsageKey(0x04) == KEY_A);
    CHECK(hidUsageKey(0x1D) == KEY_Z);
    CHECK(hidUsageKey(0x1E) == KEY_1);
    CHECK(hidUsageKey(0x27) == KEY_0);
    CHECK(hidUsageKey(0x2C) == KEY_SPACE);
    CHECK(hidUsageKey(0x3A) == KEY_F1);
    CHECK(hidUsageKey(0x45) == KEY_F12);
    CHECK(hidUsageKey(0x52) == KEY_UP);
    CHECK(hidUsageKey(0x51) == KEY_DOWN);
    CHECK(hidUsageKey(0x99) == 0);

    std::vector<KeyChange> out;
    const std::uint8_t none[8] {};
    const std::uint8_t z[8] {0, 0, 0x1D}; // Z (pad 1)
    decodeBootReport(none, z, out);
    REQUIRE(out.size() == 1);
    CHECK(out[0].code == KEY_Z);
    CHECK(out[0].down);
    // Left Ctrl + Z added to Z held: only Ctrl is new.
    out.clear();
    const std::uint8_t ctrlZ[8] {0x01, 0, 0x1D};
    decodeBootReport(z, ctrlZ, out);
    REQUIRE(out.size() == 1);
    CHECK(out[0].code == KEY_LEFTCTRL);
    CHECK(out[0].down);
    // Both let go: releases (the modifier first).
    out.clear();
    decodeBootReport(ctrlZ, none, out);
    REQUIRE(out.size() == 2);
    CHECK(out[0].code == KEY_LEFTCTRL);
    CHECK_FALSE(out[0].down);
    CHECK(out[1].code == KEY_Z);
    CHECK_FALSE(out[1].down);
    // Two keys, one released, another pressed in the same report: release before press.
    out.clear();
    const std::uint8_t xc[8] {0, 0, 0x1B, 0x06}; // X, C
    const std::uint8_t cv[8] {0, 0, 0x06, 0x19}; // C, V
    decodeBootReport(xc, cv, out);
    REQUIRE(out.size() == 2);
    CHECK(out[0].code == KEY_X);
    CHECK_FALSE(out[0].down);
    CHECK(out[1].code == KEY_V);
    CHECK(out[1].down);
    // Too many keys (ErrorRollOver): nothing changes.
    out.clear();
    const std::uint8_t rollover[8] {0, 0, 1, 1, 1, 1, 1, 1};
    decodeBootReport(cv, rollover, out);
    CHECK(out.empty());
}
