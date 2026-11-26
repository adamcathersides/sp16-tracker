// The sound cards the kernel lists in /proc/asound/cards, and what a USB audio interface among them offers
// (UTILITY › AUDIO DEVICE › AUDIO INTERFACE; external USB audio interface plan §3, D3).
//
//   " 2 [USB            ]: USB-Audio - Scarlett 8i6 USB"
//   "                      Focusrite Scarlett 8i6 USB at usb-fsl-ehci.0-1.1, high speed"
//
// A card is addressed by its id (the bracketed name), never by its number: the number depends on the order the cards
// came up in (the same Scarlett was card 4 straight on the unit and card 2 behind a hub), the id does not. The id is
// read again at every open: the kernel names the first USB audio card "USB", the second "USB_1" …
//
// Per USB card, snd-usb-audio also writes /proc/asound/cardN/usbid ("1235:8213"), usbbus ("001/003") and stream0
// (the playback and capture formats, channel counts and rates; kernel 3.0 and later print the same layout).
// An interface is identified by name + usbid (two identical ones are told apart by their USB path only when both are
// connected; technical review §6).
#pragma once

#include "platform/Platform.h"

#include <string>
#include <string_view>
#include <vector>

namespace platform::common
{
struct AlsaCard
{
    int index = -1;
    std::string id;       // "USB"
    std::string driver;   // "USB-Audio"
    std::string name;     // "Scarlett 8i6 USB"
    std::string longName; // "Focusrite Scarlett 8i6 USB at usb-fsl-ehci.0-1.1, high speed"
    bool usbAudio() const noexcept { return driver == "USB-Audio"; } // snd-usb-audio's class-compliant devices
    std::string usbPath() const;                                     // "usb-fsl-ehci.0-1.1" ("" = none)
};

// The cards of a /proc/asound/cards text, in listing order.
std::vector<AlsaCard> parseAlsaCards(std::string_view procAsoundCards);

// One direction of a USB stream (stream0's "Playback:" / "Capture:" block): the most channels any altsetting offers,
// every discrete rate, and whether 44.1 kHz is among them (a "Rates: 8000 - 96000 (continuous)" range counts).
struct UsbStreamInfo
{
    unsigned channels = 0;
    std::vector<unsigned> rates;
    bool continuous = false;
    unsigned minRate = 0, maxRate = 0;
    std::vector<std::string> formats; // "S32_LE", "S24_3LE" …
    bool has(unsigned rate) const noexcept;
};
struct UsbStream
{
    UsbStreamInfo playback, capture;
};
UsbStream parseUsbStream(std::string_view procStream0);

// A USB audio interface as the UI lists it and the platform opens it.
using UsbAudioInterface = platform::AudioInterface;

// The USB audio interfaces of a listing; `readFile(path)` returns a /proc file's text ("" = unreadable).
template <typename ReadFile> std::vector<UsbAudioInterface> listUsbAudioInterfaces(std::string_view cards, ReadFile&& readFile)
{
    std::vector<UsbAudioInterface> out;
    for (const auto& c : parseAlsaCards(cards))
    {
        if (! c.usbAudio())
            continue;
        const std::string dir = "/proc/asound/card" + std::to_string(c.index) + "/";
        UsbAudioInterface u;
        u.card = c.index;
        u.id = c.id;
        u.name = c.name.empty() ? c.id : c.name;
        u.path = c.usbPath();
        std::string usbid = readFile(dir + "usbid");
        while (! usbid.empty() && (usbid.back() == '\n' || usbid.back() == ' '))
            usbid.pop_back();
        u.usbid = usbid;
        const auto stream = parseUsbStream(readFile(dir + "stream0"));
        u.inputs = stream.capture.channels;
        u.outputs = stream.playback.channels;
        u.rate44k = stream.playback.channels == 0 || stream.playback.has(44100);
        out.push_back(std::move(u));
    }
    return out;
}

// The same on this machine's /proc (empty when it cannot be read).
std::vector<UsbAudioInterface> listUsbAudioInterfaces();

// Which interface of `list` a saved key (UsbAudioInterface::key) means: name + usbid, the USB path only when two match
// (`path` = the saved path, may be empty). -1 = not connected.
int matchUsbAudioInterface(const std::vector<UsbAudioInterface>& list, std::string_view key, std::string_view path = {});

// The first USB audio card of the listing, as an ALSA PCM name ("hw:USB,0"); empty when there is none.
std::string findUsbAudioDevice(std::string_view procAsoundCards, std::string* cardName = nullptr);

// The same on this machine's /proc/asound/cards; empty when it cannot be read.
std::string findUsbAudioDevice(std::string* cardName = nullptr);
} // namespace platform::common
