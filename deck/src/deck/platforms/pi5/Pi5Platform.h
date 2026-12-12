// The Raspberry Pi 5 (DECK_PLATFORM=pi5): an appliance without a desktop session. The Linux desktop's audio, MIDI,
// storage, sensors, power and network (platforms/linux, platforms/shared/linux) with the Pi's own screen and inputs:
//
//   display   DRM/KMS, full screen (KmsDisplay; display=none: no screen). Under the Pi OS desktop use the linux
//             platform instead (DECK_PLATFORM=linux builds and runs on the Pi's aarch64 as is).
//   input     evdev: the touch screen, keyboards as the SP-16 surface (sp16::keyboard), the power button as POWER;
//             GPIO buttons (gpio_buttons=…) as any SP-16 control
//   MIDI      ALSA, JACK, DIN on the UARTs of midi_uart=…
//   tuning    the core map of Pi5Board.h (audio on core 3, its DSP helper on core 1)
#pragma once

#include "deck/boards/sp16/keyboard/KeyBindings.h"
#include "deck/boards/sp16/keyboard/KeyMap.h"
#include "deck/hal/Clock.h"
#include "deck/hal/Platform.h"
#include "deck/platforms/linux/audio/LinuxAudioSystem.h"
#include "deck/platforms/linux/system/DesktopNetwork.h"
#include "deck/platforms/linux/system/DesktopPower.h"
#include "deck/platforms/linux/system/Rtkit.h"
#include "deck/platforms/pi5/display/KmsDisplay.h"
#include "deck/platforms/shared/linux/input/Evdev.h"
#include "deck/platforms/pi5/io/GpioButtons.h"
#include "deck/platforms/pi5/midi/Pi5MidiSystem.h"
#include "deck/platforms/shared/input/QueuedPanel.h"
#include "deck/platforms/shared/input/QueuedTouch.h"
#include "deck/platforms/shared/linux/system/LinuxStorage.h"
#include "deck/platforms/shared/linux/system/SysfsSensors.h"
#include "deck/platforms/shared/system/DesktopTuning.h"

#include <memory>
#include <string>
#include <vector>

namespace deck::platform::pi5
{
// The desktop's tuning (real-time priorities, memory locking) with the Pi's core map.
class Pi5Tuning final : public hal::SystemTuning
{
public:
    explicit Pi5Tuning(const hal::PlatformSettings& settings) : desktop_(settings) {}
    base::threads::ThreadMap threadMap() const override;
    hal::TuningReport apply(base::threads::ThreadMap& map) override { return desktop_.apply(map); }
    void restore() noexcept override { desktop_.restore(); }

private:
    shared::DesktopTuning desktop_;
};

// The power button and the screen's backlight on top of the desktop's idle and shutdown inhibitors.
class Pi5Power final : public hal::Power
{
public:
    Pi5Power(std::string dbusLibrary, bool logind) : desktop_(std::move(dbusLibrary), logind) {}
    void setDisplay(hal::Display* display) noexcept { display_ = display; }
    void setScreenDimmed(bool on) override
    {
        if (display_ != nullptr)
            display_->setBacklight(on ? 0.1f : 1.0f);
    }
    void inhibitIdle(bool on) override { desktop_.inhibitIdle(on); }
    void poll() { desktop_.poll(); }
    const linux_desktop::dbus::DBusApi* api() { return desktop_.api(); }

private:
    linux_desktop::DesktopPower desktop_;
    hal::Display* display_ = nullptr;
};

class Pi5Platform final : public hal::Platform
{
public:
    explicit Pi5Platform(const hal::PlatformSettings& settings);
    ~Pi5Platform() override;

    std::string_view id() const noexcept override { return "pi5"; }
    std::string describe() const override;
    hal::Capabilities caps() const noexcept override;
    const hal::BoardProfile& board() const noexcept override;

    hal::Clock& clock() noexcept override { return clock_; }
    hal::AudioSystem& audio() noexcept override { return audio_; }
    hal::MidiSystem& midi() noexcept override { return midi_; }
    hal::Storage& storage() noexcept override { return storage_; }
    hal::Power& power() noexcept override { return power_; }
    hal::Sensors& sensors() noexcept override { return sensors_; }
    hal::SystemTuning& tuning() noexcept override { return tuning_; }
    hal::Network* network() noexcept override { return &network_; }
    base::threads::ThreadMap& threadMap() noexcept override { return map_; }
    hal::Display* display() noexcept override { return display_.get(); }
    hal::TouchInput* touch() noexcept override { return input_.hasTouch() ? &touch_ : nullptr; }
    hal::Panel* panel() noexcept override { return &panel_; }
    hal::KeyBindings* keyBindings() noexcept override { return input_.hasKeyboard() ? &keys_ : nullptr; }
    bool pumpEvents() override;

private:
    hal::PlatformSettings settings_;
    base::threads::ThreadMap map_;
    hal::SystemClock clock_;
    linux_desktop::LinuxAudioSystem audio_;
    Pi5MidiSystem midi_;
    shared::linux_sys::LinuxStorage storage_;
    Pi5Power power_;
    shared::linux_sys::SysfsSensors sensors_;
    linux_desktop::DesktopNetwork network_;
    std::unique_ptr<linux_desktop::RtkitBroker> rtkit_;
    Pi5Tuning tuning_;
    std::string displayNote_; // before display_: openDisplay() writes it
    std::unique_ptr<KmsDisplay> display_;
    shared::QueuedPanel panel_;
    shared::QueuedTouch touch_;
    sp16::keyboard::KeyBindings keys_;
    sp16::keyboard::KeyMap keyMap_;
    shared::linux_input::EvdevInput input_;
    GpioButtons buttons_;
    std::string buttonsNote_;
    unsigned mods_ = 0;
    std::vector<hal::TouchEvent> touches_;
    std::vector<shared::linux_input::EvdevKey> keysIn_;
    std::vector<hal::ControlEvent> events_;
};

// This backend's own factory: hal::createPlatform() calls it, and a test may create it next to another platform.
// The caller sets the app identity first (hal::setAppIdentity).
base::Result<std::unique_ptr<hal::Platform>> create(const hal::PlatformSettings& settings);
} // namespace deck::platform::pi5
