// The engine's logical outputs (plan §5.6) and which of them are played this period. The engine never sees a device:
// a port is present when the period hands it a buffer (engine::AudioIO, null = no device plays it), and an absent
// port folds into MAIN (mix::OutputRouter).
#pragma once

#include <cstdint>

namespace engine
{
// Logical stereo outputs (sp16::OutputPort order).
enum class OutPort : std::uint8_t
{
    Main,
    Out34,
    Out56,
    Out78,
    Phones,
    FilterSend,
    Count
};
constexpr int kPorts = static_cast<int>(OutPort::Count);

struct AudioTopology
{
    std::uint8_t outputs = 1u << static_cast<int>(OutPort::Main); // bit per OutPort present

    constexpr bool has(OutPort p) const noexcept { return (outputs >> static_cast<int>(p) & 1u) != 0; }
};

constexpr std::uint8_t bit(OutPort p) noexcept { return static_cast<std::uint8_t>(1u << static_cast<int>(p)); }
} // namespace engine
