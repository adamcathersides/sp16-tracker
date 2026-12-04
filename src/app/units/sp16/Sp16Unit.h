// The SP-16 (see app/units/Unit.h), also a computer: deck's desktop and headless boards are laid out as the SP-16's.
// On the unit the codec group carries MAIN … OUT 7/8, PHONES and FILTER SEND, and the analog filter's return comes in
// beside LINE IN (EngineHost::ChannelMap::UnitCodecs); a computer's device has the desktop's pairs. The SP-16's
// controls are the shared surface's (surface/InputRouter), its ANALOG FILTER section included, so it has no section of
// its own.
#pragma once

#include "app/units/Unit.h"

namespace app
{
class Sp16Unit final : public Unit
{
public:
    std::string_view name() const noexcept override { return "SP-16"; }
    bool boardInputs(const hal::BoardProfile& board) const noexcept override;
    EngineHost::ChannelMap channelMap(hal::AudioDevice& device) const noexcept override;
};
} // namespace app
