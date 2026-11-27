// Audio devices of a Linux desktop (plan §13.2): the sound server through ALSA's "default" PCM, every ALSA card's
// PCMs by card id ("alsa:hw:CARD=USB,DEV=0"), and the software devices (null, offline, file:<path>). Hot-plug through the
// kernel's "sound" uevents. JACK and the multi-device hybrid arrive with P7L.
#pragma once

#include "base/threads/ThreadMap.h"
#include "hal/Audio.h"
#include "platform/shared/linux/system/Uevent.h"

namespace platform::linux_desktop
{
class LinuxAudioSystem final : public hal::AudioSystem
{
public:
    explicit LinuxAudioSystem(const base::threads::ThreadMap& map) : map_(map), watch_({"sound"}) {}
    std::vector<hal::AudioDeviceInfo> list() override;
    base::Result<std::unique_ptr<hal::AudioDevice>> open(const hal::AudioRequest& request) override;
    int changeHandle() const noexcept override { return watch_.handle(); }
    std::uint64_t changeCount() noexcept override { return watch_.count(); }

private:
    const base::threads::ThreadMap& map_;
    shared::linux_sys::HotplugWatch watch_; // sound cards plugged and unplugged
};
} // namespace platform::linux_desktop
