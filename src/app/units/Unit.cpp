// The unit the platform runs on (see Unit.h).
#include "app/units/Unit.h"

#include "app/units/sp16/Sp16Unit.h"

namespace app
{
const Unit& unitOf(const hal::BoardProfile&) noexcept
{
    static const Sp16Unit sp16Unit;
    return sp16Unit;
}
} // namespace app
