#include "deck/platforms/sp16/Imx6Platform.h"

#include "deck/base/Log.h"
#include "deck/os/File.h"
#include "deck/os/Process.h"
#include "deck/os/Time.h"
#include "deck/platforms/shared/Settings.h"
#include "deck/platforms/sp16/boards/Djs1000Board.h"
#include "deck/platforms/sp16/boards/Sp16Board.h"
#include "deck/platforms/sp16/io/TouchCalibrationFile.h"

#include <algorithm>
#include <cstdlib>
#include <filesystem>
#include <span>

namespace deck::platform::imx6
{
namespace
{
std::unique_ptr<io::PanelLink> makePanel(const hal::PlatformSettings& s, const base::threads::ThreadMap& map,
                                         Imx6Tuning& tuning, io::Unit unit, std::atomic<float>& phonesLevel,
                                         const std::atomic<bool>& audioLive)
{
    if (! shared::settingBool(s, "panel", true))
        return nullptr;
    io::PanelLinkOptions o;
    o.decoder.unit = unit;
    if (unit == io::Unit::Djs1000)
    {
        o.phonesLevel = &phonesLevel;
        o.audioLive = &audioLive;
    }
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

} // namespace

UnitTouch::UnitTouch(io::PanelLink* panel, Imx6Display& display, std::string configDir)
    : panel_(panel), display_(display), file_(std::move(configDir) + "/" + io::kTouchCalibrationFile),
      current_(io::factoryTouchCalibration())
{
    auto bytes = base::os::readFile(file_, 4096);
    if (! bytes)
    {
        note_ = "touch: factory calibration";
        return;
    }
    const std::string text(reinterpret_cast<const char*>(bytes.value().data()), bytes.value().size());
    if (const auto c = io::parseTouchCalibration(text); c && panel_ != nullptr)
    {
        panel_->touch().setCalibration(*c);
        current_ = *c;
        note_ = "touch: calibration from " + file_;
    }
    else
        note_ = "touch: factory calibration (" + file_ + " ignored)";
}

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
    if (panel_ == nullptr)
        return;
    panel_->touch().setCalibration(c);
    current_ = c;
    // Written aside, synced, then renamed over the old file: a power cut leaves the old calibration or the new one.
    const auto text = io::formatTouchCalibration(c);
    const std::string temp = file_ + ".new";
    auto r = base::os::writeFileSynced(temp, std::as_bytes(std::span(text.data(), text.size())));
    if (r)
        r = base::os::replaceFile(temp, file_);
    if (r)
        r = base::os::syncDirectory(file_.substr(0, file_.rfind('/')));
    if (! r)
        DECK_LOG_WARN("touch", "calibration not saved: %s (%s)", r.error().message.c_str(), r.error().detail.c_str());
}

Imx6Platform::Imx6Platform(const hal::PlatformSettings& settings, io::Unit unit)
    : unit_(unit), settings_(settings), map_(boards::unitThreadMap()), tuning_(settings),
      audio_(map_, settings, unit_, &phonesLevel_, &audioLive_), storage_(settings), display_(settings),
      panel_(makePanel(settings, map_, tuning_, unit_, phonesLevel_, audioLive_)),
      strip_(makeStrip(settings, map_, tuning_)), power_(panel_.get(), &display_),
      touch_(panel_.get(), display_, storage_.paths().config), unitPanel_(panel_.get())
{
    // A USB computer keyboard (0.2.2): the SP-16's key map (the DJS-1000 has its own controls, no map).
    // Not under X (the emulator on a desktop: the desktop's own keyboards are not the unit's).
    if (unit_ == io::Unit::Sp16 && panel_ != nullptr && ! display_.onX11() && shared::settingBool(settings, "keyboard", true))
    {
        keyMap_.setResolver(&keys_);
        input_ = std::make_unique<shared::linux_input::EvdevInput>(shared::setting(settings, "input_dir", "/dev/input"),
                                                                   board().screenWidth, board().screenHeight);
        keyboards_ = input_->keyboards();
        if (keyboards_ > 0)
            DECK_LOG_INFO("input", "USB keyboard: %d found", keyboards_);
    }
    // brightness=<0…1>: the backlight at start; without it the system's level stays.
    if (const auto b = shared::setting(settings, "brightness"); ! b.empty())
        display_.setBacklight(static_cast<float>(std::strtod(b.c_str(), nullptr)));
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

bool Imx6Platform::pumpEvents()
{
    if (input_ == nullptr)
        return true;
    const std::int64_t now = base::os::monotonicNs();
    if (now - scannedNs_ >= 2'000'000'000LL) // hot-plugging: a keyboard plugged in or out while running
    {
        scannedNs_ = now;
        if (input_->rescan() && input_->keyboards() != keyboards_)
        {
            keyboards_ = input_->keyboards();
            DECK_LOG_INFO("input", "USB keyboard: %d connected", keyboards_);
            if (mods_ != 0) // a modifier held on a keyboard that went: let go of it
            {
                mods_ = 0;
                events_.clear();
                keyMap_.modifiers(mods_, now, events_);
                for (const auto& e : events_)
                    unitPanel_.inject(e);
            }
        }
    }
    touches_.clear();
    keysIn_.clear();
    events_.clear();
    input_->pump(now, touches_, keysIn_); // touches: the unit's own touch screen comes over the panel link
    for (const auto& k : keysIn_)
    {
        if (k.power)
            continue; // the unit's POWER key is the panel's
        if (k.mods != mods_)
        {
            mods_ = k.mods;
            keyMap_.modifiers(mods_, now, events_);
        }
        if (k.code != 0)
            keyMap_.key(k.code, mods_, k.down, k.repeat, now, events_);
    }
    for (auto e : events_)
    {
        e.source = hal::kSourceKeyboard;
        unitPanel_.inject(e);
    }
    return true;
}

std::string Imx6Platform::describe() const
{
    return "sp16 (i.MX6Q, " + std::string(board().name) + "): " + audio_.describe() + "; display " +
           display_.describe() + "; panel " + (panel_ ? panel_->describe() : std::string("off")) + "; strip " +
           (strip_ ? io::kStripDevice : "off") + "; " + touch_.note() + "; keyboard " +
           (input_ == nullptr ? std::string("off") : std::to_string(input_->keyboards())) + "; data " +
           storage_.paths().data;
}

hal::Capabilities Imx6Platform::caps() const noexcept
{
    hal::Capabilities c;
    c.lamps = panel_ != nullptr;
    c.analogLoop = board().analogLoop;
    c.touchCalibration = panel_ != nullptr;
    c.massStorage = true;
    c.usbHost = true;
    c.hardwareMidiThru = true;
    c.multiDevice = true;
    c.standby = panel_ != nullptr;
    c.backlight = display_.hasBacklight();
    c.safeEject = true;
    c.network = true;
    c.keyboard = input_ != nullptr && input_->hasKeyboard();
    return c;
}

const hal::BoardProfile& Imx6Platform::board() const noexcept
{
    return unit_ == io::Unit::Djs1000 ? boards::kDjs1000 : boards::kSp16;
}

base::Result<std::unique_ptr<hal::Platform>> create(const hal::PlatformSettings& settings)
{
    // One build drives the SP-16 and the DJS-1000 (io/Unit.h): the unit= setting, the boot menu's BOOTMENU_UNIT, else
    // the stock DJS-1000 program on the system. Any other unit ends here, before the panel is touched.
    std::error_code ec;
    const auto setting = shared::setting(settings, "unit");
    const auto menuUnit = base::os::environment("BOOTMENU_UNIT").value_or("");
    const auto unit = io::unitFrom(setting, menuUnit, std::filesystem::exists(io::kDjsStockProgram, ec));
    if (! unit)
        return base::Result<std::unique_ptr<hal::Platform>>::failure("This build runs on the SP-16 and the DJS-1000",
                                                                      "unit " + (setting.empty() ? menuUnit : setting));
    return std::unique_ptr<hal::Platform>(std::make_unique<Imx6Platform>(settings, *unit));
}
} // namespace deck::platform::imx6

namespace deck::hal
{
base::Result<std::unique_ptr<Platform>> createPlatform(const AppIdentity& app, const PlatformSettings& settings)
{
    setAppIdentity(app);
    return platform::imx6::create(settings);
}
} // namespace deck::hal
