#include "platforms/headless/HeadlessPlatform.h"

#include "deck/boards/sp16/Board.h"
#include "deck/hal/App.h"
#include "deck/os/Paths.h"
#include "platforms/shared/Settings.h"
#include "platforms/shared/audio/SoftwareDevices.h"
#include "platforms/shared/system/VirtualClock.h"

namespace deck::platform::headless
{
namespace
{
constexpr hal::BoardProfile kBoard {
    "headless", "Headless",
    sp16::bit(sp16::OutputPort::Main) | sp16::bit(sp16::OutputPort::Out34) | sp16::bit(sp16::OutputPort::Out56) |
        sp16::bit(sp16::OutputPort::Out78) | sp16::bit(sp16::OutputPort::Phones),
    sp16::bit(sp16::InputPort::LineIn), false, sp16::kScreenWidth, sp16::kScreenHeight};
} // namespace

std::vector<hal::AudioDeviceInfo> HeadlessAudioSystem::list() { return shared::softwareDevices(); }

base::Result<std::unique_ptr<hal::AudioDevice>> HeadlessAudioSystem::open(const hal::AudioRequest& request)
{
    return shared::openSoftwareDevice(request, map_);
}

HeadlessPlatform::HeadlessPlatform(const hal::PlatformSettings& settings)
    : settings_(settings), map_(base::threads::desktopThreadMap()),
      clock_(shared::setting(settings, "clock") == "virtual"
                 ? std::unique_ptr<hal::Clock>(std::make_unique<shared::VirtualClock>())
                 : std::unique_ptr<hal::Clock>(std::make_unique<hal::SystemClock>())),
      audio_(map_),
      storage_(shared::rootedPaths(
          shared::setting(settings, "data_root", base::os::tempDirectory() + "/" + hal::appIdentity().id + "-headless"))),
      tuning_(settings)
{
    if (shared::setting(settings, "display") == "offscreen")
        display_ = std::make_unique<shared::MemoryDisplay>(hal::Size {kBoard.screenWidth, kBoard.screenHeight});
}

std::string HeadlessPlatform::describe() const
{
    return std::string("headless (") + (display_ ? "offscreen display" : "no display") + ", data " +
           storage_.paths().data + ")";
}

hal::Capabilities HeadlessPlatform::caps() const noexcept
{
    hal::Capabilities c;
    c.multiDevice = true;
    return c;
}

const hal::BoardProfile& HeadlessPlatform::board() const noexcept { return kBoard; }
} // namespace deck::platform::headless

namespace deck::hal
{
base::Result<std::unique_ptr<Platform>> createPlatform(const AppIdentity& app, const PlatformSettings& settings)
{
    setAppIdentity(app);
    return std::unique_ptr<Platform>(std::make_unique<platform::headless::HeadlessPlatform>(settings));
}
} // namespace deck::hal
