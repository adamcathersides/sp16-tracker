// The unit's storage (see Imx6Storage.h).
#include "deck/platforms/sp16/system/Imx6Storage.h"

#include "deck/base/Log.h"
#include "deck/hal/App.h"
#include "deck/os/Process.h"
#include "deck/platforms/shared/Settings.h"
#include "deck/platforms/shared/system/SharedFolder.h"
#include "deck/platforms/sp16/io/BootStick.h"

#include <sys/mount.h>
#include <sys/stat.h>
#include <unistd.h>

#include <algorithm>
#include <cerrno>
#include <cstring>
#include <fstream>
#include <sstream>

namespace deck::platform::imx6
{
namespace sys = shared::linux_sys;

namespace
{
// The boot menu's id for this program, when it is a plain folder name, else the app id.
std::string appId()
{
    const auto id = base::os::environment("BOOTMENU_APP_ID");
    if (! id || id->empty() || *id == "." || *id == ".." || id->find('/') != std::string::npos)
        return hal::appIdentity().id;
    return *id;
}

// The boot menu's RAM disk for apps (128 MB tmpfs), a file system of its own when the menu could mount it.
constexpr const char* kRunStage = "/tmp/bootmenu/run";

bool separateFileSystem(const char* a, const char* b)
{
    struct stat sa {}, sb {};
    return ::stat(a, &sa) == 0 && ::stat(b, &sb) == 0 && S_ISDIR(sa.st_mode) && sa.st_dev != sb.st_dev;
}

hal::StoragePaths unitPaths(const hal::PlatformSettings& settings)
{
    hal::StoragePaths p;
    p.data = shared::setting(settings, "data_dir", "/root/data/" + appId());
    p.config = p.data + "/config";
    p.cache = p.data + "/cache";
    p.logs = p.data + "/logs";
    p.temp = shared::setting(settings, "temp_dir", unitTempFolder(appId(), separateFileSystem(kRunStage, "/tmp")));
    p.shared =
        shared::setting(settings, "shared_dir", shared::unitSharedFolder(base::os::environment("BOOTMENU_STICK")));
    return p;
}

std::vector<sys::MountEntry> mounts()
{
    std::ifstream in("/proc/self/mountinfo");
    std::stringstream s;
    s << in.rdbuf();
    return sys::parseMountInfo(s.str());
}
} // namespace

std::string unitTempFolder(const std::string& id, bool runStageIsRam)
{
    if (runStageIsRam)
        return std::string(kRunStage) + "/" + id + ".tmp";
    // The unit's own /tmp: a few MB, shared with the system. Only small files belong there.
    DECK_LOG_WARN("storage", "no boot menu RAM disk: temp files go to the small /tmp (keep them small)");
    return "/tmp/" + id;
}

std::vector<hal::Volume> unitVolumes(const std::vector<sys::MountEntry>& mounts, const std::string& internalDisk,
                                     const std::string& bootStick)
{
    std::vector<hal::Volume> out;
    const auto it = std::find_if(mounts.rbegin(), mounts.rend(),
                                 [&](const sys::MountEntry& m) { return m.mountPoint == internalDisk; });
    if (it != mounts.rend())
    {
        hal::Volume v;
        v.id = "internal";
        v.label = "INTERNAL";
        v.mountPoint = it->mountPoint;
        v.fileSystem = it->fileSystem;
        v.readOnly = (',' + it->options + ',').find(",ro,") != std::string::npos;
        out.push_back(std::move(v));
    }
    for (auto& v : sys::removableVolumes(mounts, {"/media/"}))
    {
        v.system = io::holdsBootStick(v.mountPoint, bootStick);
        out.push_back(std::move(v));
    }
    return out;
}

Imx6Storage::Imx6Storage(const hal::PlatformSettings& settings)
    : inner_(unitPaths(settings)),
      internal_(shared::setting(settings, "internal_disk", "/mnt/emmc")),
      bootStick_(base::os::environment("BOOTMENU_STICK").value_or(""))
{
}

std::vector<hal::Volume> Imx6Storage::volumes()
{
    auto all = inner_.volumes(); // acknowledges the change handle; its first entry is the data volume
    std::vector<hal::Volume> out;
    if (! all.empty())
        out.push_back(std::move(all.front()));
    for (auto& v : unitVolumes(mounts(), internal_, bootStick_))
        out.push_back(std::move(v));
    return out;
}

base::Result<void> Imx6Storage::eject(const std::string& volumeId)
{
    using R = base::Result<void>;
    const auto vols = unitVolumes(mounts(), internal_, bootStick_);
    const auto it = std::find_if(vols.begin(), vols.end(), [&](const hal::Volume& v) { return v.id == volumeId; });
    if (it == vols.end() || ! it->removable)
        return R::failure("Volume not found", volumeId);
    if (it->system)
        return R::failure("The boot stick stays mounted", it->mountPoint);
    syncAll();
    if (::umount2(it->mountPoint.c_str(), 0) != 0)
    {
        const int e = errno;
        return R::failure(e == EBUSY ? "The volume is busy" : "The volume cannot be unmounted",
                          it->mountPoint + ": " + std::strerror(e));
    }
    DECK_LOG_INFO("storage", "USB STOP: %s unmounted", it->mountPoint.c_str());
    return {};
}
} // namespace deck::platform::imx6
