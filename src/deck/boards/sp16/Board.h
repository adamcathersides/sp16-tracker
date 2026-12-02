// The SP-16 board's audio ports (A: OUTPUT ASSIGN; FILTER SEND / FILTER RETURN = the analog loop): the bit numbers of
// hal::BoardProfile::outputs and inputs, on the unit and on the desktop and headless platforms that stand in for it.
#pragma once

#include "deck/hal/Board.h"

#include <array>
#include <cstddef>
#include <cstdint>
#include <string_view>

namespace deck::sp16
{
// The SP-16's 7-inch LCD (and its touch panel), in points: the logical screen of every platform that emulates it.
inline constexpr int kScreenWidth = 800, kScreenHeight = 480;

// Logical stereo outputs of the instrument.
enum class OutputPort : std::uint8_t
{
    Main,
    Out34,
    Out56,
    Out78,
    Phones,
    FilterSend,
    Count
};

inline constexpr std::array<std::string_view, static_cast<std::size_t>(OutputPort::Count)> kOutputPortNames {
    "MAIN", "OUT 3-4", "OUT 5-6", "OUT 7-8", "PHONES", "FILTER SEND"};

enum class InputPort : std::uint8_t
{
    LineIn,
    FilterReturn,
    Count
};

constexpr std::uint32_t bit(OutputPort p) noexcept { return 1u << static_cast<int>(p); }
constexpr std::uint32_t bit(InputPort p) noexcept { return 1u << static_cast<int>(p); }
constexpr bool has(const hal::BoardProfile& b, OutputPort p) noexcept { return b.hasOutput(static_cast<int>(p)); }
constexpr bool has(const hal::BoardProfile& b, InputPort p) noexcept { return b.hasInput(static_cast<int>(p)); }
} // namespace deck::sp16
