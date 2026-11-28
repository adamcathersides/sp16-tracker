#include "gui/screens/Screens.h"

#include "gui/popups/Popups.h"

namespace gui::screens
{
void registerAll(ScreenRegistry& screens, BodyRegistry& bodies)
{
    registerHome(screens, bodies);
    registerBpmQuantize(screens, bodies);
}

void registerPopups(PopupRegistry& popups)
{
    registerBpmQuantizePopup(popups);
    popups::registerTrackPopups(popups);
    popups::registerFxSelect(popups);
    popups::registerPitchRange(popups);
}
} // namespace gui::screens
