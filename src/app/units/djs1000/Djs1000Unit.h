// The DJS-1000 (see app/units/Unit.h; Jérémi Panneton's DJS-1000 port, freesp16 PR #32). Its codecs carry MAIN then
// PHONES and LINE IN; it has no OUT 3-8 and no analog filter loop. Its DJ section (TEMPO, SYNC, MASTER, FX, LIVE
// SAMPLING …) is DjsSection; the keys it shares with the SP-16 are the shared surface's.
#pragma once

#include "app/units/Unit.h"

namespace app
{
class Djs1000Unit final : public Unit
{
public:
    std::string_view name() const noexcept override { return "DJS-1000"; }
    bool boardInputs(const hal::BoardProfile& board) const noexcept override;
    EngineHost::ChannelMap channelMap(hal::AudioDevice& device) const noexcept override;
    std::unique_ptr<UnitSection> section(const UnitHosts& hosts) const override;
};
} // namespace app
