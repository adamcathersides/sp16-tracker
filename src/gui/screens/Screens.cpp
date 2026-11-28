#include "gui/screens/Screens.h"

namespace gui::screens
{
void registerAll(ScreenRegistry& screens, BodyRegistry& bodies)
{
    registerHome(screens, bodies);
    registerUtility(screens, bodies);
    registerControllers(screens, bodies);
    registerTouchStrip(screens, bodies);
}
} // namespace gui::screens
