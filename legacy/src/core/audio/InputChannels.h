// The audio inputs a THRU track (track.inputSource) or the sampler (sampling.source) can take, as one code space
// shared by the parameters, the engine, the project file and the UI (external USB audio interface plan,
// docs/plans/external-audio-interface.md §3.1, §6).
//
//   code  label          engine channels (AudioIO::in)         stored ("native.inputSource", "session.sampling.source")
//   0     LINE IN        0 / 1   the unit's INPUT L/R          "line"
//   1     LINE IN L      0       (mono)                        "line:l"
//   2     LINE IN R      1       (mono)                        "line:r"
//   3     per consumer:  THRU = LINE IN MONO (L+R summed)      "line:mono"
//                        sampling = RESAMPLE (the master)      "resample"
//   4+3j  USB a/b        4+2j / 5+2j  (a = 2j+1, b = 2j+2)     "usb:a-b"
//   5+3j  USB a          4+2j  (mono)                          "usb:a"
//   6+3j  USB b          5+2j  (mono)                          "usb:b"     j = 0 … 15 → USB 1 … 32
//
// AudioIO::in: 0/1 the unit's LINE IN, 2/3 the analog filter's return (never an input choice), 4 … 35 the USB
// interface's capture channels 1 … 32. A channel the running device does not have is a null pointer there: the code
// stays as chosen (a project keeps its routing when the interface is missing) and the input is silent; the UI marks it.
#pragma once

#include <array>
#include <charconv>
#include <cstdint>
#include <optional>
#include <string>
#include <string_view>

namespace core::audio
{
inline constexpr int kInLineL = 0, kInLineR = 1;     // AudioIO::in of the unit's INPUT L / R
inline constexpr int kInReturnL = 2, kInReturnR = 3; // the analog filter's return (AnalogFilterSlot)
inline constexpr int kInUsbFirst = 4;                // AudioIO::in of USB input 1
inline constexpr int kMaxUsbInputs = 32;
inline constexpr int kMaxInputs = kInUsbFirst + kMaxUsbInputs; // 36

inline constexpr int kInputCodeLine = 0, kInputCodeLineL = 1, kInputCodeLineR = 2, kInputCodeSpecial = 3;
inline constexpr int kInputCodeUsbFirst = 4;
inline constexpr int kInputCodeCount = kInputCodeUsbFirst + 3 * (kMaxUsbInputs / 2); // 52
inline constexpr int kInputCodeMax = kInputCodeCount - 1;

// The labels of codes 4 … 51 (the USB part, the same for both consumers).
inline constexpr std::array<std::string_view, kInputCodeCount - kInputCodeUsbFirst> kUsbInputLabels = {
    "USB 1/2",   "USB 1",  "USB 2",  "USB 3/4",   "USB 3",  "USB 4",  "USB 5/6",   "USB 5",  "USB 6",
    "USB 7/8",   "USB 7",  "USB 8",  "USB 9/10",  "USB 9",  "USB 10", "USB 11/12", "USB 11", "USB 12",
    "USB 13/14", "USB 13", "USB 14", "USB 15/16", "USB 15", "USB 16", "USB 17/18", "USB 17", "USB 18",
    "USB 19/20", "USB 19", "USB 20", "USB 21/22", "USB 21", "USB 22", "USB 23/24", "USB 23", "USB 24",
    "USB 25/26", "USB 25", "USB 26", "USB 27/28", "USB 27", "USB 28", "USB 29/30", "USB 29", "USB 30",
    "USB 31/32", "USB 31", "USB 32"};

// The full label list of a consumer: `special` is its code 3 ("LINE IN MONO" for THRU, "RESAMPLE" for sampling).
constexpr std::array<std::string_view, kInputCodeCount> inputLabels(std::string_view special) noexcept
{
    std::array<std::string_view, kInputCodeCount> out {};
    out[0] = "LINE IN";
    out[1] = "LINE IN L";
    out[2] = "LINE IN R";
    out[3] = special;
    for (std::size_t i = 0; i < kUsbInputLabels.size(); ++i)
        out[static_cast<std::size_t>(kInputCodeUsbFirst) + i] = kUsbInputLabels[i];
    return out;
}

// What a code reads. left/right are AudioIO::in indices (equal for a mono choice); special = code 3.
struct InputChoice
{
    int left = kInLineL, right = kInLineR;
    bool special = false; // THRU: sum L+R to mono; sampling: RESAMPLE (left/right unused)
    bool usb = false;
    bool mono = false;    // one channel (left == right), or the summed MONO
    int usbFirst = 0;     // USB channel number 1 … 32 of `left` (0 = not USB)
    int usbLast = 0;      // the highest USB channel number it needs
};

constexpr int clampInputCode(int code) noexcept
{
    return code < 0 ? 0 : (code > kInputCodeMax ? kInputCodeMax : code);
}

constexpr InputChoice decodeInput(int code) noexcept
{
    code = clampInputCode(code);
    InputChoice c;
    switch (code)
    {
        case kInputCodeLine: return c;
        case kInputCodeLineL: c.right = kInLineL; c.mono = true; return c;
        case kInputCodeLineR: c.left = kInLineR; c.mono = true; return c;
        case kInputCodeSpecial: c.special = true; c.mono = true; return c;
        default: break;
    }
    const int u = code - kInputCodeUsbFirst;
    const int pair = u / 3, which = u % 3; // 0 = the pair, 1 = its odd channel, 2 = its even channel
    const int a = 2 * pair + 1;           // USB channel number of the pair's left
    c.usb = true;
    c.mono = which != 0;
    c.usbFirst = which == 2 ? a + 1 : a;
    c.usbLast = which == 1 ? a : a + 1;
    c.left = kInUsbFirst + c.usbFirst - 1;
    c.right = which == 0 ? c.left + 1 : c.left;
    return c;
}

// The code of USB channel `first` (1 … 32): mono, or the stereo pair it starts (first odd). -1 = no such code.
constexpr int usbInputCode(int first, bool stereo) noexcept
{
    if (first < 1 || first > kMaxUsbInputs || (stereo && (first % 2) == 0))
        return -1;
    const int pair = (first - 1) / 2;
    return kInputCodeUsbFirst + 3 * pair + (stereo ? 0 : ((first % 2) == 1 ? 1 : 2));
}

// Whether `code` can be heard with `usbInputs` USB capture channels running and the unit's LINE IN on or off
// (code 3 for sampling = RESAMPLE: always available).
constexpr bool inputAvailable(int code, bool lineIn, int usbInputs, bool specialIsResample = false) noexcept
{
    const auto c = decodeInput(code);
    if (c.special && specialIsResample)
        return true;
    return c.usb ? c.usbLast <= usbInputs : lineIn;
}

// "USE INTERNAL" (plan §6): the unit's input taking the place of a USB choice — a pair → LINE IN, an odd channel →
// LINE IN L, an even one → LINE IN R. Non-USB codes are returned unchanged.
constexpr int internalInputFor(int code) noexcept
{
    const auto c = decodeInput(code);
    if (! c.usb)
        return clampInputCode(code);
    if (! c.mono)
        return kInputCodeLine;
    return (c.usbFirst % 2) == 1 ? kInputCodeLineL : kInputCodeLineR;
}

// The stored form (plan D5): independent of the labels, never rewritten on load.
inline std::string inputCodeText(int code, bool specialIsResample)
{
    const auto c = decodeInput(code);
    switch (clampInputCode(code))
    {
        case kInputCodeLine: return "line";
        case kInputCodeLineL: return "line:l";
        case kInputCodeLineR: return "line:r";
        case kInputCodeSpecial: return specialIsResample ? "resample" : "line:mono";
        default: break;
    }
    return c.mono ? "usb:" + std::to_string(c.usbFirst)
                  : "usb:" + std::to_string(c.usbFirst) + "-" + std::to_string(c.usbLast);
}

inline std::optional<int> parseInputCode(std::string_view text)
{
    if (text == "line")
        return kInputCodeLine;
    if (text == "line:l")
        return kInputCodeLineL;
    if (text == "line:r")
        return kInputCodeLineR;
    if (text == "line:mono" || text == "resample")
        return kInputCodeSpecial;
    if (text.substr(0, 4) != "usb:")
        return std::nullopt;
    text.remove_prefix(4);
    int a = 0, b = 0;
    auto r = std::from_chars(text.data(), text.data() + text.size(), a);
    if (r.ec != std::errc {})
        return std::nullopt;
    if (r.ptr == text.data() + text.size())
    {
        const int code = usbInputCode(a, false);
        return code < 0 ? std::nullopt : std::optional<int>(code);
    }
    if (*r.ptr != '-')
        return std::nullopt;
    const auto r2 = std::from_chars(r.ptr + 1, text.data() + text.size(), b);
    if (r2.ec != std::errc {} || r2.ptr != text.data() + text.size() || b != a + 1)
        return std::nullopt;
    const int code = usbInputCode(a, true);
    return code < 0 ? std::nullopt : std::optional<int>(code);
}
} // namespace core::audio
