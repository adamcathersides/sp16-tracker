// The boot menu's own stick (BOOTMENU_STICK): the menu, its log and the app's data folder live there, so USB STOP
// never unmounts the volume that holds it.
#pragma once

#include <string_view>

namespace deck::platform::imx6::io
{
// True when the mount at `mountPoint` holds the path `bootStick` (the mount point itself, or a folder below it).
inline bool holdsBootStick(std::string_view mountPoint, std::string_view bootStick) noexcept
{
    if (bootStick.empty() || mountPoint.empty() || ! bootStick.starts_with(mountPoint))
        return false;
    return bootStick.size() == mountPoint.size() || bootStick[mountPoint.size()] == '/';
}
} // namespace deck::platform::imx6::io
