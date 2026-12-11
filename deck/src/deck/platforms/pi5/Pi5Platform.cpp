#include "deck/platforms/pi5/Pi5Platform.h"

#include "deck/base/Log.h"
#include "deck/boards/sp16/Controls.h"
#include "deck/hal/App.h"
#include "deck/os/Thread.h"
#include "deck/os/Time.h"
#include "deck/platforms/pi5/boards/Pi5Board.h"
#include "deck/platforms/shared/Settings.h"
#include "deck/platforms/shared/system/BasicStorage.h"

#include <charconv>

namespace deck::platform::pi5
{
namespace
{
std::vector<std::string> list(const std::string& text)
{
    std::vector<std::string> out;
    std::string::size_type at = 0;
    while (at <= text.size())
    {
        const auto comma = text.find(',', at);
        const auto item = text.substr(at, comma == std::string::npos ? std::string::npos : comma - at);
        if (! item.empty())
            out.push_back(item);
        if (comma == std::string::npos)
            break;
        at = comma + 1;
    }
    return out;
}

// "1280x720" → 1280, 720; anything else → 0, 0.
std::pair<int, int> size(const std::string& text)
{
    const auto x = text.find('x');
    int w = 0, h = 0;
    if (x == std::string::npos || std::from_chars(text.data(), text.data() + x, w).ec != std::errc {} ||
        std::from_chars(text.data() + x + 1, text.data() + text.size(), h).ec != std::errc {})
        return {0, 0};
    return {w, h};
}

std::unique_ptr<KmsDisplay> openDisplay(const hal::PlatformSettings& settings, std::string& note)
{
    if (shared::setting(settings, "display", "kms") == "none")
    {
        note = "no screen (display=none)";
        return nullptr;
    }
    const auto [w, h] = size(shared::setting(settings, "display_mode"));
    auto d = KmsDisplay::open(shared::setting(settings, "drm_device"), w, h);
    if (! d)
    {
        note = d.error().message + " (" + d.error().detail + ")";
        return nullptr;
    }
    note = d.value()->describe();
    return std::move(d.value());
}

hal::Size screen(const KmsDisplay* d)
{
    return d != nullptr ? d->mode().size : hal::Size {kPi5Board.screenWidth, kPi5Board.screenHeight};
}
} // namespace

base::threads::ThreadMap Pi5Tuning::threadMap() const
{
    return pi5ThreadMap();
}

Pi5Platform::Pi5Platform(const hal::PlatformSettings& settings)
    : settings_(settings), map_(pi5ThreadMap()), audio_(map_, settings),
      midi_(&audio_, list(shared::setting(settings, "midi_uart"))),
      storage_(shared::xdgPaths(shared::setting(settings, "data_dir"))),
      power_(shared::setting(settings, "dbus_library"), shared::settingBool(settings, "logind", true)),
      network_(shared::setting(settings, "network_interface")), tuning_(settings),
      display_(openDisplay(settings, displayNote_)), panel_(hal::PanelCaps {}, sp16::padIndex),
      input_(shared::setting(settings, "input_dir", "/dev/input"), screen(display_.get()).width,
             screen(display_.get()).height)
{
    power_.setDisplay(display_.get());
    keyMap_.setResolver(&keys_);
    if (shared::settingBool(settings, "realtime", true) && shared::settingBool(settings, "rtkit", true) &&
        ! base::os::realtimeByOwnRights())
    {
        rtkit_ = std::make_unique<linux_desktop::RtkitBroker>(power_.api());
        if (! rtkit_->install())
            rtkit_.reset();
    }
    std::string bad;
    const auto specs = parseGpioButtons(shared::setting(settings, "gpio_buttons"), bad);
    if (! bad.empty())
        buttonsNote_ = "gpio_buttons: not understood: " + bad;
    if (! specs.empty())
        buttons_.open(specs, buttonsNote_);
}

Pi5Platform::~Pi5Platform() = default;

bool Pi5Platform::pumpEvents()
{
    power_.poll();
    const std::int64_t now = base::os::monotonicNs();
    touches_.clear();
    keysIn_.clear();
    events_.clear();
    input_.pump(now, touches_, keysIn_);
    for (const auto& t : touches_)
        touch_.inject(t);
    for (const auto& k : keysIn_)
    {
        if (k.power) // the power button is the board's POWER key
        {
            if (! k.repeat)
                events_.push_back({k.down ? hal::ControlEvent::Kind::Press : hal::ControlEvent::Kind::Release,
                                   sp16::Control::Power, 0, hal::kSourcePanel, now});
            continue;
        }
        if (k.mods != mods_)
        {
            mods_ = k.mods;
            keyMap_.modifiers(mods_, now, events_);
        }
        if (k.code != 0)
            keyMap_.key(k.code, mods_, k.down, k.repeat, now, events_);
    }
    buttons_.pump(now, events_);
    for (const auto& e : events_)
        panel_.inject(e);
    return true;
}

std::string Pi5Platform::describe() const
{
    std::string out = "Raspberry Pi 5: audio ALSA; screen " + displayNote_;
    out += std::string("; touch ") + (input_.hasTouch() ? "yes" : "no") + ", keyboard " +
           (input_.hasKeyboard() ? "yes" : "no");
    if (! input_.note().empty())
        out += " (" + input_.note() + ")";
    if (! buttons_.empty() || ! buttonsNote_.empty())
        out += "; GPIO buttons" + (buttonsNote_.empty() ? std::string() : " (" + buttonsNote_ + ")");
    out += "; data " + storage_.paths().data;
    return out;
}

hal::Capabilities Pi5Platform::caps() const noexcept
{
    hal::Capabilities c;
    c.keyboard = input_.hasKeyboard();
    c.usbHost = true;
    c.multiDevice = true;
    c.backlight = display_ != nullptr;
    c.safeEject = true;
    c.network = true;
    return c;
}

const hal::BoardProfile& Pi5Platform::board() const noexcept
{
    return kPi5Board;
}
base::Result<std::unique_ptr<hal::Platform>> create(const hal::PlatformSettings& settings)
{
    return std::unique_ptr<hal::Platform>(std::make_unique<Pi5Platform>(settings));
}
} // namespace deck::platform::pi5

namespace deck::hal
{
base::Result<std::unique_ptr<Platform>> createPlatform(const AppIdentity& app, const PlatformSettings& settings)
{
    setAppIdentity(app);
    return platform::pi5::create(settings);
}
} // namespace deck::hal
