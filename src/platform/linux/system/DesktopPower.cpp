#include "platform/linux/system/DesktopPower.h"

namespace platform::linux_desktop
{
namespace
{
constexpr const char* kService = "org.freedesktop.ScreenSaver";
constexpr const char* kInterface = "org.freedesktop.ScreenSaver";
constexpr const char* kPaths[] = {"/org/freedesktop/ScreenSaver", "/ScreenSaver"}; // the second: older KDE
constexpr int kTimeoutMs = 500;
} // namespace

IdleInhibitor::IdleInhibitor(const dbus::DBusApi* api, std::string application)
    : api_(api), application_(std::move(application))
{
}

IdleInhibitor::~IdleInhibitor()
{
    set(false);
    if (connection_ != nullptr)
    {
        api_->connection_close(connection_);
        api_->connection_unref(connection_);
    }
}

bool IdleInhibitor::call(const char* path, const char* method, const char* reason, std::uint32_t& cookie)
{
    dbus::Message* m = api_->message_new_method_call(kService, path, kInterface, method);
    if (m == nullptr)
        return false;
    const char* app = application_.c_str();
    const bool inhibit = reason != nullptr;
    const dbus::Bool appended = inhibit ? api_->message_append_args(m, dbus::kTypeString, &app, dbus::kTypeString,
                                                                     &reason, dbus::kTypeInvalid)
                                        : api_->message_append_args(m, dbus::kTypeUint32, &cookie, dbus::kTypeInvalid);
    if (appended == 0)
    {
        api_->message_unref(m);
        return false;
    }
    dbus::Error error;
    api_->error_init(&error);
    dbus::Message* reply = api_->connection_send_with_reply_and_block(connection_, m, kTimeoutMs, &error);
    api_->message_unref(m);
    bool ok = reply != nullptr && api_->error_is_set(&error) == 0;
    if (ok && inhibit)
        ok = api_->message_get_args(reply, &error, dbus::kTypeUint32, &cookie, dbus::kTypeInvalid) != 0;
    if (reply != nullptr)
        api_->message_unref(reply);
    if (api_->error_is_set(&error) != 0)
        api_->error_free(&error);
    return ok;
}

bool IdleInhibitor::set(bool on, const char* reason)
{
    if (api_ == nullptr || on == active_)
        return active_;
    if (on)
    {
        if (connection_ == nullptr)
        {
            dbus::Error error;
            api_->error_init(&error);
            connection_ = api_->bus_get_private(dbus::kSessionBus, &error);
            if (api_->error_is_set(&error) != 0)
                api_->error_free(&error);
            if (connection_ == nullptr)
                return false;
            api_->connection_set_exit_on_disconnect(connection_, 0); // a lost bus must not end the program
        }
        for (const char* path : kPaths)
        {
            std::uint32_t cookie = 0;
            if (call(path, "Inhibit", reason, cookie))
            {
                path_ = path;
                cookie_ = cookie;
                active_ = true;
                break;
            }
        }
        return active_;
    }
    std::uint32_t cookie = cookie_;
    call(path_, "UnInhibit", nullptr, cookie);
    active_ = false;
    return false;
}

DesktopPower::DesktopPower(std::string dbusLibrary) : library_(std::move(dbusLibrary)) {}

DesktopPower::~DesktopPower() = default;

void DesktopPower::inhibitIdle(bool on)
{
    if (! tried_ && on)
    {
        tried_ = true;
        if (library_ != "off")
            if (auto api = dbus::loadDBus(dbus_, library_))
            {
                api_ = std::make_unique<dbus::DBusApi>(api.value());
                inhibitor_ = std::make_unique<IdleInhibitor>(api_.get());
            }
    }
    if (inhibitor_)
        inhibitor_->set(on);
}
} // namespace platform::linux_desktop
