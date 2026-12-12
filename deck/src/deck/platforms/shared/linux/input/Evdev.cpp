#include "deck/platforms/shared/linux/input/Evdev.h"

#include <fcntl.h>
#include <sys/ioctl.h>
#include <unistd.h>

#include <algorithm>
#include <cerrno>
#include <cstring>
#include <filesystem>

namespace deck::platform::shared::linux_input
{
using namespace sp16::keyboard;

int evdevKeyCode(int key) noexcept
{
    // Letters and digits by row (the evdev codes follow the US key positions, as the keyboard map does).
    constexpr const char* rows[] = {"1234567890", "qwertyuiop", "asdfghjkl", "zxcvbnm"};
    constexpr int firsts[] = {KEY_1, KEY_Q, KEY_A, KEY_Z};
    for (int r = 0; r < 4; ++r)
        for (int i = 0; rows[r][i] != '\0'; ++i)
            if (key == firsts[r] + i)
                return rows[r][i];
    if (key >= KEY_F1 && key <= KEY_F10)
        return kKeyF1 + (key - KEY_F1);
    switch (key)
    {
    case KEY_F11: return kKeyF1 + 10;
    case KEY_F12: return kKeyF1 + 11;
    case KEY_LEFT: return kKeyLeft;
    case KEY_RIGHT: return kKeyRight;
    case KEY_UP: return kKeyUp;
    case KEY_DOWN: return kKeyDown;
    case KEY_ENTER:
    case KEY_KPENTER: return kKeyReturn;
    case KEY_ESC: return kKeyEscape;
    case KEY_HOME: return kKeyHome;
    case KEY_DELETE: return kKeyDelete;
    case KEY_BACKSPACE: return kKeyBackspace;
    case KEY_SPACE: return ' ';
    case KEY_MINUS: return '-';
    case KEY_EQUAL: return '=';
    case KEY_LEFTBRACE: return '[';
    case KEY_RIGHTBRACE: return ']';
    case KEY_SEMICOLON: return ';';
    case KEY_APOSTROPHE: return '\'';
    case KEY_GRAVE: return '`';
    case KEY_BACKSLASH: return '\\';
    case KEY_COMMA: return ',';
    case KEY_DOT: return '.';
    case KEY_SLASH: return '/';
    case KEY_TAB: return '\t';
    default: return 0;
    }
}

unsigned evdevModifier(int key) noexcept
{
    switch (key)
    {
    case KEY_LEFTSHIFT:
    case KEY_RIGHTSHIFT: return kModShift;
    case KEY_LEFTCTRL:
    case KEY_RIGHTCTRL: return kModCtrl;
    case KEY_LEFTALT:
    case KEY_RIGHTALT: return kModAlt;
    case KEY_LEFTMETA:
    case KEY_RIGHTMETA: return kModCmd;
    default: return 0;
    }
}

void EvdevDecoder::setAxes(AxisRange x, AxisRange y, int screenWidth, int screenHeight) noexcept
{
    x_ = x;
    y_ = y;
    width_ = screenWidth > 0 ? screenWidth : 800;
    height_ = screenHeight > 0 ? screenHeight : 480;
}

int EvdevDecoder::scaleX(int raw) const noexcept
{
    if (x_.max <= x_.min)
        return std::clamp(raw, 0, width_ - 1);
    const long long v = static_cast<long long>(raw - x_.min) * (width_ - 1) / (x_.max - x_.min);
    return std::clamp(static_cast<int>(v), 0, width_ - 1);
}

int EvdevDecoder::scaleY(int raw) const noexcept
{
    if (y_.max <= y_.min)
        return std::clamp(raw, 0, height_ - 1);
    const long long v = static_cast<long long>(raw - y_.min) * (height_ - 1) / (y_.max - y_.min);
    return std::clamp(static_cast<int>(v), 0, height_ - 1);
}

void EvdevDecoder::feed(const input_event& e, std::int64_t nowNs, std::vector<hal::TouchEvent>& touches)
{
    using Kind = hal::TouchEvent::Kind;
    Slot& s = slots_[static_cast<std::size_t>(slot_)];
    if (e.type == EV_ABS)
    {
        switch (e.code)
        {
        case ABS_MT_SLOT:
            multiTouch_ = true;
            slot_ = std::clamp(e.value, 0, kSlots - 1);
            break;
        case ABS_MT_TRACKING_ID:
            multiTouch_ = true;
            s.tracking = e.value;
            s.changed = true;
            break;
        case ABS_MT_POSITION_X:
            multiTouch_ = true;
            s.x = scaleX(e.value);
            s.changed = true;
            break;
        case ABS_MT_POSITION_Y:
            multiTouch_ = true;
            s.y = scaleY(e.value);
            s.changed = true;
            break;
        case ABS_X:
            if (! multiTouch_)
            {
                slots_[0].x = scaleX(e.value);
                slots_[0].changed = true;
            }
            break;
        case ABS_Y:
            if (! multiTouch_)
            {
                slots_[0].y = scaleY(e.value);
                slots_[0].changed = true;
            }
            break;
        default: break;
        }
        return;
    }
    if (e.type == EV_KEY && e.code == BTN_TOUCH && ! multiTouch_)
    {
        singleDown_ = e.value != 0;
        slots_[0].tracking = singleDown_ ? 0 : -1;
        slots_[0].changed = true;
        return;
    }
    if (e.type != EV_SYN || e.code != SYN_REPORT)
        return;
    for (int i = 0; i < kSlots; ++i)
    {
        Slot& t = slots_[static_cast<std::size_t>(i)];
        if (! t.changed)
            continue;
        t.changed = false;
        if (t.tracking >= 0 && ! t.down)
        {
            t.down = true;
            touches.push_back({Kind::Down, t.x, t.y, i, nowNs});
        }
        else if (t.tracking >= 0)
            touches.push_back({Kind::Move, t.x, t.y, i, nowNs});
        else if (t.down)
        {
            t.down = false;
            touches.push_back({Kind::Up, t.x, t.y, i, nowNs});
        }
    }
}

namespace
{
bool testBit(const unsigned long* bits, int n) noexcept
{
    constexpr int perLong = static_cast<int>(sizeof(unsigned long) * 8);
    return ((bits[n / perLong] >> (n % perLong)) & 1ul) != 0;
}

AxisRange axis(int fd, int code)
{
    input_absinfo info {};
    if (::ioctl(fd, EVIOCGABS(code), &info) < 0)
        return {};
    return {info.minimum, info.maximum};
}
} // namespace

EvdevInput::EvdevInput(std::string dir, int screenWidth, int screenHeight)
    : dir_(std::move(dir)), screenWidth_(screenWidth), screenHeight_(screenHeight)
{
    std::error_code ec;
    std::vector<std::string> paths;
    for (const auto& entry : std::filesystem::directory_iterator(dir_, ec))
        if (entry.path().filename().string().starts_with("event"))
            paths.push_back(entry.path().string());
    std::sort(paths.begin(), paths.end());
    int unreadable = 0, lastError = 0;
    for (const auto& path : paths)
        open(path, unreadable, lastError);
    count();
    if (unreadable > 0)
        note_ = std::to_string(unreadable) + " input device(s) not readable: " + std::strerror(lastError) +
                (lastError == EACCES ? " (add the user to the \"input\" group)" : "");
}

bool EvdevInput::open(const std::string& path, int& unreadable, int& lastError)
{
    constexpr int perLong = static_cast<int>(sizeof(unsigned long) * 8);
    const int fd = ::open(path.c_str(), O_RDONLY | O_NONBLOCK | O_CLOEXEC);
    if (fd < 0)
    {
        ++unreadable;
        lastError = errno;
        return false;
    }
    unsigned long evBits[(EV_MAX + perLong) / perLong] {};
    unsigned long keyBits[(KEY_MAX + perLong) / perLong] {};
    unsigned long absBits[(ABS_MAX + perLong) / perLong] {};
    ::ioctl(fd, EVIOCGBIT(0, sizeof evBits), evBits);
    ::ioctl(fd, EVIOCGBIT(EV_KEY, sizeof keyBits), keyBits);
    ::ioctl(fd, EVIOCGBIT(EV_ABS, sizeof absBits), absBits);
    const bool touch =
        testBit(evBits, EV_ABS) &&
        (testBit(absBits, ABS_MT_POSITION_X) || (testBit(absBits, ABS_X) && testBit(keyBits, BTN_TOUCH)));
    const bool keyboard = testBit(evBits, EV_KEY) && testBit(keyBits, KEY_A) && testBit(keyBits, KEY_SPACE);
    const bool power = testBit(evBits, EV_KEY) && testBit(keyBits, KEY_POWER);
    if (! touch && ! keyboard && ! power)
    {
        ::close(fd);
        return false;
    }
    Device d;
    d.fd = fd;
    d.path = path;
    d.touch = touch;
    d.keyboard = keyboard;
    if (touch)
    {
        const bool mt = testBit(absBits, ABS_MT_POSITION_X);
        d.decoder.setAxes(axis(fd, mt ? ABS_MT_POSITION_X : ABS_X), axis(fd, mt ? ABS_MT_POSITION_Y : ABS_Y),
                          screenWidth_, screenHeight_);
    }
    devices_.push_back(std::move(d));
    return true;
}

void EvdevInput::count() noexcept
{
    touchDevices_ = keyboards_ = 0;
    for (const auto& d : devices_)
        if (d.fd >= 0)
        {
            touchDevices_ += d.touch ? 1 : 0;
            keyboards_ += d.keyboard ? 1 : 0;
        }
}

bool EvdevInput::rescan()
{
    bool changed = false;
    // Forget the devices that went (a read saw ENODEV, or the node is gone).
    std::error_code ec;
    for (auto& d : devices_)
        if (d.fd >= 0 && ! std::filesystem::exists(d.path, ec))
        {
            ::close(d.fd);
            d.fd = -1;
        }
    const auto before = devices_.size();
    std::erase_if(devices_, [](const Device& d) { return d.fd < 0; });
    changed = devices_.size() != before;
    // Open the new ones.
    std::vector<std::string> paths;
    for (const auto& entry : std::filesystem::directory_iterator(dir_, ec))
        if (entry.path().filename().string().starts_with("event"))
            paths.push_back(entry.path().string());
    std::sort(paths.begin(), paths.end());
    int unreadable = 0, lastError = 0;
    for (const auto& path : paths)
        if (std::none_of(devices_.begin(), devices_.end(), [&](const Device& d) { return d.path == path; }) &&
            std::find(ignored_.begin(), ignored_.end(), path) == ignored_.end())
        {
            if (open(path, unreadable, lastError))
                changed = true;
            else
                ignored_.push_back(path); // not one of ours (or unreadable): not asked again until it goes
        }
    std::erase_if(ignored_, [&](const std::string& p) { return std::find(paths.begin(), paths.end(), p) == paths.end(); });
    count();
    if (changed)
        mods_ = 0; // a keyboard that went may have held a modifier
    return changed;
}

EvdevInput::~EvdevInput()
{
    for (auto& d : devices_)
        if (d.fd >= 0)
            ::close(d.fd);
}

void EvdevInput::pump(std::int64_t nowNs, std::vector<hal::TouchEvent>& touches, std::vector<EvdevKey>& keys)
{
    input_event events[64];
    for (auto& d : devices_)
    {
        if (d.fd < 0)
            continue;
        for (;;)
        {
            const ssize_t n = ::read(d.fd, events, sizeof events);
            if (n <= 0)
            {
                if (n < 0 && errno == ENODEV) // unplugged
                {
                    ::close(d.fd);
                    d.fd = -1;
                }
                break;
            }
            for (std::size_t i = 0; i < static_cast<std::size_t>(n) / sizeof(input_event); ++i)
            {
                const input_event& e = events[i];
                if (d.touch)
                    d.decoder.feed(e, nowNs, touches);
                if (e.type != EV_KEY || e.code == BTN_TOUCH)
                    continue;
                const unsigned m = evdevModifier(e.code);
                if (m != 0)
                    mods_ = e.value != 0 ? (mods_ | m) : (mods_ & ~m);
                EvdevKey k;
                k.code = evdevKeyCode(e.code);
                k.mods = mods_;
                k.down = e.value != 0;
                k.repeat = e.value == 2;
                k.power = e.code == KEY_POWER;
                if (k.code != 0 || k.power || m != 0) // a modifier alone: code 0, the new mods
                    keys.push_back(k);
            }
        }
    }
}
} // namespace deck::platform::shared::linux_input
