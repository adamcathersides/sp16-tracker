// Which unit of the SP-16 family the i.MX6 platform drives: the TORAIZ SP-16 or the DJS-1000. One build runs on both;
// the unit decides the panel map (PanelMap.h), the codec routing and the board profile.
//
// Jérémi Panneton's DJS-1000 port: the unit= setting wins, then the boot menu's BOOTMENU_UNIT, else the stock
// DJS-1000 program on the system (kDjsStockProgram) means a DJS-1000. Device-independent: compiled into the host tests.
#pragma once

#include <cstdint>
#include <optional>
#include <string_view>

namespace deck::platform::imx6::io
{
enum class Unit : std::uint8_t
{
    Sp16,
    Djs1000
};

// The stock DJS-1000 program: present only on a DJS-1000's system.
inline constexpr const char* kDjsStockProgram = "/root/pdj/EP113_Main_R";

// `setting` (unit=) and `bootmenuUnit` (BOOTMENU_UNIT) may be empty; nullopt = a unit this platform does not drive.
constexpr std::optional<Unit> unitFrom(std::string_view setting, std::string_view bootmenuUnit,
                                       bool djsStockProgram) noexcept
{
    const std::string_view name = ! setting.empty()      ? setting
                                  : ! bootmenuUnit.empty() ? bootmenuUnit
                                  : djsStockProgram        ? std::string_view {"djs1000"}
                                                           : std::string_view {"sp16"};
    if (name == "sp16")
        return Unit::Sp16;
    if (name == "djs1000")
        return Unit::Djs1000;
    return std::nullopt;
}

constexpr std::string_view unitName(Unit u) noexcept { return u == Unit::Djs1000 ? "djs1000" : "sp16"; }
} // namespace deck::platform::imx6::io
