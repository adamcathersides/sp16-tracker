// The unit the platform runs on (see Unit.h).
#include "app/units/Unit.h"

#include "app/units/djs1000/Djs1000Unit.h"
#include "app/units/sp16/Sp16Unit.h"
#include "deck/boards/djs1000/Board.h"

namespace app
{
const Unit& unitOf(const hal::BoardProfile& board) noexcept
{
    static const Sp16Unit sp16Unit;
    static const Djs1000Unit djs1000Unit;
    if (djs1000::is(board))
        return djs1000Unit;
    return sp16Unit;
}
} // namespace app
