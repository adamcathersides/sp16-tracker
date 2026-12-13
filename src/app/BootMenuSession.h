// The boot menu's session control (fork 0.7.0; Developer: "reboot the app without a powercycle … a system settings
// menu option"). The boot menu's runner (/tmp/bootmenu/run.sh on the unit) reads a request file when the program it
// started exits: "run <app id>" starts that app again at once (copying it from the stick again when the file changed:
// a new build is picked up), "menu" shows the boot menu. The program writes the request, then quits as usual (the
// normal shutdown saves). Offered only when the boot menu started this program (BOOTMENU_APP_ID set and the runner's
// files there); never on the desktop.
#pragma once

#include <filesystem>
#include <optional>
#include <string>

namespace app
{
class BootMenuSession
{
public:
    // The session that started this program (null: none — the desktop, the program started by hand).
    static std::optional<BootMenuSession> detect(const std::filesystem::path& stage = "/tmp/bootmenu");
    BootMenuSession(std::filesystem::path stage, std::string appId) : stage_(std::move(stage)), appId_(std::move(appId)) {}

    // Writes the request for when this program has exited (true: written). menu = false: start this app again.
    bool request(bool menu) const;
    const std::string& appId() const noexcept { return appId_; }

private:
    std::filesystem::path stage_;
    std::string appId_;
};
} // namespace app
