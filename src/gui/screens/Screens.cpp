#include "gui/screens/Screens.h"

namespace gui::screens
{
void registerAll(ScreenRegistry& screens, BodyRegistry& bodies)
{
    registerHome(screens, bodies);
    registerTrackMenu(screens, bodies);
    registerPlayback(screens, bodies);
    registerLfo(screens, bodies);
    registerSequence(screens, bodies);
    registerMotion(screens, bodies);
    registerMidiTrack(screens, bodies);
    registerEffects(screens, bodies);
    registerTrackSetting(screens, bodies);
    registerBrowse(screens, bodies);
    registerAmpEnvelope(screens, bodies);
    registerSetScale(screens, bodies);
    registerSetSlice(screens, bodies);
    registerSamplingEdit(screens, bodies);
    registerLiveSampling(screens, bodies);
    registerUtility(screens, bodies);
    registerControllers(screens, bodies);
    registerTouchStrip(screens, bodies);
}
} // namespace gui::screens
