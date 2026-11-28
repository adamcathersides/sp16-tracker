#include "gui/screens/Screens.h"

namespace gui::screens
{
void registerAll(ScreenRegistry& screens, BodyRegistry& bodies)
{
    registerHome(screens, bodies);
    registerUtility(screens, bodies);
}
} // namespace gui::screens
