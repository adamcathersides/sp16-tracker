// Who the platform runs for, as other toolkits keep an application name: the app's folders, its window title and
// app id, and the names other programs see (ALSA sequencer and JACK clients, the idle and shutdown inhibitors, the
// boot menu's data folder). createPlatform() sets it before it builds anything; the platform's parts read it.
#pragma once

#include <string>

namespace deck::hal
{
struct AppIdentity
{
    std::string id;          // lower-case and file-system safe: "<data>/<id>", client names, the Wayland app id
    std::string displayName; // window title
};

// [start-up, before the platform is created] Until then appIdentity() is {"app", "App"}.
void setAppIdentity(AppIdentity app);
const AppIdentity& appIdentity() noexcept;
} // namespace deck::hal
