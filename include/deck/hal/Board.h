// What the hardware looks like to the engine and the GUI (plan §5.6, §13, decision D6): which of the board's logical
// output and input ports are present, whether there is an analog loop. The ports are the board's (boards/sp16/Board.h:
// MAIN, OUT 3-4 … FILTER SEND); here they are bit numbers. Board profiles are constexpr data on the unit
// (platform/sp16/boards/*.h); the Linux desktop builds one at run time from the chosen device's channels.
#pragma once

#include <cstdint>
#include <string_view>

namespace deck::hal
{
struct BoardProfile
{
    std::string_view id;          // "sp16", "djs1000", "desktop"
    std::string_view name;
    std::uint32_t outputs = 0;    // bit per board output port present
    std::uint32_t inputs = 0;     // bit per board input port present
    bool analogLoop = false;
    // The logical screen the app lays out on, in points: the unit's LCD, which a desktop window and a touch screen
    // are scaled to. 0 × 0 = no screen of its own (the app's canvas decides).
    int screenWidth = 0, screenHeight = 0;

    constexpr bool hasOutput(int port) const noexcept { return (outputs >> port & 1u) != 0; }
    constexpr bool hasInput(int port) const noexcept { return (inputs >> port & 1u) != 0; }
};
} // namespace deck::hal
