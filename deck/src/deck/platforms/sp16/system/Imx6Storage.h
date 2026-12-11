// The unit's storage (plan §13.1): the data volume /root/data (our directory there), the internal disk /mnt/emmc
// ("INTERNAL", the stock application's library; not removable) and the USB sticks the system mounts under /media
// (/media/usb1 …). The mount table and its change handle are the shared LinuxStorage's; USB STOP is a sync and an
// unmount here (no udisks on the unit). The boot menu's own stick (BOOTMENU_STICK) is a system volume and is never
// unmounted: it holds the menu, its log and the app's data folder.
//
// Temp files go to <id>.tmp on the boot menu's RAM disk /tmp/bootmenu/run (128 MB) when it is mounted: the unit's
// own /tmp is a few MB shared with the system, and filling it starves the system's services.
//
// Settings: data_dir=<dir> (default /root/data/<id>), internal_disk=<dir> (default /mnt/emmc), temp_dir=<dir>. <id> is the boot menu's
// id for the program file (BOOTMENU_APP_ID, its name on the stick without .bin/.elf/.app/.enc), else the app id
// (hal::appIdentity): the folder the menu creates in <stick>/<id>-data/, which it binds over /root/data (the boot
// menu's docs/apps.md).
#pragma once

#include "deck/hal/Platform.h"
#include "deck/platforms/shared/linux/system/LinuxStorage.h"

#include <string>
#include <vector>

namespace deck::platform::imx6
{
// The temp folder: on the boot menu's RAM disk when it is one, else /tmp/<id>.
std::string unitTempFolder(const std::string& id, bool runStageIsRam);

// Pure (tested): the volumes of the unit from its mount table; the one holding `bootStick` is a system volume.
std::vector<hal::Volume> unitVolumes(const std::vector<shared::linux_sys::MountEntry>& mounts,
                                     const std::string& internalDisk, const std::string& bootStick = {});

class Imx6Storage final : public hal::Storage
{
public:
    explicit Imx6Storage(const hal::PlatformSettings& settings);
    hal::StoragePaths paths() const override { return inner_.paths(); }
    std::vector<hal::Volume> volumes() override;
    int changeHandle() const noexcept override { return inner_.changeHandle(); }
    base::Result<void> eject(const std::string& volumeId) override;
    void syncAll() noexcept override { inner_.syncAll(); }

private:
    shared::linux_sys::LinuxStorage inner_;
    std::string internal_, bootStick_;
};
} // namespace deck::platform::imx6
