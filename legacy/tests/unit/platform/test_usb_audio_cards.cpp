// The USB audio interface listing (platform/common/audio/AlsaCards.h: /proc/asound/cards, cardN/usbid, cardN/stream0)
// and the sample formats of its PCMs (PcmFormat.h; technical review §1: S24_LE ≠ S32_LE).
#if defined(__linux__)
#include "platform/common/audio/AlsaCards.h"
#include "platform/common/audio/PcmFormat.h"

#include <catch2/catch_approx.hpp>
#include <catch2/catch_test_macros.hpp>

#include <cstdint>
#include <map>
#include <string>

using namespace platform::common;

namespace
{
// /proc/asound/cards of the SP-16 with a Focusrite Scarlett 8i6 behind a hub, plus a second interface.
const std::string kCards = " 0 [ak4458audio    ]: ak4458-audio - ak4458-audio\n"
                           "                      ak4458-audio\n"
                           " 1 [ak4452audio    ]: ak4452-audio - ak4452-audio\n"
                           "                      ak4452-audio\n"
                           " 2 [USB            ]: USB-Audio - Scarlett 8i6 USB\n"
                           "                      Focusrite Scarlett 8i6 USB at usb-fsl-ehci.0-1.1, high speed\n"
                           " 3 [gmidi          ]: PIONEER DJ TSP-1g_midi - g_midi\n"
                           "                      PIONEER DJ TSP-16 MIDI\n"
                           " 4 [USB_1          ]: USB-Audio - USB Audio CODEC\n"
                           "                      Burr-Brown from TI USB Audio CODEC at usb-fsl-ehci.0-1.3, full speed\n";

// stream0 as snd-usb-audio prints it (kernel 3.0 layout).
const std::string kScarlettStream = "Focusrite Scarlett 8i6 USB at usb-fsl-ehci.0-1.1, high speed : USB Audio\n"
                                    "\n"
                                    "Playback:\n"
                                    "  Status: Stop\n"
                                    "  Interface 1\n"
                                    "    Altset 1\n"
                                    "    Format: S32_LE\n"
                                    "    Channels: 6\n"
                                    "    Endpoint: 1 OUT (ASYNC)\n"
                                    "    Rates: 44100, 48000, 88200, 96000, 176400, 192000\n"
                                    "\n"
                                    "Capture:\n"
                                    "  Status: Stop\n"
                                    "  Interface 2\n"
                                    "    Altset 1\n"
                                    "    Format: S32_LE\n"
                                    "    Channels: 10\n"
                                    "    Endpoint: 2 IN (ASYNC)\n"
                                    "    Rates: 44100, 48000, 88200, 96000, 176400, 192000\n";
const std::string kCodecStream = "Burr-Brown from TI USB Audio CODEC at usb-fsl-ehci.0-1.3, full speed : USB Audio\n"
                                 "\n"
                                 "Playback:\n"
                                 "  Interface 2\n"
                                 "    Altset 1\n"
                                 "    Format: S16_LE\n"
                                 "    Channels: 2\n"
                                 "    Rates: 32000, 48000\n"
                                 "\n"
                                 "Capture:\n"
                                 "  Interface 3\n"
                                 "    Altset 1\n"
                                 "    Format: S16_LE\n"
                                 "    Channels: 1\n"
                                 "    Rates: 8000 - 48000 (continuous)\n"
                                 "    Altset 2\n"
                                 "    Format: S16_LE\n"
                                 "    Channels: 2\n"
                                 "    Rates: 8000 - 48000 (continuous)\n";
} // namespace

TEST_CASE("usb.audio: the card listing keeps each card's long name and USB path", "[platform][usb-audio]")
{
    const auto cards = parseAlsaCards(kCards);
    REQUIRE(cards.size() == 5);
    CHECK(cards[2].id == "USB");
    CHECK(cards[2].name == "Scarlett 8i6 USB");
    CHECK(cards[2].usbPath() == "usb-fsl-ehci.0-1.1");
    CHECK(cards[0].usbPath().empty());
    CHECK_FALSE(cards[3].usbAudio()); // the unit's own USB MIDI gadget is not an audio interface
    CHECK(cards[4].id == "USB_1");
}

TEST_CASE("usb.audio: stream0 gives the channel counts and rates of each direction", "[platform][usb-audio]")
{
    const auto s = parseUsbStream(kScarlettStream);
    CHECK(s.playback.channels == 6);
    CHECK(s.capture.channels == 10);
    CHECK(s.playback.has(44100));
    CHECK_FALSE(s.playback.has(32000));
    CHECK(s.playback.formats == std::vector<std::string> {"S32_LE"});

    const auto c = parseUsbStream(kCodecStream);
    CHECK(c.capture.channels == 2); // the widest altsetting
    CHECK(c.capture.continuous);
    CHECK(c.capture.has(44100));
    CHECK_FALSE(c.playback.has(44100)); // 32 / 48 kHz only: usable in HYBRID only (plan D1)
    CHECK(parseUsbStream("").playback.channels == 0);
}

TEST_CASE("usb.audio: the interfaces of the listing, identified by name + usbid", "[platform][usb-audio]")
{
    const std::map<std::string, std::string> files = {
        {"/proc/asound/card2/usbid", "1235:8213\n"},    {"/proc/asound/card2/stream0", kScarlettStream},
        {"/proc/asound/card4/usbid", "08bb:2902\n"},    {"/proc/asound/card4/stream0", kCodecStream}};
    const auto read = [&](const std::string& path) {
        const auto it = files.find(path);
        return it == files.end() ? std::string() : it->second;
    };
    const auto list = listUsbAudioInterfaces(kCards, read);
    REQUIRE(list.size() == 2);
    CHECK(list[0].name == "Scarlett 8i6 USB");
    CHECK(list[0].pcm() == "hw:USB,0");
    CHECK(list[0].usbid == "1235:8213");
    CHECK(list[0].inputs == 10);
    CHECK(list[0].outputs == 6);
    CHECK(list[0].rate44k);
    CHECK(list[0].key() == "Scarlett 8i6 USB|1235:8213");
    CHECK(list[1].pcm() == "hw:USB_1,0");
    CHECK_FALSE(list[1].rate44k);

    CHECK(matchUsbAudioInterface(list, "Scarlett 8i6 USB|1235:8213") == 0);
    CHECK(matchUsbAudioInterface(list, "Scarlett 8i6 USB|1235:8214") == -1); // another model of the same name
    CHECK(matchUsbAudioInterface(list, "USB Audio CODEC|08bb:2902", "usb-fsl-ehci.0-1.2") == 1); // another hub port
    auto twins = list;
    twins[1] = twins[0];
    twins[1].id = "USB_1";
    twins[1].path = "usb-fsl-ehci.0-1.3";
    CHECK(matchUsbAudioInterface(twins, twins[0].key(), "usb-fsl-ehci.0-1.3") == 1); // the path breaks the tie
    CHECK(matchUsbAudioInterface(twins, twins[0].key()) == 0);
}

TEST_CASE("usb.audio: S24_LE and S32_LE are read as what they are", "[platform][usb-audio][format]")
{
    // Half scale in each container.
    const std::int32_t s24 = 0x00400000;      // 2^22 in the low three bytes
    const std::int32_t s32 = 0x40000000;      // 2^30, MSB-aligned
    CHECK(fromS24(s24) == Catch::Approx(0.5f));
    CHECK(fromS32(s32) == Catch::Approx(0.5f));
    CHECK(fromS32(s24) == Catch::Approx(0.5f / 256.0f)); // the −48 dB mistake the review warns about
    // The S24 padding byte is ignored, the sign comes from bit 23.
    CHECK(fromS24(static_cast<std::int32_t>(0xFFC00000u)) == Catch::Approx(-0.5f));
    CHECK(fromS24(static_cast<std::int32_t>(0x00C00000u)) == Catch::Approx(-0.5f));
    CHECK(fromS24(static_cast<std::int32_t>(0x7F400000u)) == Catch::Approx(0.5f));
    CHECK(fromS24(toS24(-0.25f)) == Catch::Approx(-0.25f).margin(1e-6));
    CHECK(fromS32(toS32(0.75f)) == Catch::Approx(0.75f).margin(1e-6));
    CHECK(fromS32(toS32(1.5f)) <= 1.0f); // saturates

    // Channels 3 … 5 of a 6-channel S32 period → planar.
    std::int32_t raw[4 * 6];
    for (int f = 0; f < 4; ++f)
        for (int c = 0; c < 6; ++c)
            raw[f * 6 + c] = toS32(static_cast<float>(c) / 10.0f + static_cast<float>(f) / 100.0f);
    float a[4], b[4], c[4];
    float* dst[3] = {a, b, c};
    deinterleave(raw, PcmFormat::S32, 6, 3, 3, dst, 4);
    CHECK(a[0] == Catch::Approx(0.3f).margin(1e-6));
    CHECK(c[3] == Catch::Approx(0.53f).margin(1e-6));
    std::int16_t raw16[2 * 2] = {16384, -16384, 8192, -8192};
    float l[2], r[2];
    float* d16[2] = {l, r};
    deinterleave(raw16, PcmFormat::S16, 2, 0, 2, d16, 2);
    CHECK(l[0] == Catch::Approx(0.5f));
    CHECK(r[1] == Catch::Approx(-0.25f));
}
#endif
