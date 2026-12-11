// The Linux desktop platform (DECK_PLATFORM=linux, plan §13.2): an X11 window with the software or GLES2 surface,
// keyboard + mouse as panel and touch; ALSA (the sound server's "default" or any card), JACK (dlopen) and the
// software devices; ALSA sequencer, raw MIDI and JACK MIDI ports with hot-plug; XDG storage with the removable
// volumes and USB STOP through udisksctl; idle inhibit and the logind shutdown inhibitor over D-Bus (dlopen); CPU
// temperature / frequency from sysfs; real-time through rtkit when the user has no RLIMIT_RTPRIO. The window is a
// Wayland toplevel when WAYLAND_DISPLAY is set, the X11 window otherwise or when Wayland fails (both with the software
// or GLES2 surface). Still to come (P7L): the multi-device hybrid wiring, the virtual panel.
//
// Settings: display=none (no window) | x11 | wayland (default: wayland when WAYLAND_DISPLAY is set),
// window_scale=1|1.6 (window pixels per 800 × 480 point; default: the largest that fits the screen), data_dir=<dir>
// (default XDG data),
// network_interface=<name> (PRO DJ LINK's interface first), realtime=off, rtkit=0, thread_map=…,
// dbus_library=<path>|off, logind=0 (no shutdown inhibitor), and the JACK settings of LinuxAudioSystem.
#pragma once

#include "deck/boards/sp16/keyboard/KeyBindings.h"
#include "deck/hal/Platform.h"
#include "deck/platforms/linux/audio/LinuxAudioSystem.h"
#include "deck/platforms/linux/input/X11Input.h"
#if DECK_WITH_WAYLAND
#include "deck/platforms/linux/input/WaylandInput.h"
#endif
#include "deck/platforms/linux/midi/LinuxMidiSystem.h"
#include "deck/platforms/linux/system/DesktopNetwork.h"
#include "deck/platforms/linux/system/DesktopPower.h"
#include "deck/platforms/linux/system/Rtkit.h"
#include "deck/platforms/shared/input/QueuedPanel.h"
#include "deck/platforms/shared/input/QueuedTouch.h"
#include "deck/platforms/shared/linux/display/X11Window.h"
#include "deck/platforms/shared/linux/system/LinuxStorage.h"
#include "deck/platforms/shared/linux/system/SysfsSensors.h"
#include "deck/platforms/shared/system/DesktopTuning.h"

#include <memory>

namespace deck::platform::linux_desktop
{
using namespace deck::sp16::keyboard; // the SP-16 keyboard emulation: KeyMap, KeyBindings, StripWheel, key codes

class X11Display final : public hal::Display
{
public:
    X11Display(shared::linux_x11::X11Window& window, double scale) : window_(window), scale_(scale) {}
    hal::DisplayMode mode() const noexcept override;
    base::Result<std::unique_ptr<hal::RenderSurface>> createSurface(hal::RenderBackend backend) override;

private:
    shared::linux_x11::X11Window& window_;
    double scale_;
};

class LinuxPlatform final : public hal::Platform
{
public:
    explicit LinuxPlatform(const hal::PlatformSettings& settings);
    ~LinuxPlatform() override;
    // Opens the window (unless display=none). A missing X server is not fatal: the program runs without a screen.
    void openWindow();

    std::string_view id() const noexcept override { return "linux"; }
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
    hal::TouchInput* touch() noexcept override { return display_ ? &touch_ : nullptr; }
    hal::Panel* panel() noexcept override { return &panel_; }
    // KEYBOARD MAP remaps the X11 window's keys (input_); the Wayland window's keyboard is not remappable yet.
    hal::KeyBindings* keyBindings() noexcept override { return input_ ? &keys_ : nullptr; }
    bool pumpEvents() override
    {
        power_.poll(); // logind's shutdown announcement
#if DECK_WITH_WAYLAND
        if (wlInput_)
            return wlInput_->pump();
#endif
        return input_ ? input_->pump() : true;
    }

private:
    bool openX11(double scale);
#if DECK_WITH_WAYLAND
    bool openWayland(double scale, bool forced);
#endif

    hal::PlatformSettings settings_;
    base::threads::ThreadMap map_;
    hal::SystemClock clock_;
    LinuxAudioSystem audio_;
    LinuxMidiSystem midi_;
    shared::linux_sys::LinuxStorage storage_;
    DesktopPower power_;
    shared::linux_sys::SysfsSensors sensors_;
    DesktopNetwork network_;
    std::unique_ptr<RtkitBroker> rtkit_; // real-time through rtkit when the process has no rights of its own
    shared::DesktopTuning tuning_;
    shared::QueuedPanel panel_;
    shared::QueuedTouch touch_;
    std::unique_ptr<shared::linux_x11::X11Window> window_;
#if DECK_WITH_WAYLAND
    std::unique_ptr<WaylandWindow> wlWindow_;
#endif
    std::unique_ptr<hal::Display> display_; // on window_ or wlWindow_
    KeyBindings keys_; // KEYBOARD MAP: the keyboard's remap layer (before input_, which refers to it)
    std::unique_ptr<X11Input> input_;
#if DECK_WITH_WAYLAND
    std::unique_ptr<WaylandInput> wlInput_;
#endif
    std::string windowNote_;
    double scale_ = 1;
};

// This backend's own factory: hal::createPlatform() calls it, and a test may create it next to another platform.
// The caller sets the app identity first (hal::setAppIdentity).
base::Result<std::unique_ptr<hal::Platform>> create(const hal::PlatformSettings& settings);
} // namespace deck::platform::linux_desktop
