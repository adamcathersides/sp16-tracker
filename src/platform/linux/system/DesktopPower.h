// Power on the Linux desktop (plan §13.2 "Power"): the screensaver and idle blanking are held off while the transport
// runs, through the session bus's org.freedesktop.ScreenSaver Inhibit / UnInhibit (KDE, GNOME through its proxy,
// Xfce, LXQt, …; libdbus-1 loaded at run time). The inhibition lasts as long as our bus connection, so a crash
// releases it. No D-Bus (no library, no session bus, no screensaver service): a quiet no-op. Termination signals →
// save + clean exit are app/'s (base/os TerminationRequests); standby, backlight and output muting are not available.
#pragma once

#include "base/os/DynLib.h"
#include "hal/System.h"
#include "platform/linux/system/DBus.h"

#include <cstdint>
#include <memory>
#include <string>

namespace platform::linux_desktop
{
class IdleInhibitor
{
public:
    // `api` null: never inhibits. The api must outlive the inhibitor.
    explicit IdleInhibitor(const dbus::DBusApi* api, std::string application = "freesp16");
    ~IdleInhibitor();
    IdleInhibitor(const IdleInhibitor&) = delete;
    IdleInhibitor& operator= (const IdleInhibitor&) = delete;

    // [message] Blocks for at most one bus round trip (500 ms). Returns whether the idle inhibition is now held.
    bool set(bool on, const char* reason = "Playing");
    bool active() const noexcept { return active_; }

private:
    bool call(const char* path, const char* method, const char* reason, std::uint32_t& cookie);

    const dbus::DBusApi* api_;
    std::string application_;
    dbus::Connection* connection_ = nullptr;
    const char* path_ = nullptr; // the object path that answered
    std::uint32_t cookie_ = 0;
    bool active_ = false;
};

class DesktopPower final : public hal::Power
{
public:
    // `dbusLibrary` empty: libdbus-1.so.3; "off": no D-Bus at all.
    explicit DesktopPower(std::string dbusLibrary = {});
    ~DesktopPower() override;
    void inhibitIdle(bool on) override;
    bool idleInhibited() const noexcept { return inhibitor_ && inhibitor_->active(); }

private:
    std::string library_;
    base::os::DynLib dbus_;
    std::unique_ptr<dbus::DBusApi> api_;
    std::unique_ptr<IdleInhibitor> inhibitor_;
    bool tried_ = false;
};
} // namespace platform::linux_desktop
