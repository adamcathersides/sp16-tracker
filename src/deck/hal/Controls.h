// The control vocabulary's generic part: a control id (its meaning comes from the board, boards/sp16/Controls.h), the
// kinds of controls and lamps a board describes in its table, and the input event every device produces. Screens
// never know which device produced an event.
#pragma once

#include <cstdint>
#include <string_view>

namespace deck::hal
{
enum class ControlKind : std::uint8_t
{
    Pad,      // velocity pad + pressure: Press (velocity) / Pressure / Release
    Button,   // Press / Release
    Encoder,  // Turn (signed detents)
    Absolute, // Value 0…1023
    Strip,    // Touch (contact, position) / Value (move) / Release; position 0…127
    Screen,   // the touch screen (TouchInput); listed so lamps/names stay complete
    LampOnly, // produces no events
};

enum class LampKind : std::uint8_t
{
    None,
    Mono,
    Rgb,
};

// A control of the board: an opaque id whose meaning the board gives (boards/sp16/Controls.h: sp16::Control::Pad1 …).
enum class Control : std::uint16_t
{
};
inline constexpr Control kNoControl = static_cast<Control>(0xFFFF); // no control (unmapped, none captured …)

// One row of a board's control table.
struct ControlInfo
{
    std::string_view name;
    ControlKind kind;
    LampKind lamp;
    std::int16_t maxValue;
    std::uint8_t group;
    bool reference;
};

// An input event in the control vocabulary.
struct ControlEvent
{
    enum class Kind : std::uint8_t
    {
        Press,
        Release,
        Turn,
        Value,
        Touch,
        Pressure,
    };
    Kind kind = Kind::Press;
    Control control = kNoControl;
    std::int16_t value = 0;   // velocity, detents, absolute value, strip position
    std::uint8_t source = 0;  // ControlSource below
    std::int64_t timeNs = 0;  // monotonic
    std::int16_t x = 0, y = 0; // Touch on the board's screen control: the logical point (UI-110)
};

enum ControlSource : std::uint8_t
{
    kSourcePanel = 0,
    kSourceKeyboard = 1,
    kSourceVirtual = 2,
    kSourceStrip = 3,
    kSourceScript = 4,
    kSourceMidi = 16, // + port slot
};

constexpr std::string_view kindName(ControlEvent::Kind k) noexcept
{
    constexpr std::string_view names[] = {"press", "release", "turn", "value", "touch", "pressure"};
    return names[static_cast<int>(k)];
}
} // namespace deck::hal
