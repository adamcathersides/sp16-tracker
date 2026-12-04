// The SP-16 (see Sp16Unit.h).
#include "app/units/sp16/Sp16Unit.h"

#include "deck/boards/sp16/Board.h"
#include "deck/hal/Audio.h"
#include "deck/hal/Board.h"

namespace app
{
// LINE IN and the filter's return: the unit's board has both (a computer's has neither).
bool Sp16Unit::boardInputs(const hal::BoardProfile& board) const noexcept
{
    return sp16::has(board, sp16::InputPort::LineIn) && board.analogLoop;
}

EngineHost::ChannelMap Sp16Unit::channelMap(hal::AudioDevice& device) const noexcept
{
    return device.analogLoop() != nullptr ? EngineHost::ChannelMap::UnitCodecs : EngineHost::ChannelMap::Desktop;
}
} // namespace app
