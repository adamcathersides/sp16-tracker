#include "gui/screens/Screens.h"

namespace gui::screens
{
void registerAll(ScreenRegistry& screens, BodyRegistry& bodies)
{
    registerHome(screens, bodies);
}

void registerPopups(PopupRegistry& popups)
{
    (void) popups;
}
} // namespace gui::screens
