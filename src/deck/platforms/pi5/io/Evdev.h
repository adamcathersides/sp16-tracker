// Linux input devices (evdev) on the Pi 5: the touch screen (the official DSI touch display, USB touch screens),
// keyboards (the SP-16 surface emulated by sp16::keyboard::KeyMap, as on the desktop) and the power button.
//
//   EvdevDecoder   pure: struct input_event in, touch points and keys out (multi-touch protocol B with slots, single
//                  touch BTN_TOUCH + ABS_X/Y); raw axis ranges scaled to the logical screen (tested)
//   evdevKeyCode   an evdev KEY_* code → the keyboard map's code (KeyMap.h: lower-case ASCII, kKeyF1 …), 0 = none
//   evdevModifier  KEY_LEFTSHIFT … → kModShift …, 0 for other keys
//   EvdevInput     every /dev/input/event* that is a touch screen, a keyboard or has KEY_POWER, read without blocking
//                  from pump() (the UI thread)
#pragma once

#include "deck/boards/sp16/keyboard/KeyMap.h"
#include "deck/hal/Controls.h"
#include "deck/hal/Input.h"

#include <linux/input.h>

#include <array>
#include <cstdint>
#include <string>
#include <vector>

namespace deck::platform::pi5
{
int evdevKeyCode(int key) noexcept;
unsigned evdevModifier(int key) noexcept;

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

    // Reads what is waiting on every device. [UI thread]
    void pump(std::int64_t nowNs, std::vector<hal::TouchEvent>& touches, std::vector<EvdevKey>& keys);
    bool hasTouch() const noexcept { return touchDevices_ > 0; }
    bool hasKeyboard() const noexcept { return keyboards_ > 0; }
    const std::string& note() const noexcept { return note_; }

private:
    struct Device
    {
        int fd = -1;
        std::string path;
        EvdevDecoder decoder;
        bool touch = false;
    };
    std::vector<Device> devices_;
    unsigned mods_ = 0;
    int touchDevices_ = 0, keyboards_ = 0;
    std::string note_;
};
} // namespace deck::platform::pi5
