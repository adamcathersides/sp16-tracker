// hal::createPlatform() of a headless build (DECK_PLATFORM=headless).
#include "deck/platforms/headless/HeadlessPlatform.h"

namespace deck::hal
{
base::Result<std::unique_ptr<Platform>> createPlatform(const AppIdentity& app, const PlatformSettings& settings)
{
    setAppIdentity(app);
    return platform::headless::create(settings);
}
} // namespace deck::hal
