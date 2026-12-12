// The SP-16 (DECK_PLATFORM=sp16, plan §13.1; also the sp16 emulator through its LD_PRELOAD shim): the panel and the LCD
// touch over the panel link, the touch strip, the internal codecs (CodecGroup) and USB audio interfaces, the DIN and
// USB-B MIDI ports and USB MIDI devices, the unit's storage, power (HardMute), the sysfs sensors, the unit's
// core map with IRQ and kthread pinning, and the LCD (Vivante GLES2 or soft RGB565).
//
// Settings (besides those of Imx6AudioSystem, Imx6Display, Imx6Storage and Imx6Tuning): panel=0 (no panel link),
// strip=0, power_key=high (the emulator's POWER bit reads 1 when pressed), brightness=<0…1> (the backlight at
// start; default: the system's level), keyboard=0 (no USB computer keyboard), input_dir=<dir> (default /dev/input).
//
// A USB computer keyboard (0.2.2, the SP-16 only; through a hub next to the stick on the unit's USB host port): its
// keys become the panel's controls through sp16::keyboard::KeyMap — the desktop app's key map, remappable on the
// KEYBOARD MAP page — read from evdev (shared/linux/input/Evdev.h), the devices rescanned every 2 s (plug in / out
// while running). They reach the app as panel events (UnitPanel: the link's events and the keyboard's).
#pragma once

#include "deck/boards/sp16/keyboard/KeyBindings.h"
#include "deck/boards/sp16/keyboard/KeyMap.h"
#include "deck/hal/Platform.h"
#include "deck/platforms/shared/linux/input/Evdev.h"
#include "deck/platforms/shared/linux/system/SysfsSensors.h"
#include "deck/platforms/sp16/audio/Imx6AudioSystem.h"
#include "deck/platforms/sp16/display/Imx6Display.h"
#include "deck/platforms/sp16/io/CdcStrip.h"
#include "deck/platforms/sp16/io/PanelLink.h"
#include "deck/platforms/sp16/midi/Imx6MidiSystem.h"
#include "deck/platforms/sp16/system/Imx6Power.h"
#include "deck/platforms/sp16/system/Imx6Storage.h"
#include "deck/platforms/sp16/system/Imx6Tuning.h"

#include <deque>
#include <memory>
#include <vector>

namespace deck::platform::imx6
{
// The touch screen: the panel frame's touch, and under an X server the window's pointer too (the emulator's touch).
// The calibration is kept in <config>/touch-calibration (io/TouchCalibrationFile.h): applied at start, written on
// every setCalibration().
class UnitTouch final : public hal::TouchInput
{
public:
    UnitTouch(io::PanelLink* panel, Imx6Display& display, std::string configDir);
    bool pop(hal::TouchEvent& out) noexcept override;
    void setCalibration(const hal::TouchCalibration& c) override;
    std::optional<hal::TouchCalibration> calibration() const override
    {
        return panel_ != nullptr ? std::optional(current_) : std::nullopt;
    }
    bool present() const noexcept { return panel_ != nullptr || display_.onX11(); }
    const std::string& note() const noexcept { return note_; }

private:
    io::PanelLink* panel_;
    Imx6Display& display_;
    std::string file_, note_;
    hal::TouchCalibration current_; // the panel's map: the factory one, the saved one, or the last set
};

// The panel the app sees: the panel link (pads, keys, knobs, lamps) plus a USB keyboard's events, queued by
// Imx6Platform::pumpEvents on the UI thread (the thread that pops). Lamps and the rest go to the link.
class UnitPanel final : public hal::Panel
{
public:
    explicit UnitPanel(io::PanelLink* link) noexcept : link_(link) {}
    hal::PanelCaps caps() const noexcept override { return link_ != nullptr ? link_->caps() : hal::PanelCaps {}; }
    base::Result<void> start(hal::TriggerSink* triggers) override
    {
        return link_ != nullptr ? link_->start(triggers) : base::Result<void> {};
    }
    void stop() override
    {
        if (link_ != nullptr)
            link_->stop();
    }
    bool pop(hal::ControlEvent& out) noexcept override
    {
        if (! keys_.empty())
        {
            out = keys_.front();
            keys_.pop_front();
            return true;
        }
        return link_ != nullptr && link_->pop(out);
    }
    void setLamp(hal::Control c, hal::Rgb rgb, std::uint8_t level) noexcept override
    {
        if (link_ != nullptr)
            link_->setLamp(c, rgb, level);
    }
    void commitLamps() noexcept override
    {
        if (link_ != nullptr)
            link_->commitLamps();
    }
    void hardMute(bool on) noexcept override
    {
        if (link_ != nullptr)
            link_->hardMute(on);
    }
    void setPadCurve(int threshold, int sensitivity) noexcept override
    {
        if (link_ != nullptr)
            link_->setPadCurve(threshold, sensitivity);
    }
    void inject(const hal::ControlEvent& e) { keys_.push_back(e); } // [ui]

private:
    io::PanelLink* link_;
    std::deque<hal::ControlEvent> keys_;
};

class Imx6Platform final : public hal::Platform
{
public:
    // `unit`: the SP-16 or the DJS-1000 (io/Unit.h; create() detects it).
    explicit Imx6Platform(const hal::PlatformSettings& settings, io::Unit unit = io::Unit::Sp16);
    ~Imx6Platform() override;

    std::string_view id() const noexcept override { return "sp16"; }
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
    hal::Display* display() noexcept override { return &display_; }
    hal::TouchInput* touch() noexcept override { return touch_.present() ? &touch_ : nullptr; }
    hal::Panel* panel() noexcept override { return panel_ != nullptr ? &unitPanel_ : nullptr; }
    // The keyboard's bindings: always there on the SP-16 (a keyboard may be plugged in any time; the app keeps the map).
    hal::KeyBindings* keyBindings() noexcept override { return input_ != nullptr ? &keys_ : nullptr; }
    bool pumpEvents() override;
    hal::Strip* strip() noexcept override { return strip_.get(); }

private:
    io::Unit unit_;
    std::atomic<float> phonesLevel_ {0.25f}; // DJS-1000: its front headphone knob, from the panel to the audio thread
    std::atomic<bool> audioLive_ {false};    // DJS-1000: an audio stream runs (the panel unmutes the outputs)
    hal::PlatformSettings settings_;
    base::threads::ThreadMap map_;
    hal::SystemClock clock_;
    Imx6Tuning tuning_;
    Imx6AudioSystem audio_;
    Imx6MidiSystem midi_;
    Imx6Storage storage_;
    shared::linux_sys::SysfsSensors sensors_;
    hal::Network network_;
    Imx6Display display_;
    std::unique_ptr<io::PanelLink> panel_;
    std::unique_ptr<io::CdcStrip> strip_;
    Imx6Power power_;
    UnitTouch touch_;
    UnitPanel unitPanel_;
    // A USB computer keyboard (the SP-16 only; keyboard=0 turns it off).
    sp16::keyboard::KeyBindings keys_;
    sp16::keyboard::KeyMap keyMap_;
    std::unique_ptr<shared::linux_input::EvdevInput> input_;
    std::int64_t scannedNs_ = 0;
    int keyboards_ = 0;
    unsigned mods_ = 0;
    std::vector<hal::TouchEvent> touches_;
    std::vector<shared::linux_input::EvdevKey> keysIn_;
    std::vector<hal::ControlEvent> events_;
};

// This backend's own factory: hal::createPlatform() calls it, and a test may create it next to another platform.
// The caller sets the app identity first (hal::setAppIdentity).
base::Result<std::unique_ptr<hal::Platform>> create(const hal::PlatformSettings& settings);
} // namespace deck::platform::imx6
