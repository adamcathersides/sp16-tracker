// Linux input devices (evdev), shared by the Pi 5 and the SP-16 (a USB keyboard on the unit's USB host port, 0.2.2;
// moved here from platforms/pi5/io): on the Pi 5 the touch screen (the official DSI touch display, USB touch screens),
// keyboards (the SP-16 surface emulated by sp16::keyboard::KeyMap, as on the desktop) and the power button.
//
//   EvdevDecoder   pure: struct input_event in, touch points and keys out (multi-touch protocol B with slots, single
//                  touch BTN_TOUCH + ABS_X/Y); raw axis ranges scaled to the logical screen (tested)
//   evdevKeyCode   an evdev KEY_* code → the keyboard map's code (KeyMap.h: lower-case ASCII, kKeyF1 …), 0 = none
//   evdevModifier  KEY_LEFTSHIFT … → kModShift …, 0 for other keys
//   EvdevInput     every /dev/input/event* that is a touch screen, a keyboard or has KEY_POWER, read without blocking
//                  from pump() (the UI thread); and every USB boot keyboard the kernel left without a HID driver (on the
//                  SP-16's 3.0 kernel: keyboards with Apple's vendor id, whose driver it lacks), read through usbfs
//                  (/dev/bus/usb: the interface detached from usbhid, claimed, set to the boot protocol, 8-byte
//                  reports from its interrupt endpoint) with key repeat made here (400 ms, then every 40 ms)
//   decodeBootReport  pure: two boot keyboard reports → the evdev KEY_* codes pressed / released (tested)
#pragma once

#include "deck/boards/sp16/keyboard/KeyMap.h"
#include "deck/hal/Controls.h"
#include "deck/hal/Input.h"

#include <linux/input.h>

#include <array>
#include <cstdint>
#include <memory>
#include <string>
#include <vector>

namespace deck::platform::shared::linux_input
{
int evdevKeyCode(int key) noexcept;
unsigned evdevModifier(int key) noexcept;
// A HID keyboard usage (USB HID Usage Tables, page 7) → the evdev KEY_* code, 0 = none we map.
int hidUsageKey(int usage) noexcept;
// The keys that changed between two 8-byte boot keyboard reports (byte 0 the modifier bits, bytes 2–7 the keys held):
// {KEY_* code, down}, releases first. A report of "too many keys" (usage 1) changes nothing.
struct KeyChange
{
    int code = 0;
    bool down = false;
};
void decodeBootReport(const std::uint8_t (&previous)[8], const std::uint8_t (&current)[8], std::vector<KeyChange>& out);

struct AxisRange
{
    int min = 0, max = 0; // from EVIOCGABS; max ≤ min = unknown
};

class EvdevDecoder
{
public:
    static constexpr int kSlots = 10;

    // The raw ranges of the device's X and Y axes and the logical screen they map onto.
    void setAxes(AxisRange x, AxisRange y, int screenWidth, int screenHeight) noexcept;
    // One event; touch changes are published at SYN_REPORT. `nowNs` stamps the touches.
    void feed(const input_event& e, std::int64_t nowNs, std::vector<hal::TouchEvent>& touches);

private:
    struct Slot
    {
        int tracking = -1; // −1 = no finger
        int x = 0, y = 0;
        bool down = false;   // a Down was published
        bool changed = false;
    };
    int scaleX(int raw) const noexcept;
    int scaleY(int raw) const noexcept;

    AxisRange x_, y_;
    int width_ = 800, height_ = 480;
    std::array<Slot, kSlots> slots_ {};
    int slot_ = 0;
    bool multiTouch_ = false;
    bool singleDown_ = false; // BTN_TOUCH (single-touch devices)
};

// What one key event becomes: a key for the keyboard map, or the power button.
struct EvdevKey
{
    int code = 0;      // the keyboard map's code (0 = a modifier, or a key the map does not know)
    unsigned mods = 0; // the modifiers held, after this event
    bool down = false;
    bool repeat = false;
    bool power = false; // KEY_POWER
};

class EvdevInput
{
public:
    // Opens every matching device below `dir` ("/dev/input"). Devices that cannot be opened (permissions: the user
    // needs the "input" group) are skipped and named in note().
    explicit EvdevInput(std::string dir = "/dev/input", int screenWidth = 800, int screenHeight = 480);
    ~EvdevInput();
    EvdevInput(const EvdevInput&) = delete;
    EvdevInput& operator= (const EvdevInput&) = delete;

    // Opens the matching devices that appeared below the directory since the last scan and forgets the ones that went
    // (unplugged): hot-plugging, for a platform that calls it every few seconds. True = the devices changed. [UI thread]
    bool rescan();
    // Reads what is waiting on every device. [UI thread]
    void pump(std::int64_t nowNs, std::vector<hal::TouchEvent>& touches, std::vector<EvdevKey>& keys);
    bool hasTouch() const noexcept { return touchDevices_ > 0; }
    bool hasKeyboard() const noexcept { return keyboards_ > 0; }
    int keyboards() const noexcept { return keyboards_; }
    const std::string& note() const noexcept { return note_; }

private:
    struct Device
    {
        int fd = -1;
        std::string path;
        EvdevDecoder decoder;
        bool touch = false, keyboard = false;
    };
    // Opens `path` when it is a touch screen, a keyboard or a power button (false: not one, or not readable).
    bool open(const std::string& path, int& unreadable, int& lastError);
    // A key's event (evdev code, value 0 up / 1 down / 2 repeat) → `keys`, the modifiers kept.
    void key(int code, int value, std::vector<EvdevKey>& keys);
    // USB boot keyboards without a kernel driver (usbfs).
    struct BootKeyboard;
    void scanBootKeyboards();
    void closeBoot(BootKeyboard& b) noexcept;
    void pumpBoot(std::int64_t nowNs, std::vector<EvdevKey>& keys);
    std::vector<std::unique_ptr<BootKeyboard>> boot_; // stable addresses: a submitted URB points into its keyboard
    std::string usbSysfs_ = "/sys/bus/usb/devices", usbDev_ = "/dev/bus/usb";
    void count() noexcept;
    std::string dir_;
    int screenWidth_ = 800, screenHeight_ = 480;
    std::vector<Device> devices_;
    std::vector<std::string> ignored_; // event nodes that are none of ours (rescan skips them while they exist)
    unsigned mods_ = 0;
    int touchDevices_ = 0, keyboards_ = 0;
    std::string note_;
};
} // namespace deck::platform::shared::linux_input
