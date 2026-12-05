// The SP-16 (see app/units/Unit.h), also a computer: deck's desktop and headless boards are laid out as the SP-16's.
// On the unit the codec group names its channels after the app's logical ones (MAIN … OUT 8, PHONES, FILTER SEND,
// LINE IN, FILTER RETURN), so audio/Patches.h patches them by name; a computer's device gets the desktop's order. The
// SP-16's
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
};
} // namespace app
