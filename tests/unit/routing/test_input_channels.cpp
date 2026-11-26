// core/audio/InputChannels.h: the input code space shared by THRU SOURCE (track.inputSource), the sampler's SOURCE
// (sampling.source), the engine (AudioIO::in) and the project file (external USB audio interface plan §3.1, §6).
#include "core/audio/InputChannels.h"
#include "core/params/ParamRegistry.h"

#include <catch2/catch_test_macros.hpp>

#include <string>

using namespace core::audio;

TEST_CASE("input.channels: codes 0–3 keep their meaning, USB pairs and channels follow", "[routing][input]")
{
    auto c = decodeInput(kInputCodeLine);
    CHECK((c.left == kInLineL && c.right == kInLineR && ! c.mono && ! c.usb));
    c = decodeInput(kInputCodeLineL);
    CHECK((c.left == kInLineL && c.right == kInLineL && c.mono));
    c = decodeInput(kInputCodeLineR);
    CHECK((c.left == kInLineR && c.right == kInLineR && c.mono));
    CHECK(decodeInput(kInputCodeSpecial).special);

    c = decodeInput(usbInputCode(1, true)); // USB 1/2
    CHECK((c.usb && ! c.mono && c.left == kInUsbFirst && c.right == kInUsbFirst + 1 && c.usbLast == 2));
    c = decodeInput(usbInputCode(4, false)); // USB 4
    CHECK((c.usb && c.mono && c.left == kInUsbFirst + 3 && c.right == c.left && c.usbFirst == 4 && c.usbLast == 4));
    c = decodeInput(kInputCodeMax); // USB 32
    CHECK((c.usbFirst == 32 && c.left == kMaxInputs - 1));
    CHECK(usbInputCode(2, true) == -1); // a stereo pair starts on an odd channel
    CHECK(usbInputCode(33, false) == -1);
    CHECK(usbInputCode(0, false) == -1);
    CHECK(decodeInput(999).usbFirst == 32); // clamped

    const auto thru = inputLabels("LINE IN MONO");
    const auto smp = inputLabels("RESAMPLE");
    CHECK(thru[3] == "LINE IN MONO");
    CHECK(smp[3] == "RESAMPLE");
    for (int code = kInputCodeUsbFirst; code < kInputCodeCount; ++code)
    {
        const auto d = decodeInput(code);
        const std::string want = d.mono ? "USB " + std::to_string(d.usbFirst)
                                        : "USB " + std::to_string(d.usbFirst) + "/" + std::to_string(d.usbLast);
        INFO(code);
        CHECK(thru[static_cast<std::size_t>(code)] == want);
    }
}

TEST_CASE("input.channels: the stored form round-trips every code and refuses the rest", "[routing][input]")
{
    for (int code = 0; code < kInputCodeCount; ++code)
        for (const bool resample : {false, true})
        {
            const auto text = inputCodeText(code, resample);
            INFO(text);
            REQUIRE(parseInputCode(text) == code);
        }
    CHECK(inputCodeText(usbInputCode(3, true), false) == "usb:3-4");
    CHECK(inputCodeText(usbInputCode(10, false), false) == "usb:10");
    CHECK(inputCodeText(kInputCodeSpecial, true) == "resample");
    CHECK(inputCodeText(kInputCodeSpecial, false) == "line:mono");
    for (const char* bad : {"", "usb:", "usb:2-3", "usb:3-5", "usb:33", "usb:0", "usb:1-", "usb:x", "line:x", "USB 3/4"})
    {
        INFO(bad);
        CHECK_FALSE(parseInputCode(bad).has_value());
    }
}

TEST_CASE("input.channels: availability and USE INTERNAL", "[routing][input]")
{
    const int usb910 = usbInputCode(9, true);
    CHECK(inputAvailable(usb910, false, 10));
    CHECK_FALSE(inputAvailable(usb910, true, 8)); // an 8-input interface has no USB 9/10
    CHECK_FALSE(inputAvailable(kInputCodeLine, false, 10)); // USB only: no LINE IN
    CHECK(inputAvailable(kInputCodeLine, true, 0));
    CHECK(inputAvailable(kInputCodeSpecial, false, 0, true)); // RESAMPLE needs no input
    CHECK_FALSE(inputAvailable(kInputCodeSpecial, false, 0, false));

    CHECK(internalInputFor(usbInputCode(5, true)) == kInputCodeLine);
    CHECK(internalInputFor(usbInputCode(5, false)) == kInputCodeLineL);
    CHECK(internalInputFor(usbInputCode(6, false)) == kInputCodeLineR);
    CHECK(internalInputFor(kInputCodeLineR) == kInputCodeLineR);
}

TEST_CASE("input.channels: THRU SOURCE and the sampler's SOURCE list every code", "[routing][input][params]")
{
    for (const char* id : {"track.inputSource", "sampling.source"})
    {
        const auto* found = core::builtinParams().find(id);
        REQUIRE(found != nullptr);
        const auto& spec = *found;
        INFO(id);
        CHECK(spec.maxValue == static_cast<float>(kInputCodeMax));
        CHECK(spec.enumLabels.size() == static_cast<std::size_t>(kInputCodeCount));
        CHECK(spec.enumLabels[0] == "LINE IN");
    }
}
