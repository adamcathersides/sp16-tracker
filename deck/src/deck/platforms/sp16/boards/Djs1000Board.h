// The DJS-1000 board profile and codec routing (Jérémi Panneton's DJS-1000 port). The SP-16's i.MX6 platform
// with MAIN and PHONES only and no analog filter loop:
//   hw:ak4452audio,1  MAIN stereo playback S24_LE
//   hw:ak4452audio,0  PHONES playback and LINE IN capture S24_LE
// The thread map is the SP-16's (boards/Sp16Board.h: the same SoC).
#pragma once

#include "deck/boards/djs1000/Board.h"
#include "deck/boards/sp16/Board.h"
#include "deck/hal/Board.h"

namespace deck::platform::imx6::boards
{
inline constexpr hal::BoardProfile kDjs1000 {
    djs1000::kBoardId,
    "DJS-1000",
    sp16::bit(sp16::OutputPort::Main) | sp16::bit(sp16::OutputPort::Phones),
    sp16::bit(sp16::InputPort::LineIn),
    false,
    djs1000::kScreenWidth,
    djs1000::kScreenHeight,
};

inline constexpr const char* kDjsMainPcm = "hw:ak4452audio,1";
inline constexpr const char* kDjsPhonesPcm = "hw:ak4452audio,0"; // PHONES out + LINE IN
} // namespace deck::platform::imx6::boards
