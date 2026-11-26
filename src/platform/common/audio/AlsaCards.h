// The sound cards the kernel lists in /proc/asound/cards, and the pick of an external USB audio interface among them
// (setting audio_interface=external, UTILITY › AUDIO DEVICE › AUDIO INTERFACE).
//
//   " 2 [USB            ]: USB-Audio - Scarlett 8i6 USB"
//   "                      Focusrite Scarlett 8i6 USB at usb-fsl-ehci.0-1.1, high speed"
//
// A card is addressed by its id (the bracketed name), never by its number: the number depends on the order the cards
// came up in (the same Scarlett was card 4 straight on the unit and card 2 behind a hub), the id does not.
#pragma once

#include <string>
#include <string_view>
#include <vector>

namespace platform::common
{
struct AlsaCard
{
    int index = -1;
    std::string id;     // "USB"
    std::string driver; // "USB-Audio"
    std::string name;   // "Scarlett 8i6 USB"
    bool usbAudio() const noexcept { return driver == "USB-Audio"; } // snd-usb-audio's class-compliant devices
};

// The cards of a /proc/asound/cards text, in listing order (continuation lines are skipped).
std::vector<AlsaCard> parseAlsaCards(std::string_view procAsoundCards);

// The first USB audio card of the listing, as an ALSA PCM name ("hw:USB,0"); empty when there is none.
std::string findUsbAudioDevice(std::string_view procAsoundCards, std::string* cardName = nullptr);

// The same on this machine's /proc/asound/cards; empty when it cannot be read.
std::string findUsbAudioDevice(std::string* cardName = nullptr);
} // namespace platform::common
