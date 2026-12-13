#include "app/BootMenuSession.h"

#include "deck/base/Log.h"
#include "deck/os/Process.h"

#include <fstream>
#include <system_error>

namespace app
{
std::optional<BootMenuSession> BootMenuSession::detect(const std::filesystem::path& stage)
{
    const auto id = deck::base::os::environment("BOOTMENU_APP_ID");
    std::error_code ec;
    if (! id || id->empty() || ! std::filesystem::exists(stage / "runner.pid", ec))
        return std::nullopt;
    return BootMenuSession(stage, *id);
}

bool BootMenuSession::request(bool menu) const
{
    const auto path = stage_ / "request";
    std::ofstream out(path, std::ios::trunc);
    out << (menu ? std::string("menu") : "run " + appId_) << '\n';
    out.close();
    if (! out)
    {
        DECK_LOG_WARN("app", "boot menu: could not write %s", path.string().c_str());
        return false;
    }
    DECK_LOG_INFO("app", "boot menu: %s after this exit", menu ? "the menu" : "start again");
    return true;
}
} // namespace app
