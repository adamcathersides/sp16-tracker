// midi/Merge (Appendix A.2 routing, the v2 merge filter).
#include "midi/Merge.h"

#include <catch_amalgamated.hpp>

#include <string>

namespace
{
constexpr int kDin = 0, kUsb = 1;
constexpr std::uint32_t bit(int p) { return 1u << p; }
} // namespace

TEST_CASE("merge: DIN OUT carries the unit only")
{
    const auto r = midi::route(midi::DinOutMode::Out, midi::UsbOutMode::Out, kDin, kUsb, true);
    CHECK(r.unitOut == (bit(kDin) | bit(kUsb)));
    CHECK(r.from[kDin] == 0);
    CHECK(r.from[kUsb] == 0);
    CHECK(r.thru == 0);
    CHECK_FALSE(r.hardwareThru);
}

TEST_CASE("merge: DIN OUT + MIDI IN merges the DIN input into the unit's output")
{
    const auto r = midi::route(midi::DinOutMode::OutMidiIn, midi::UsbOutMode::Out, kDin, kUsb, true);
    CHECK((r.unitOut & bit(kDin)) != 0);
    CHECK(r.from[kDin] == bit(kDin));
    CHECK(r.thru == 0);
}

TEST_CASE("merge: DIN OUT + USB IN merges the USB input")
{
    const auto r = midi::route(midi::DinOutMode::OutUsbIn, midi::UsbOutMode::Out, kDin, kUsb, true);
    CHECK((r.unitOut & bit(kDin)) != 0);
    CHECK(r.from[kDin] == bit(kUsb));
}

TEST_CASE("merge: DIN THRU (MIDI IN) is the DIN input only, in hardware where the socket has it")
{
    auto r = midi::route(midi::DinOutMode::ThruMidiIn, midi::UsbOutMode::Out, kDin, kUsb, true);
    CHECK((r.unitOut & bit(kDin)) == 0);
    CHECK((r.thru & bit(kDin)) != 0);
    CHECK(r.hardwareThru);
    CHECK(r.from[kDin] == 0); // the socket passes it, no software copy
    r = midi::route(midi::DinOutMode::ThruMidiIn, midi::UsbOutMode::Out, kDin, kUsb, false);
    CHECK_FALSE(r.hardwareThru);
    CHECK(r.from[kDin] == bit(kDin)); // the desktop: software thru
}

TEST_CASE("merge: DIN THRU (USB IN) is the USB input only, in software")
{
    const auto r = midi::route(midi::DinOutMode::ThruUsbIn, midi::UsbOutMode::Out, kDin, kUsb, true);
    CHECK((r.unitOut & bit(kDin)) == 0);
    CHECK((r.thru & bit(kDin)) != 0);
    CHECK_FALSE(r.hardwareThru);
    CHECK(r.from[kDin] == bit(kUsb));
}

TEST_CASE("merge: USB-B OUT and OUT + MIDI IN")
{
    auto r = midi::route(midi::DinOutMode::Out, midi::UsbOutMode::Out, kDin, kUsb, true);
    CHECK((r.unitOut & bit(kUsb)) != 0);
    CHECK(r.from[kUsb] == 0);
    r = midi::route(midi::DinOutMode::Out, midi::UsbOutMode::OutMidiIn, kDin, kUsb, true);
    CHECK((r.unitOut & bit(kUsb)) != 0);
    CHECK(r.from[kUsb] == bit(kDin));
}

TEST_CASE("merge: further ports carry the unit's output; absent DIN / USB ports are ignored")
{
    auto r = midi::route(midi::DinOutMode::ThruMidiIn, midi::UsbOutMode::Out, kDin, kUsb, true, bit(kDin) | bit(4));
    CHECK(r.unitOut == (bit(kUsb) | bit(4))); // the DIN THRU wins over "other outputs"
    r = midi::route(midi::DinOutMode::OutMidiIn, midi::UsbOutMode::OutMidiIn, -1, -1, false, bit(3));
    CHECK(r.unitOut == bit(3));
    for (auto f : r.from)
        CHECK(f == 0);
}

TEST_CASE("merge: incoming clock and transport are filtered while the unit sends its own, FE passes")
{
    midi::OwnOutput own;
    for (std::uint8_t s : {0xF8, 0xFA, 0xFB, 0xFC, 0xF2, 0xFE, 0x90, 0xF0})
        CHECK(midi::mergePasses(s, own));
    own.clock = true;
    CHECK_FALSE(midi::mergePasses(0xF8, own));
    CHECK(midi::mergePasses(0xFA, own));
    own.startStop = true;
    for (std::uint8_t s : {0xFA, 0xFB, 0xFC})
        CHECK_FALSE(midi::mergePasses(s, own));
    CHECK(midi::mergePasses(0xF2, own));
    own.songPosition = true;
    CHECK_FALSE(midi::mergePasses(0xF2, own));
    CHECK(midi::mergePasses(0xFE, own));
    CHECK(midi::mergePasses(0xB0, own));
}
