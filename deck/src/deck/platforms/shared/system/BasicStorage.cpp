#include "deck/platforms/shared/system/BasicStorage.h"

#include "deck/hal/App.h"
#include "deck/os/File.h"
#include "deck/os/Paths.h"

#include <filesystem>
#include <system_error>

namespace deck::platform::shared
{
BasicStorage::BasicStorage(hal::StoragePaths paths) : paths_(std::move(paths))
{
    std::error_code ec;
    for (const auto* d : {&paths_.data, &paths_.config, &paths_.cache, &paths_.logs, &paths_.temp})
        if (! d->empty())
            std::filesystem::create_directories(*d, ec);
}

std::vector<hal::Volume> BasicStorage::volumes()
{
    hal::Volume v;
    v.id = "data";
    v.label = "DATA";
    v.mountPoint = paths_.data;
    v.fileSystem = base::os::fileSystemType(paths_.data);
    return {v};
}

hal::StoragePaths xdgPaths(const std::string& dataOverride)
{
    hal::StoragePaths p;
    const std::string app = "/" + hal::appIdentity().id;
    p.data = dataOverride.empty() ? base::os::dataDirectory() + app : dataOverride;
    p.config = base::os::configDirectory() + app;
    p.cache = base::os::cacheDirectory() + app;
    p.logs = base::os::cacheDirectory() + app + "/logs";
    p.temp = base::os::tempDirectory() + app;
    p.shared = p.data; // the desktop has no other app to share plug-ins with
    return p;
}

hal::StoragePaths rootedPaths(const std::string& root)
{
    return {root + "/data", root + "/config", root + "/cache", root + "/logs", root + "/temp", root + "/data"};
}
} // namespace deck::platform::shared
