// The Pioneer DJ DJS-1000 board: the SP-16's family. It runs the same i.MX6 platform and panel link with most of the
// same controls, so sp16::Control names them all, its own included (HOT SLICE, TEMPO, TEMPO RANGE / RESET, SYNC,
// MASTER, FX ON, FX, FX LEVEL, LIVE SAMPLING, the headphone level); it has no TRACK pad-mode key, no OUT 3-8 and no
// analog filter loop. Its ports are sp16::OutputPort / InputPort bits: MAIN, PHONES and LINE IN.
//
// The platform finds out which unit it runs on at start-up (sp16 platform: the unit= setting, the boot menu's
// BOOTMENU_UNIT, else the stock DJS-1000 program on the system); an app asks Platform::board().
// Mapped by Jérémi Panneton and tested on his DJS-1000.
#pragma once

#include "deck/boards/sp16/Board.h"
#include "deck/boards/sp16/Controls.h"
#include "deck/hal/Board.h"

#include <string_view>

namespace deck::djs1000
{
inline constexpr std::string_view kBoardId = "djs1000";
// Its 7-inch touch screen, in points: the SP-16's.
inline constexpr int kScreenWidth = sp16::kScreenWidth, kScreenHeight = sp16::kScreenHeight;

// The controls by name: djs1000::Control::TempoFader is sp16::Control::TempoFader (one family table).
namespace Control
{
using namespace sp16::Control;
} // namespace Control

// The board the platform runs on is a DJS-1000.
constexpr bool is(const hal::BoardProfile& b) noexcept { return b.id == kBoardId; }
} // namespace deck::djs1000
