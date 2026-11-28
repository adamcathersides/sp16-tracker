#include "platform/imx6/Imx6Platform.h"

#include "base/os/Time.h"
#include "platform/imx6/boards/Sp16Board.h"
#include "platform/shared/Settings.h"

#include <algorithm>
#include <cstdlib>

namespace platform::imx6
{
namespace
{
std::unique_ptr<io::PanelLink> makePanel(const hal::PlatformSettings& s, const base::threads::ThreadMap& map,
                                         Imx6Tuning& tuning)
{
    if (! shared::settingBool(s, "panel", true))
        return nullptr;
    io::PanelLinkOptions o;
    o.decoder.powerActiveLow = shared::setting(s, "power_key") != "high";
    // The driver's transfer kthread exists once its timer runs: beside the panel thread.
    o.afterStart = [&tuning, &map] { (void) tuning.pinInputDriverThreads(map[base::threads::Role::Panel].cores); };
    return std::make_unique<io::PanelLink>(map, std::move(o));
}

std::unique_ptr<io::CdcStrip> makeStrip(const hal::PlatformSettings& s, const base::threads::ThreadMap& map,
                                        Imx6Tuning& tuning)
{
    if (! shared::settingBool(s, "strip", true))
        return nullptr;
    return std::make_unique<io::CdcStrip>(map, io::kStripDevice, &io::systemIoctl, -1, [&tuning, &map]
                                          { (void) tuning.pinInputDriverThreads(map[base::threads::Role::Strip].cores); });
}

float brightnessOf(const hal::PlatformSettings& s)
{
    const auto text = shared::setting(s, "brightness", "1");
    return std::clamp(static_cast<float>(std::strtod(text.c_str(), nullptr)), 0.0f, 1.0f);
}
} // namespace

bool UnitTouch::pop(hal::TouchEvent& out) noexcept
{
    if (panel_ != nullptr && panel_->touch().pop(out))
        return true;
    if (! display_.nextPointer(out))
        return false;
    out.finger = 0;
    out.timeNs = base::os::monotonicNs();
    return true;
}

void UnitTouch::setCalibration(const hal::TouchCalibration& c)
{
    if (panel_ != nullptr)
        panel_->touch().setCalibration(c);
}

Imx6Platform::Imx6Platform(const hal::PlatformSettings& settings)
    : settings_(settings), map_(base::threads::unitThreadMap()), tuning_(settings), audio_(map_, settings),
      storage_(settings), display_(settings), panel_(makePanel(settings, map_, tuning_)),
      strip_(makeStrip(settings, map_, tuning_)), power_(panel_.get(), storage_, &display_, brightnessOf(settings)), touch_(panel_.get(), display_)
{
}

Imx6Platform::~Imx6Platform()
{
    if (strip_)
        strip_->stop();
    if (panel_)
        panel_->stop();
    display_.restore();
    tuning_.restore();
}

std::string Imx6Platform::describe() const
{
    return "imx6 (SP-16): " + audio_.describe() + "; display " + display_.describe() + "; panel " +
           (panel_ ? panel_->describe() : std::string("off")) + "; strip " + (strip_ ? io::kStripDevice : "off") +
           "; data " + storage_.paths().data;
}

hal::Capabilities Imx6Platform::caps() const noexcept
{
    hal::Capabilities c;
    c.lamps = panel_ != nullptr;
    c.analogLoop = boards::kSp16.analogLoop;
    c.touchCalibration = panel_ != nullptr;
    c.massStorage = true;
    c.usbHost = true;
    c.hardwareMidiThru = true;
    c.multiDevice = true;
    c.standby = panel_ != nullptr;
    c.backlight = display_.hasBacklight();
    c.safeEject = true;
    c.network = true;
    return c;
}

const hal::BoardProfile& Imx6Platform::board() const noexcept { return boards::kSp16; }
} // namespace platform::imx6

namespace hal
{
base::Result<std::unique_ptr<Platform>> createPlatform(const PlatformSettings& settings)
{
    return std::unique_ptr<Platform>(std::make_unique<platform::imx6::Imx6Platform>(settings));
}
} // namespace hal
