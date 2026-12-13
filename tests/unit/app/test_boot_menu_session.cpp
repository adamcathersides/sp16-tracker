// RESTART / BOOT MENU (fork 0.7.0): the boot menu's session is found only when its runner is there and
// BOOTMENU_APP_ID is set; a request is the line the runner reads when the program exits.
#include "app/BootMenuSession.h"

#include <catch_amalgamated.hpp>

#include <cstdlib>
#include <filesystem>
#include <fstream>
#include <string>
#include <unistd.h>

namespace fs = std::filesystem;

namespace
{
std::string readLine(const fs::path& p)
{
    std::ifstream in(p);
    std::string line;
    std::getline(in, line);
    return line;
}
} // namespace

TEST_CASE("boot menu session: found with the runner, the request lines", "[bootmenu]")
{
    const auto stage = fs::temp_directory_path() / ("sp16-bootmenu-test-" + std::to_string(::getpid()));
    fs::remove_all(stage);
    fs::create_directories(stage);
    ::unsetenv("BOOTMENU_APP_ID");
    CHECK_FALSE(app::BootMenuSession::detect(stage)); // no app id
    ::setenv("BOOTMENU_APP_ID", "sp16-tracker", 1);
    CHECK_FALSE(app::BootMenuSession::detect(stage)); // no runner
    std::ofstream(stage / "runner.pid") << "123\n";
    const auto s = app::BootMenuSession::detect(stage);
    REQUIRE(s);
    CHECK(s->appId() == "sp16-tracker");
    REQUIRE(s->request(false));
    CHECK(readLine(stage / "request") == "run sp16-tracker");
    REQUIRE(s->request(true));
    CHECK(readLine(stage / "request") == "menu");
    ::unsetenv("BOOTMENU_APP_ID");
    fs::remove_all(stage);
}
