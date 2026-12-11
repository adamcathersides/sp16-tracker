// Default keyboard map (03-ui/control-surface.md UI-120…122). See KeyMap.h.
#include "deck/boards/sp16/keyboard/KeyMap.h"

#include "deck/boards/sp16/Controls.h"

#include <cstring>

namespace deck::sp16::keyboard
{
namespace
{
using hal::Control;

// Shifted US symbols and capitals → the key position they share (UI-120 maps positions).
int normalise(int code) noexcept
{
    if (code >= 'A' && code <= 'Z')
        return code - 'A' + 'a';
    constexpr const char* from = "!@#$%^&*()_+{}<>~:\"";
    constexpr const char* to = "1234567890-=[],.`;'";
    if (code > 0 && code < 128)
        if (const char* p = std::strchr(from, code); p != nullptr && *p != 0)
            return to[p - from];
    return code;
}

// Plain keys (no Command/Control): one control each.
Control plainControl(int code) noexcept
{
    switch (code)
    {
    case '1': return sp16::pad(13);
    case '2': return sp16::pad(14);
    case '3': return sp16::pad(15);
    case '4': return sp16::pad(16);
    case 'q': return sp16::pad(9);
    case 'w': return sp16::pad(10);
    case 'e': return sp16::pad(11);
    case 'r': return sp16::pad(12);
    case 'a': return sp16::pad(5);
    case 's': return sp16::pad(6);
    case 'd': return sp16::pad(7);
    case 'f': return sp16::pad(8);
    case 'z': return sp16::pad(1);
    case 'x': return sp16::pad(2);
    case 'c': return sp16::pad(3);
    case 'v': return sp16::pad(4);
    case '5': return sp16::step(1);
    case '6': return sp16::step(2);
    case '7': return sp16::step(3);
    case '8': return sp16::step(4);
    case '9': return sp16::step(5);
    case '0': return sp16::step(6);
    case '-': return sp16::step(7);
    case '=': return sp16::step(8);
    case 't': return sp16::step(9);
    case 'y': return sp16::step(10);
    case 'u': return sp16::step(11);
    case 'i': return sp16::step(12);
    case 'o': return sp16::step(13);
    case 'p': return sp16::step(14);
    case '[': return sp16::step(15);
    case ']': return sp16::step(16);
    case ' ': return sp16::Control::Play;
    case 'b': return sp16::Control::Stop;
    case 'g': return sp16::Control::Rec;
    case 'n': return sp16::Control::ExtTap;
    case 'm': return sp16::Control::ExtCue;
    case 'j': return sp16::Control::ExtErase;
    case 'k': return sp16::Control::ExtAccent;
    // Ours: NUDGE (SYN-005, held) has no key in UI-120; the two keys right of L (US layout).
    case ';': return sp16::Control::ExtNudgeDown;
    case '\'': return sp16::Control::ExtNudgeUp;
    case '`': return sp16::Control::Home;
    case kKeyHome: return sp16::Control::Home;
    case kKeyEscape: return sp16::Control::Back;
    case kKeyReturn: return sp16::Control::SelectorPush;
    case kKeyDelete:
    case kKeyBackspace: return sp16::Control::ExtClear;
    default: break;
    }
    if (code >= kKeyF1 && code < kKeyF1 + 12)
    {
        constexpr Control f[] = {sp16::Control::Bar1,         sp16::Control::Bar2,         sp16::Control::Bar3,
                                 sp16::Control::Bar4,         sp16::Control::PadModeTrack, sp16::Control::PadModeMute,
                                 sp16::Control::PadModeSlice, sp16::Control::PadModeScale, sp16::Control::Scene,
                                 sp16::Control::Pattern,      sp16::Control::StripMode,    sp16::Control::StripHold};
        return f[code - kKeyF1];
    }
    return hal::kNoControl;
}

Control commandControl(int code, unsigned mods) noexcept
{
    switch (code)
    {
    case '1': return sp16::Control::ExtMixer;
    case '2': return sp16::Control::ExtBrowse;
    case '3': return sp16::Control::ExtUtility;
    case '4': return sp16::Control::ExtProject;
    case 'c': return sp16::Control::ExtCopy;
    case 'v': return sp16::Control::ExtPaste;
    case 'z': return (mods & kModShift) != 0 ? sp16::Control::ExtRedo : sp16::Control::ExtUndo;
    default: return hal::kNoControl;
    }
}
} // namespace

hal::Control defaultControl(int code) noexcept
{
    return plainControl(normalise(code));
}

void KeyMap::press(int code, Control c, std::int16_t value, std::int64_t t, std::vector<hal::ControlEvent>& out)
{
    if (heldCount_ < static_cast<int>(held_.size()))
        held_[static_cast<std::size_t>(heldCount_++)] = {code, c};
    out.push_back({hal::ControlEvent::Kind::Press, c, value, hal::kSourceKeyboard, t});
}

void KeyMap::turn(Control c, int detents, bool fine, std::int64_t t, std::vector<hal::ControlEvent>& out)
{
    using Kind = hal::ControlEvent::Kind;
    const bool wrap = fine && ! shift_;
    if (wrap)
        out.push_back({Kind::Press, sp16::Control::Shift, 0, hal::kSourceKeyboard, t});
    out.push_back({Kind::Turn, c, static_cast<std::int16_t>(detents), hal::kSourceKeyboard, t});
    if (wrap)
        out.push_back({Kind::Release, sp16::Control::Shift, 0, hal::kSourceKeyboard, t});
}

void KeyMap::releaseAll(std::int64_t t, std::vector<hal::ControlEvent>& out)
{
    while (heldCount_ > 0)
        out.push_back({hal::ControlEvent::Kind::Release, held_[static_cast<std::size_t>(--heldCount_)].control, 0,
                       hal::kSourceKeyboard, t});
    accent_ = false;
    if (shift_)
    {
        shift_ = false;
        out.push_back({hal::ControlEvent::Kind::Release, sp16::Control::Shift, 0, hal::kSourceKeyboard, t});
    }
}

void KeyMap::modifiers(unsigned mods, std::int64_t t, std::vector<hal::ControlEvent>& out)
{
    const bool shift = (mods & kModShift) != 0;
    if (shift == shift_)
        return;
    shift_ = shift;
    out.push_back({shift ? hal::ControlEvent::Kind::Press : hal::ControlEvent::Kind::Release, sp16::Control::Shift, 0,
                   hal::kSourceKeyboard, t});
}

bool KeyMap::key(int code, unsigned mods, bool down, bool repeat, std::int64_t t, std::vector<hal::ControlEvent>& out)
{
    code = normalise(code);
    modifiers(mods, t, out);
    if (! down)
    {
        for (int i = 0; i < heldCount_; ++i)
        {
            auto& h = held_[static_cast<std::size_t>(i)];
            if (h.code != code)
                continue;
            const auto c = h.control;
            h = held_[static_cast<std::size_t>(--heldCount_)];
            if (c == sp16::Control::ExtAccent)
                accent_ = false;
            out.push_back({hal::ControlEvent::Kind::Release, c, 0, hal::kSourceKeyboard, t});
            return true;
        }
        return false;
    }

    if (resolver_ != nullptr && ! repeat && ! textMode_ && resolver_->offer(code, mods))
        return true; // KEYBOARD MAP's capture, Ctrl + \ (virtual panel)

    // Text popup open (UI-122): only Esc and Return keep their meaning.
    if (textMode_)
    {
        if (code != kKeyEscape && code != kKeyReturn)
            return false;
        bool isDown = false;
        for (int i = 0; i < heldCount_; ++i)
            isDown = isDown || held_[static_cast<std::size_t>(i)].code == code;
        if (! repeat && ! isDown)
            press(code, plainControl(code), 0, t, out);
        return true;
    }

    // Encoders: repeats allowed (a held arrow keeps turning).
    if (code == kKeyUp || code == kKeyDown)
    {
        turn(sp16::knob(column_), code == kKeyUp ? 1 : -1, (mods & kModAlt) != 0, t, out);
        return true;
    }
    if (code == kKeyLeft || code == kKeyRight)
    {
        column_ = code == kKeyLeft ? (column_ > 1 ? column_ - 1 : 1)
                                   : (column_ < kKnobCount ? column_ + 1 : kKnobCount);
        return true;
    }
    if ((code == ',' || code == '.') && (mods & (kModCmd | kModCtrl)) == 0)
    {
        turn(sp16::Control::Selector, code == '.' ? 1 : -1, false, t, out);
        return true;
    }
    if ((mods & kModCtrl) != 0 && code >= '1' && code <= '6')
    {
        column_ = code - '0';
        return true;
    }

    Control c = (mods & kModCmd) != 0 ? commandControl(code, mods)
              : (mods & kModCtrl) != 0 ? hal::kNoControl
                                       : plainControl(code);
    if (resolver_ != nullptr) // the user's key map
        c = resolver_->resolve(code, mods, c);
    if (c == hal::kNoControl)
        return false;
    if (repeat)
        return true; // UI-121: auto-repeat ignored for pads and buttons
    for (int i = 0; i < heldCount_; ++i)
        if (held_[static_cast<std::size_t>(i)].code == code)
            return true; // already down (a repeat that did not say so)
    if (sp16::isPad(c))
    {
        const int velocity = accent_ ? 127 : velocity_;
        press(code, c, static_cast<std::int16_t>(velocity), t, out);
        return true;
    }
    if (c == sp16::Control::ExtAccent)
        accent_ = true;
    press(code, c, 0, t, out);
    return true;
}
} // namespace deck::sp16::keyboard
