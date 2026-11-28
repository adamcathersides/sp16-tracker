#include "gui/screens/Screens.h"

namespace gui::screens
{
void registerAll(ScreenRegistry& screens, BodyRegistry& bodies)
{
    registerHome(screens, bodies);
    registerMixer(screens, bodies);
    registerOutput(screens, bodies);
    registerAfs(screens, bodies);
    registerArranger(screens, bodies);
    registerProject(screens, bodies);
    registerRender(screens, bodies);
    registerSceneManager(screens, bodies);
}

void registerPopups(PopupRegistry& popups)
{
    (void) popups;
}
} // namespace gui::screens
