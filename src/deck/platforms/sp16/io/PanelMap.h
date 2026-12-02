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
// Device-independent: compiled into the host tests.
#pragma once

#include "deck/boards/sp16/Controls.h"
#include "deck/hal/Controls.h"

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

// Role lookup by (byte 1…5, bit): hal::kNoControl = no role. The power key is decoded separately (debounced).
struct ButtonGrid
{
    std::array<std::array<Control, 8>, 6> at {};
    constexpr ButtonGrid()
    {
        for (auto& row : at)
            row.fill(hal::kNoControl);
        for (const auto& b : kButtons)
            at[b.byte][b.bit] = b.control;
    }
};
inline constexpr ButtonGrid kButtonGrid {};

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
} // namespace deck::platform::imx6::io
