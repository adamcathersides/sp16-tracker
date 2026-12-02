// The unit's panel link wire map as compiled tables (ported from v1 platform/sp16/panel/PanelRoles.h): button roles,
// encoder counters, analog words, pads, LCD touch, lamp channels. Source: the sp16-emulator's documentation
// (emulator/panel_map.py E1–E11 and its 1.60 profile), never firmware code.
//
// RX frame (128 bytes every 3 ms from the M2 MCU on /dev/subucom_spi0.1), CRC-16/X-25 over bytes 0…123 at 124/125
// (little-endian):
//   0          header 0x01
//   1…5        button bits (kButtons); 5.4 = the POWER/STANDBY key (active-low on the hardware)
//   0x06…      16 pad pressure words (big-endian, 10 bit)
//   38/40/42   analog words: DRIVE (inverted), MAIN VOLUME, HP CUTOFF (inverted)
//   0x2c/0x2e  LCD touch raw X / Y words (idle (0, 0) = outside the contact rectangle)
//   48…60      cumulative int16 counters: six encoders and the selector
//   0x3f…      16 pad contact words
// TX frame (128 bytes): header 0x02, RGB channels, mono bits with dim flags, HardMute 0x66.0, Standby 0x67.0,
// brightness 0x6e, marker 0xaa at 0x77, CRC like RX.
//
// The DJS-1000 (namespace djs1000 below) runs the same link with its own map: little-endian words, a sixth button
// byte for its DJ section, other offsets, 2-bit lamps and one TX flag byte. Mapped and hardware-tested by Jérémi
// Panneton on his DJS-1000.
//
// Device-independent: compiled into the host tests.
#pragma once

#include "deck/boards/sp16/Controls.h"
#include "deck/hal/Controls.h"
#include "deck/platforms/sp16/io/Unit.h"

#include <array>
#include <cstdint>

namespace deck::platform::imx6::io
{
using hal::Control;

constexpr int kFrameBytes = 128;
constexpr std::uint8_t kRxHeader = 0x01, kTxHeader = 0x02;
constexpr int kCrcOffset = 124;
constexpr int kPadPressureOffset = 0x06, kPadContactOffset = 0x3f;
constexpr int kTouchXOffset = 0x2c, kTouchYOffset = 0x2e;
constexpr int kTxMarkerOffset = 0x77;
constexpr std::uint8_t kTxMarker = 0xaa;
constexpr int kTxBrightnessOffset = 0x6e; // PAD/BUTTON BRIGHTNESS 1…4 (NORMAL = 4); the lamp levels carry ours
// Standby: TX 0x67 bit 0 — once set, the power MCU (M1) cuts the power. HardMute: TX 0x66 bit 0 mutes the analog
// outputs at once (the M2 echoes it as RX byte 62 bit 0, which is therefore no key).
constexpr int kTxStandbyOffset = 0x67;
constexpr int kTxHardMuteOffset = 0x66;
// The POWER/STANDBY key: RX byte 5 bit 4, active-low on the hardware (1 = idle), active-high in the emulator. A level
// counts once it held kPowerDebounceMs; the first frames after the link opens may read "pressed" and must not fire.
constexpr int kPowerKeyByte = 5, kPowerKeyBit = 4;
constexpr std::int64_t kPowerDebounceNs = 50'000'000;
constexpr int kRgbFullScale = 74; // E8: lamp bytes reach 0x4a at full
constexpr int kRgbChannels = 32;

struct ButtonRole
{
    std::uint8_t byte, bit;
    Control control;
};
inline constexpr ButtonRole kButtons[] = {
    {1, 1, sp16::Control::SelectorPush}, {1, 2, sp16::Control::Back},        {1, 3, sp16::Control::Home},
    {1, 4, sp16::Control::PadModeTrack}, {1, 5, sp16::Control::PadModeMute}, {1, 6, sp16::Control::PadModeSlice},
    {1, 7, sp16::Control::PadModeScale}, {2, 0, sp16::Control::Shift},       {2, 1, sp16::Control::Rec},
    {2, 2, sp16::Control::Stop},         {2, 3, sp16::Control::Play},        {2, 4, sp16::Control::StripHold},
    {2, 5, sp16::Control::StripMode},    {2, 6, sp16::Control::Scene},       {2, 7, sp16::Control::Pattern},
    {3, 0, sp16::Control::Step1},        {3, 1, sp16::Control::Step2},       {3, 2, sp16::Control::Step3},
    {3, 3, sp16::Control::Step4},        {3, 4, sp16::Control::Step5},       {3, 5, sp16::Control::Step6},
    {3, 6, sp16::Control::Step7},        {3, 7, sp16::Control::Step8},       {4, 0, sp16::Control::Step9},
    {4, 1, sp16::Control::Step10},       {4, 2, sp16::Control::Step11},      {4, 3, sp16::Control::Step12},
    {4, 4, sp16::Control::Step13},       {4, 5, sp16::Control::Step14},      {4, 6, sp16::Control::Step15},
    {4, 7, sp16::Control::Step16},       {5, 0, sp16::Control::Bar1},        {5, 1, sp16::Control::Bar2},
    {5, 2, sp16::Control::Bar3},         {5, 3, sp16::Control::Bar4},        {5, 5, sp16::Control::AfsActive},
    {5, 6, sp16::Control::UsbStop},
};

// Role lookup by (byte 1…6, bit): hal::kNoControl = no role. The power key is decoded separately (debounced).
struct ButtonGrid
{
    std::array<std::array<Control, 8>, 7> at {};
    template <std::size_t N>
    constexpr explicit ButtonGrid(const ButtonRole (&buttons)[N])
    {
        for (auto& row : at)
            row.fill(hal::kNoControl);
        for (const auto& b : buttons)
            at[b.byte][b.bit] = b.control;
    }
};
inline constexpr ButtonGrid kButtonGrid {kButtons};
constexpr std::size_t kButtonBytes = 5; // bytes 1…5

struct Counter
{
    std::uint8_t offset;
    std::int8_t sign; // wire sign of a clockwise detent
    Control control;
};
inline constexpr Counter kCounters[] = {
    {48, 1, sp16::Control::Knob1}, {50, 1, sp16::Control::Knob2}, {52, 1, sp16::Control::Knob3},
    {54, 1, sp16::Control::Knob4}, {56, 1, sp16::Control::Knob5}, {58, 1, sp16::Control::Knob6},
    {60, 1, sp16::Control::Selector},
};

struct AnalogWord
{
    std::uint8_t offset;
    bool inverted; // 1023 − word = clockwise more
    Control control;
};
inline constexpr AnalogWord kAnalog[] = {
    {38, true, sp16::Control::AfsDrive},
    {40, false, sp16::Control::MainVolume},
    {42, true, sp16::Control::AfsHpCutoff}};
constexpr int kAnalogFullScale = 1023;

// TX lamp channels (E7): RGB channel 0x10 + k at bytes 1 + 3k, channel k < 0x10 at 0x31 + 3k; mono channels bit-packed.
constexpr int rgbOffset(int channel) noexcept
{
    return channel >= 0x10 ? 1 + 3 * (channel - 0x10) : 0x31 + 3 * channel;
}
struct MonoChannel
{
    std::uint8_t byte, bit, flagByte; // flagByte 0 = no dim flag; flag set = dim
};
inline constexpr MonoChannel kMono[] = {
    {99, 4, 0x6a},   {99, 1, 0x6a},   {99, 2, 0x6a},   {99, 3, 0x6a},   {99, 7, 0},      {99, 6, 0x6a},
    {99, 5, 0x6a},   {100, 4, 0x6b},  {100, 6, 0x6b},  {100, 5, 0x6b},  {99, 0, 0x6a},   {100, 1, 0},
    {100, 0, 0},     {100, 2, 0},     {100, 3, 0},     {0x62, 0, 0},    {0x62, 1, 0},    {0x62, 2, 0},
    {0x62, 3, 0},    {0x62, 4, 0},    {0x62, 5, 0},    {0x62, 6, 0},    {0x62, 7, 0},    {0x65, 3, 0},
    {0x65, 2, 0},    {0x65, 0, 0},    {0x61, 4, 0x69}, {0x61, 5, 0x69}, {0x61, 6, 0x69}, {0x61, 7, 0x69},
    {0x61, 0, 0x69}, {0x61, 1, 0x69}, {0x61, 2, 0x69}, {0x61, 3, 0x69}, {0x65, 1, 0},
};
constexpr int kMonoChannels = static_cast<int>(std::size(kMono));

struct LampRole
{
    Control control = hal::kNoControl;
    bool rgb = false;
    std::uint8_t channel = 0;
};
// pads, steps, mono keys and indicators, strip LEDs, BAR keys, bar position lamps
constexpr std::size_t kLampCount =
    sp16::kPadCount + sp16::kPadCount + 16 + 8 + 4 + 4; // lint-ok: mono lamp count, not pads
inline constexpr auto kLamps = [] {
    std::array<LampRole, kLampCount> t {};
    std::size_t k = 0;
    for (int i = 1; i <= sp16::kPadCount; ++i)
        t[k++] = {sp16::pad(i), true, static_cast<std::uint8_t>(0x10 + i - 1)};
    for (int i = 1; i <= sp16::kPadCount; ++i)
        t[k++] = {sp16::step(i), true, static_cast<std::uint8_t>(i - 1)};
    const LampRole mono[] = {
        {sp16::Control::PadModeTrack, false, 0},     {sp16::Control::PadModeMute, false, 1},
        {sp16::Control::PadModeSlice, false, 2},     {sp16::Control::PadModeScale, false, 3},
        {sp16::Control::Rec, false, 5},              {sp16::Control::Stop, false, 6},
        {sp16::Control::Play, false, 7},             {sp16::Control::Scene, false, 8},
        {sp16::Control::Pattern, false, 9},          {sp16::Control::StripHold, false, 10},
        {sp16::Control::StripModeRepeat, false, 11}, {sp16::Control::StripModePitch, false, 12},
        {sp16::Control::StripModeUser1, false, 13},  {sp16::Control::StripModeUser2, false, 14},
        {sp16::Control::AfsActive, false, 23},       {sp16::Control::AfsOver, false, 34},
    };
    for (const auto& m : mono)
        t[k++] = m;
    for (int i = 0; i < 8; ++i)
        t[k++] = {static_cast<Control>(static_cast<int>(sp16::Control::StripLed1) + i), false,
                  static_cast<std::uint8_t>(15 + i)};
    const Control bars[] = {sp16::Control::Bar1, sp16::Control::Bar2, sp16::Control::Bar3, sp16::Control::Bar4};
    for (int i = 0; i < 4; ++i)
        t[k++] = {bars[i], false, static_cast<std::uint8_t>(26 + i)};
    for (int i = 0; i < 4; ++i)
        t[k++] = {static_cast<Control>(static_cast<int>(sp16::Control::BarPosition1) + i), false,
                  static_cast<std::uint8_t>(30 + i)};
    return t;
}();

// Control → index into kLamps, −1 = no lamp on this panel.
inline constexpr auto kLampIndex = [] {
    std::array<std::int8_t, sp16::kControlCount> t {};
    t.fill(-1);
    for (std::size_t i = 0; i < kLamps.size(); ++i)
        t[static_cast<std::size_t>(kLamps[i].control)] = static_cast<std::int8_t>(i);
    return t;
}();

namespace djs1000
{
// Same bits as the SP-16 for SELECT, BACK, HOME, SHIFT, transport, HOLD, MODE, SCENE, PATTERN, the steps and the BAR
// keys. The four pad-mode keys are MUTE, HOT SLICE, SLICE and SCALE (no TRACK key). Byte 6 is the DJ section.
inline constexpr ButtonRole kButtons[] = {
    {1, 0, sp16::Control::UsbStop}, {1, 1, sp16::Control::SelectorPush}, {1, 2, sp16::Control::Back},
    {1, 3, sp16::Control::Home}, {1, 4, sp16::Control::PadModeMute}, {1, 5, sp16::Control::PadModeHotSlice},
    {1, 6, sp16::Control::PadModeSlice}, {1, 7, sp16::Control::PadModeScale}, {2, 0, sp16::Control::Shift},
    {2, 1, sp16::Control::Rec}, {2, 2, sp16::Control::Stop}, {2, 3, sp16::Control::Play},
    {2, 4, sp16::Control::StripHold}, {2, 5, sp16::Control::StripMode}, {2, 6, sp16::Control::Scene},
    {2, 7, sp16::Control::Pattern}, {3, 0, sp16::Control::Step1}, {3, 1, sp16::Control::Step2},
    {3, 2, sp16::Control::Step3}, {3, 3, sp16::Control::Step4}, {3, 4, sp16::Control::Step5},
    {3, 5, sp16::Control::Step6}, {3, 6, sp16::Control::Step7}, {3, 7, sp16::Control::Step8},
    {4, 0, sp16::Control::Step9}, {4, 1, sp16::Control::Step10}, {4, 2, sp16::Control::Step11},
    {4, 3, sp16::Control::Step12}, {4, 4, sp16::Control::Step13}, {4, 5, sp16::Control::Step14},
    {4, 6, sp16::Control::Step15}, {4, 7, sp16::Control::Step16}, {5, 0, sp16::Control::Bar1},
    {5, 1, sp16::Control::Bar2}, {5, 2, sp16::Control::Bar3}, {5, 3, sp16::Control::Bar4},
    {5, 5, sp16::Control::ExtProject}, {5, 6, sp16::Control::LiveSampling}, {5, 7, sp16::Control::FxSelect},
    {6, 1, sp16::Control::ExtNudgeUp}, {6, 2, sp16::Control::ExtNudgeDown}, {6, 3, sp16::Control::TempoReset},
    {6, 4, sp16::Control::TempoRange}, {6, 5, sp16::Control::Sync}, {6, 6, sp16::Control::Master},
    {6, 7, sp16::Control::FxOn},
};
inline constexpr ButtonGrid kButtonGrid {kButtons};
constexpr std::size_t kButtonBytes = 6; // bytes 1…6

// Little-endian cumulative counters: the six knobs under the screen, then the rotary selector.
inline constexpr Counter kCounters[] = {
    {0x08, 1, sp16::Control::Knob1}, {0x0a, 1, sp16::Control::Knob2}, {0x0c, 1, sp16::Control::Knob3},
    {0x0e, 1, sp16::Control::Knob4}, {0x10, 1, sp16::Control::Knob5}, {0x12, 1, sp16::Control::Knob6},
    {0x14, 1, sp16::Control::Selector},
};
static_assert(std::size(kCounters) == std::size(io::kCounters), "the decoder keeps one counter state per row");

// The tempo fader's position (0 at its minus end; the word before it, 0x56, is its centre reference, about 512), FX
// LEVEL/DEPTH, and the headphones' level knob on the front. The DJS-1000 has no analog headphone volume: the platform
// applies that knob to PHONES (PanelLinkOptions::phonesLevel).
inline constexpr AnalogWord kAnalog[] = {{0x58, false, sp16::Control::TempoFader},
                                         {0x5a, false, sp16::Control::FxLevel},
                                         {0x5c, false, sp16::Control::PhonesLevel}};
static_assert(std::size(kAnalog) == std::size(io::kAnalog), "the decoder keeps one analog state per row");

constexpr int kPadPressureOffset = 0x16, kPadContactOffset = 0x36; // contact above 59 while a pad is held
constexpr int kTouchXOffset = 0x5e, kTouchYOffset = 0x60;
// TX flags at 0x6c: bit 0 keeps the outputs muted, bit 1 asks for standby, bit 2 until the panel has answered.
constexpr int kTxFlagsOffset = 0x6c, kTxBrightnessOffset = 0x6d;
constexpr std::uint8_t kFlagMute = 0x01, kFlagStandby = 0x02, kFlagStartup = 0x04;

// Two-level lamps by lamp id: (byte, shift), two bits each, 0 off, 1 bright, 3 dim.
struct TwoBitLamp
{
    std::uint8_t byte, shift; // byte 0 = no such lamp
};
inline constexpr auto kTwoBit = [] {
    std::array<TwoBitLamp, 0x49> t {};
    const std::uint8_t ids[][3] = {
        {0x00, 0x69, 0}, {0x01, 0x6a, 6}, {0x02, 0x6b, 0}, {0x03, 0x6b, 2}, {0x04, 0x69, 2}, {0x05, 0x69, 4},
        {0x06, 0x69, 6}, {0x07, 0x67, 0}, {0x08, 0x67, 2}, {0x09, 0x67, 4}, {0x0a, 0x67, 6}, {0x0b, 0x65, 0},
        {0x0c, 0x63, 0}, {0x0d, 0x63, 2}, {0x0e, 0x63, 4}, {0x0f, 0x63, 6}, {0x10, 0x64, 0}, {0x11, 0x64, 2},
        {0x12, 0x64, 4}, {0x13, 0x64, 6}, {0x14, 0x66, 4}, {0x15, 0x66, 2}, {0x16, 0x68, 0}, {0x17, 0x66, 0},
        {0x18, 0x65, 2}, {0x19, 0x65, 4}, {0x1a, 0x65, 6}, {0x1b, 0x6a, 0}, {0x1c, 0x6a, 2}, {0x1d, 0x68, 6},
        {0x1e, 0x6a, 4}, {0x3f, 0x61, 0}, {0x40, 0x61, 2}, {0x41, 0x61, 4}, {0x42, 0x61, 6}, {0x43, 0x62, 0},
        {0x44, 0x62, 2}, {0x45, 0x62, 4}, {0x46, 0x62, 6}, {0x47, 0x68, 4}, {0x48, 0x68, 2},
    };
    for (const auto& e : ids)
        t[e[0]] = {e[1], e[2]};
    return t;
}();

// pads, steps, keys and indicators, MODE's four lamps, strip LEDs, BAR keys, bar position lamps
constexpr std::size_t kLampCount =
    sp16::kPadCount + sp16::kPadCount + 17 + 4 + 8 + 4 + 4; // lint-ok: lamp count, not pads
inline constexpr auto kLamps = [] {
    std::array<LampRole, kLampCount> t {};
    std::size_t k = 0;
    for (int i = 1; i <= sp16::kPadCount; ++i)
        t[k++] = {sp16::pad(i), true, static_cast<std::uint8_t>(16 + i - 1)};
    for (int i = 1; i <= sp16::kPadCount; ++i)
        t[k++] = {sp16::step(i), true, static_cast<std::uint8_t>(i - 1)};
    const LampRole keys[] = {
        {sp16::Control::PadModeMute, false, 0x17},  {sp16::Control::PadModeHotSlice, false, 0x18},
        {sp16::Control::PadModeSlice, false, 0x19}, {sp16::Control::PadModeScale, false, 0x1a},
        {sp16::Control::Rec, false, 0x14},          {sp16::Control::Stop, false, 0x15},
        {sp16::Control::Play, false, 0x16},         {sp16::Control::Scene, false, 0x47},
        {sp16::Control::Pattern, false, 0x48},      {sp16::Control::StripHold, false, 0x0b},
        {sp16::Control::ExtProject, false, 0x01},   {sp16::Control::LiveSampling, false, 0x02},
        {sp16::Control::FxSelect, false, 0x03},     {sp16::Control::FxOn, false, 0x06},
        {sp16::Control::Sync, false, 0x1b},         {sp16::Control::Master, false, 0x1c},
        {sp16::Control::TempoReset, false, 0x1d},
    };
    for (const auto& m : keys)
        t[k++] = m;
    // MODE's lamps, in the order MODE steps through them
    const Control modes[] = {sp16::Control::StripModePitch, sp16::Control::StripModeRepeat,
                             sp16::Control::StripModeUser1, sp16::Control::StripModeUser2};
    for (int i = 0; i < 4; ++i)
        t[k++] = {modes[i], false, static_cast<std::uint8_t>(0x07 + i)};
    for (int i = 0; i < 8; ++i) // 0x0c at the bottom of the strip
        t[k++] = {static_cast<Control>(static_cast<int>(sp16::Control::StripLed1) + i), false,
                  static_cast<std::uint8_t>(0x0c + i)};
    const Control bars[] = {sp16::Control::Bar1, sp16::Control::Bar2, sp16::Control::Bar3, sp16::Control::Bar4};
    for (int i = 0; i < 4; ++i)
        t[k++] = {bars[i], false, static_cast<std::uint8_t>(0x3f + i)};
    for (int i = 0; i < 4; ++i)
        t[k++] = {static_cast<Control>(static_cast<int>(sp16::Control::BarPosition1) + i), false,
                  static_cast<std::uint8_t>(0x43 + i)};
    return t;
}();
inline constexpr auto kLampIndex = [] {
    std::array<std::int8_t, sp16::kControlCount> t {};
    t.fill(-1);
    for (std::size_t i = 0; i < kLamps.size(); ++i)
        t[static_cast<std::size_t>(kLamps[i].control)] = static_cast<std::int8_t>(i);
    return t;
}();
} // namespace djs1000
} // namespace deck::platform::imx6::io
