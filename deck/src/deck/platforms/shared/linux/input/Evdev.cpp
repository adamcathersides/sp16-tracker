#include "deck/platforms/shared/linux/input/Evdev.h"

#include <fcntl.h>
#include <linux/usbdevice_fs.h>
#include <sys/ioctl.h>
#include <unistd.h>

#include <algorithm>
#include <cerrno>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <filesystem>
#include <fstream>

namespace deck::platform::shared::linux_input
{
// A USB boot keyboard read through usbfs (EvdevInput::scanBootKeyboards).
struct EvdevInput::BootKeyboard
{
    int fd = -1;
    std::string name; // the interface's sysfs name ("1-1.3:1.0")
    int interface = 0;
    std::unique_ptr<usbdevfs_urb> urb = std::make_unique<usbdevfs_urb>(); // its own allocation: a flexible array ends it
    std::uint8_t buffer[8] {};
    std::uint8_t previous[8] {};
    bool submitted = false;
    int repeatKey = 0; // the last key pressed and still held (evdev code), 0 = none
    std::int64_t repeatAtNs = 0;
};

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
    case KEY_TAB: return kKeyTab;
    case KEY_PAGEUP: return kKeyPageUp; // fork 0.2.2: the tracker keyboard's keys
    case KEY_PAGEDOWN: return kKeyPageDown;
    case KEY_END: return kKeyEnd;
    case KEY_INSERT: return kKeyInsert;
    case KEY_KPSLASH: return kKeyKpDivide;
    case KEY_KPASTERISK: return kKeyKpMultiply;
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

int hidUsageKey(int usage) noexcept
{
    if (usage >= 0x04 && usage <= 0x1D) // a–z
    {
        constexpr int letters[] = {KEY_A, KEY_B, KEY_C, KEY_D, KEY_E, KEY_F, KEY_G, KEY_H, KEY_I, KEY_J, KEY_K, KEY_L, KEY_M,
                                   KEY_N, KEY_O, KEY_P, KEY_Q, KEY_R, KEY_S, KEY_T, KEY_U, KEY_V, KEY_W, KEY_X, KEY_Y, KEY_Z};
        return letters[usage - 0x04];
    }
    if (usage >= 0x1E && usage <= 0x27) // 1–9, 0
    {
        constexpr int digits[] = {KEY_1, KEY_2, KEY_3, KEY_4, KEY_5, KEY_6, KEY_7, KEY_8, KEY_9, KEY_0};
        return digits[usage - 0x1E];
    }
    if (usage >= 0x3A && usage <= 0x45) // F1–F12
        return usage <= 0x43 ? KEY_F1 + (usage - 0x3A) : usage == 0x44 ? KEY_F11 : KEY_F12;
    switch (usage)
    {
    case 0x28: return KEY_ENTER;
    case 0x29: return KEY_ESC;
    case 0x2A: return KEY_BACKSPACE;
    case 0x2B: return KEY_TAB;
    case 0x2C: return KEY_SPACE;
    case 0x2D: return KEY_MINUS;
    case 0x2E: return KEY_EQUAL;
    case 0x2F: return KEY_LEFTBRACE;
    case 0x30: return KEY_RIGHTBRACE;
    case 0x31: return KEY_BACKSLASH;
    case 0x33: return KEY_SEMICOLON;
    case 0x34: return KEY_APOSTROPHE;
    case 0x35: return KEY_GRAVE;
    case 0x36: return KEY_COMMA;
    case 0x37: return KEY_DOT;
    case 0x38: return KEY_SLASH;
    case 0x49: return KEY_INSERT;
    case 0x4A: return KEY_HOME;
    case 0x4B: return KEY_PAGEUP;
    case 0x4D: return KEY_END;
    case 0x4E: return KEY_PAGEDOWN;
    case 0x54: return KEY_KPSLASH;
    case 0x55: return KEY_KPASTERISK;
    case 0x4C: return KEY_DELETE;
    case 0x4F: return KEY_RIGHT;
    case 0x50: return KEY_LEFT;
    case 0x51: return KEY_DOWN;
    case 0x52: return KEY_UP;
    case 0x58: return KEY_KPENTER;
    default: return 0;
    }
}

void decodeBootReport(const std::uint8_t (&previous)[8], const std::uint8_t (&current)[8], std::vector<KeyChange>& out)
{
    for (int i = 2; i < 8; ++i)
        if (current[i] == 0x01) // ErrorRollOver: too many keys held, the report says nothing about them
            return;
    constexpr int mods[8] = {KEY_LEFTCTRL,  KEY_LEFTSHIFT,  KEY_LEFTALT,  KEY_LEFTMETA,
                             KEY_RIGHTCTRL, KEY_RIGHTSHIFT, KEY_RIGHTALT, KEY_RIGHTMETA};
    auto held = [](const std::uint8_t (&r)[8], std::uint8_t usage) {
        for (int i = 2; i < 8; ++i)
            if (r[i] == usage)
                return true;
        return false;
    };
    for (int b = 0; b < 8; ++b) // modifiers released
        if ((previous[0] >> b & 1) != 0 && (current[0] >> b & 1) == 0)
            out.push_back({mods[b], false});
    for (int i = 2; i < 8; ++i) // keys released
        if (previous[i] > 0x03 && ! held(current, previous[i]))
            if (const int k = hidUsageKey(previous[i]); k != 0)
                out.push_back({k, false});
    for (int b = 0; b < 8; ++b) // modifiers pressed
        if ((previous[0] >> b & 1) == 0 && (current[0] >> b & 1) != 0)
            out.push_back({mods[b], true});
    for (int i = 2; i < 8; ++i) // keys pressed
        if (current[i] > 0x03 && ! held(previous, current[i]))
            if (const int k = hidUsageKey(current[i]); k != 0)
                out.push_back({k, true});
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
    scanBootKeyboards();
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
    for (const auto& b : boot_)
        keyboards_ += b->fd >= 0 ? 1 : 0;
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
    const auto bootBefore = boot_.size();
    std::erase_if(boot_, [](const auto& b) { return b->fd < 0; }); // unplugged
    changed = changed || boot_.size() != bootBefore;
    const auto bootKept = boot_.size();
    scanBootKeyboards();
    changed = changed || boot_.size() != bootKept;
    count();
    if (changed)
        mods_ = 0; // a keyboard that went may have held a modifier
    return changed;
}

EvdevInput::~EvdevInput()
{
    for (auto& b : boot_)
        closeBoot(*b);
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
                key(e.code, e.value, keys);
            }
        }
    }
    pumpBoot(nowNs, keys);
}

void EvdevInput::key(int code, int value, std::vector<EvdevKey>& keys)
{
    const unsigned m = evdevModifier(code);
    if (m != 0)
        mods_ = value != 0 ? (mods_ | m) : (mods_ & ~m);
    EvdevKey k;
    k.code = evdevKeyCode(code);
    k.mods = mods_;
    k.down = value != 0;
    k.repeat = value == 2;
    k.power = code == KEY_POWER;
    if (k.code != 0 || k.power || m != 0) // a modifier alone: code 0, the new mods
        keys.push_back(k);
}

// ---- USB boot keyboards without a kernel driver, through usbfs ----
namespace
{
std::string readLine(const std::filesystem::path& p)
{
    std::ifstream f(p);
    std::string s;
    std::getline(f, s);
    return s;
}
int readHex(const std::filesystem::path& p)
{
    return static_cast<int>(std::strtol(readLine(p).c_str(), nullptr, 16));
}
// A HID interface's driver, by the hid devices below it: true when one of them is bound (evdev then has it).
bool hidBound(const std::filesystem::path& iface)
{
    std::error_code ec;
    for (const auto& e : std::filesystem::directory_iterator(iface, ec))
        if (e.path().filename().string().find(':') != std::string::npos && std::filesystem::exists(e.path() / "driver", ec))
            return true;
    return false;
}
constexpr std::int64_t kRepeatDelayNs = 400'000'000, kRepeatEveryNs = 40'000'000;
} // namespace

void EvdevInput::scanBootKeyboards()
{
    std::error_code ec;
    for (const auto& e : std::filesystem::directory_iterator(usbSysfs_, ec))
    {
        const std::string name = e.path().filename().string();
        const auto colon = name.find(':');
        if (colon == std::string::npos) // a device, not an interface
            continue;
        if (readHex(e.path() / "bInterfaceClass") != 3 || readHex(e.path() / "bInterfaceSubClass") != 1 ||
            readHex(e.path() / "bInterfaceProtocol") != 1)
            continue; // not a boot keyboard
        if (std::any_of(boot_.begin(), boot_.end(), [&](const auto& b) { return b->name == name; }))
            continue;
        if (hidBound(e.path()))
            continue; // the kernel's HID driver has it: an evdev device
        // The interrupt IN endpoint.
        int endpoint = -1;
        for (const auto& ep : std::filesystem::directory_iterator(e.path(), ec))
            if (ep.path().filename().string().starts_with("ep_") && readHex(ep.path() / "bmAttributes") == 3 &&
                (readHex(ep.path() / "bEndpointAddress") & 0x80) != 0)
                endpoint = readHex(ep.path() / "bEndpointAddress");
        if (endpoint < 0)
            continue;
        const auto device = e.path().parent_path() / name.substr(0, colon);
        const int bus = std::atoi(readLine(device / "busnum").c_str()), dev = std::atoi(readLine(device / "devnum").c_str());
        char node[64];
        std::snprintf(node, sizeof node, "%s/%03d/%03d", usbDev_.c_str(), bus, dev);
        auto b = std::make_unique<BootKeyboard>();
        b->name = name;
        b->interface = readHex(e.path() / "bInterfaceNumber");
        b->fd = ::open(node, O_RDWR | O_CLOEXEC);
        if (b->fd < 0)
        {
            note_ = std::string("USB keyboard ") + node + ": " + std::strerror(errno);
            continue;
        }
        usbdevfs_ioctl detach {};
        detach.ifno = b->interface;
        detach.ioctl_code = USBDEVFS_DISCONNECT;
        ::ioctl(b->fd, USBDEVFS_IOCTL, &detach); // usbhid holds the interface (with no HID driver above it)
        unsigned int iface = static_cast<unsigned int>(b->interface);
        if (::ioctl(b->fd, USBDEVFS_CLAIMINTERFACE, &iface) != 0)
        {
            note_ = "USB keyboard " + name + ": cannot claim it (" + std::strerror(errno) + ")";
            ::close(b->fd);
            continue;
        }
        usbdevfs_ctrltransfer ctrl {};
        ctrl.bRequestType = 0x21; // class, interface, host to device
        ctrl.wIndex = static_cast<std::uint16_t>(b->interface);
        ctrl.timeout = 200;
        ctrl.bRequest = 0x0B; // SET_PROTOCOL: boot
        ctrl.wValue = 0;
        ::ioctl(b->fd, USBDEVFS_CONTROL, &ctrl);
        ctrl.bRequest = 0x0A; // SET_IDLE: report only on changes
        ::ioctl(b->fd, USBDEVFS_CONTROL, &ctrl);
        b->urb->type = USBDEVFS_URB_TYPE_INTERRUPT;
        b->urb->endpoint = static_cast<unsigned char>(endpoint);
        b->urb->buffer = b->buffer;
        b->urb->buffer_length = sizeof b->buffer;
        b->submitted = ::ioctl(b->fd, USBDEVFS_SUBMITURB, b->urb.get()) == 0;
        if (! b->submitted)
        {
            closeBoot(*b);
            continue;
        }
        boot_.push_back(std::move(b));
    }
}

void EvdevInput::closeBoot(BootKeyboard& b) noexcept
{
    if (b.fd < 0)
        return;
    if (b.submitted)
    {
        ::ioctl(b.fd, USBDEVFS_DISCARDURB, b.urb.get());
        void* done = nullptr;
        ::ioctl(b.fd, USBDEVFS_REAPURBNDELAY, &done);
    }
    unsigned int iface = static_cast<unsigned int>(b.interface);
    ::ioctl(b.fd, USBDEVFS_RELEASEINTERFACE, &iface);
    usbdevfs_ioctl attach {};
    attach.ifno = b.interface;
    attach.ioctl_code = USBDEVFS_CONNECT; // usbhid back
    ::ioctl(b.fd, USBDEVFS_IOCTL, &attach);
    ::close(b.fd);
    b.fd = -1;
    b.submitted = false;
}

void EvdevInput::pumpBoot(std::int64_t nowNs, std::vector<EvdevKey>& keys)
{
    std::vector<KeyChange> changes;
    for (auto& bp : boot_)
    {
        auto& b = *bp;
        while (b.fd >= 0)
        {
            void* done = nullptr;
            if (::ioctl(b.fd, USBDEVFS_REAPURBNDELAY, &done) != 0)
            {
                if (errno == ENODEV || errno == ESHUTDOWN) // unplugged
                {
                    b.submitted = false;
                    ::close(b.fd);
                    b.fd = -1;
                }
                break;
            }
            b.submitted = false;
            if (b.urb->status == 0 && b.urb->actual_length >= 3)
            {
                std::uint8_t current[8] {};
                std::memcpy(current, b.buffer, static_cast<std::size_t>(std::min(b.urb->actual_length, 8)));
                changes.clear();
                decodeBootReport(b.previous, current, changes);
                std::memcpy(b.previous, current, sizeof current);
                for (const auto& c : changes)
                {
                    key(c.code, c.down ? 1 : 0, keys);
                    if (c.down && evdevModifier(c.code) == 0)
                        b.repeatKey = c.code, b.repeatAtNs = nowNs + kRepeatDelayNs;
                    else if (! c.down && c.code == b.repeatKey)
                        b.repeatKey = 0;
                }
            }
            else if (b.urb->status == -ENODEV || b.urb->status == -ESHUTDOWN)
            {
                ::close(b.fd);
                b.fd = -1;
                break;
            }
            b.urb->actual_length = 0;
            b.submitted = ::ioctl(b.fd, USBDEVFS_SUBMITURB, b.urb.get()) == 0;
            if (! b.submitted)
                break;
        }
        // Key repeat (the kernel makes it for evdev keyboards, not for these).
        if (b.fd >= 0 && b.repeatKey != 0 && nowNs >= b.repeatAtNs)
        {
            key(b.repeatKey, 2, keys);
            b.repeatAtNs = nowNs + kRepeatEveryNs;
        }
    }
}
} // namespace deck::platform::shared::linux_input
