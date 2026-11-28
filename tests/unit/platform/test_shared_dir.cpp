// The shared folder (Plugins/, Presets/Plugins/): named after no program, so every app on the unit finds the same
// plug-ins. On the unit it is the boot menu's stick root, else /root/data; on the host <PREFIX>_SHARED_DIR, else the
// data directory.
#include "platform/Platform.h"
#include "platform/host/HostPaths.h"

#include "ProjectIdentity.h"

#include <catch2/catch_test_macros.hpp>

#include <cstdlib>
#include <string>

TEST_CASE("unit shared dir: the boot menu's stick root, else /root/data", "[paths][plugin]")
{
    CHECK(platform::unitSharedDir("/tmp/usb-run") == "/tmp/usb-run");
    CHECK(platform::unitSharedDir(nullptr) == "/root/data");
    CHECK(platform::unitSharedDir("") == "/root/data");
}

TEST_CASE("host shared dir: <PREFIX>_SHARED_DIR, else the data dir", "[paths][plugin]")
{
    const std::string data = std::string(identity::envPrefix) + "_DATA_DIR";
    const std::string shared = std::string(identity::envPrefix) + "_SHARED_DIR";
    ::setenv(data.c_str(), "/tmp/app-data", 1);
    ::unsetenv(shared.c_str());
    CHECK(platform::host::xdgPaths().sharedDir == "/tmp/app-data");
    ::setenv(shared.c_str(), "/tmp/shared", 1);
    const auto p = platform::host::xdgPaths();
    CHECK(p.sharedDir == "/tmp/shared");
    CHECK(p.dataDir == "/tmp/app-data");
    ::unsetenv(shared.c_str());
    ::unsetenv(data.c_str());
}
