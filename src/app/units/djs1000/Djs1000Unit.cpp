// The DJS-1000 (see Djs1000Unit.h).
#include "app/units/djs1000/Djs1000Unit.h"

#include "app/units/djs1000/DjsSection.h"
#include "deck/boards/sp16/Board.h"
#include "deck/hal/Audio.h"
#include "deck/hal/Board.h"

namespace app
{
bool Djs1000Unit::boardInputs(const hal::BoardProfile& board) const noexcept
{
    return sp16::has(board, sp16::InputPort::LineIn);
}

// Its own codecs: MAIN then PHONES; a USB interface: the desktop's pairs.
EngineHost::ChannelMap Djs1000Unit::channelMap(hal::AudioDevice& device) const noexcept
{
    return device.info().kind == hal::AudioDeviceKind::Internal ? EngineHost::ChannelMap::MainPhones
                                                                : EngineHost::ChannelMap::Desktop;
}

std::unique_ptr<UnitSection> Djs1000Unit::section(const UnitHosts& hosts) const
{
    return std::make_unique<DjsSection>(hosts.shell, hosts.port, hosts.engine, hosts.settings);
}
} // namespace app
