// The unit's character devices by number: /dev/din_midi (155:0) and /dev/backlight (156:0) answer the same ioctl
// number (0x40047000, _IOW('p', 0, int)), so a node that is not the expected device is never sent it.
#pragma once

#include <sys/stat.h>
#include <sys/sysmacros.h>

namespace deck::platform::imx6::io
{
struct DeviceNumber
{
    unsigned major, minor;
};
inline constexpr DeviceNumber kDinMidiNumber {155, 0};
inline constexpr DeviceNumber kBacklightNumber {156, 0};

inline bool isCharDevice(const struct stat& st, DeviceNumber n) noexcept
{
    return S_ISCHR(st.st_mode) && major(st.st_rdev) == n.major && minor(st.st_rdev) == n.minor;
}
inline bool isCharDevice(int fd, DeviceNumber n) noexcept
{
    struct stat st {};
    return fd >= 0 && ::fstat(fd, &st) == 0 && isCharDevice(st, n);
}
} // namespace deck::platform::imx6::io
