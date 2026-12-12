// The computer keyboard map. See KeyMap.h.
#include "deck/boards/sp16/keyboard/KeyMap.h"

#include "deck/boards/sp16/Controls.h"

#include <cstring>

namespace deck::sp16::keyboard
{
namespace
{
using hal::Control;

// Shifted US symbols and capitals → the key position they share (bindings name positions).
int normalise(int code) noexcept
{
    if (code >= 'A' && code <= 'Z')
        return code - 'A' + 'a';
    constexpr const char* from = "!@#$%^&*()_+{}<>~:\"?";
    constexpr const char* to = "1234567890-=[],.`;'/";
    if (code > 0 && code < 128)
        if (const char* p = std::strchr(from, code); p != nullptr && *p != 0)
            return to[p - from];
    return code;
}

// The classic tracker keyboard's note keys: one octave on Z … / (sharps on S D G H J L ;), the next on Q … ]
// (sharps on 2 3 5 6 7 9 0 =). Semitones from C of OCT; C to E of the upper octave have two keys each.
constexpr struct
{
    char key;
    int semitone;
} kNoteKeys[] = {{'z', 0},  {'s', 1},  {'x', 2},  {'d', 3},  {'c', 4},  {'v', 5},  {'g', 6},  {'b', 7},  {'h', 8},
                 {'n', 9},  {'j', 10}, {'m', 11}, {'q', 12}, {'2', 13}, {'w', 14}, {'3', 15}, {'e', 16}, {'r', 17},
                 {'5', 18}, {'t', 19}, {'6', 20}, {'y', 21}, {'7', 22}, {'u', 23}, {'i', 24}, {'9', 25}, {'o', 26},
                 {'0', 27}, {'p', 28}, {'[', 29}, {'=', 30}, {']', 31}, {',', 12}, {'l', 13}, {'.', 14}, {';', 15},
                 {'/', 16}};

std::vector<Binding> makeDefaults()
{
    namespace C = sp16::Control;
    std::vector<Binding> b;
    for (const auto& k : kNoteKeys) // the first 32 give each note its row key (Q … for the upper octave's C to E)
        b.push_back({static_cast<Control>(static_cast<int>(C::ExtNote1) + k.semitone), k.key});
    const Binding rest[] = {
        {C::ExtRowUp, kKeyUp},
        {C::ExtRowDown, kKeyDown},
        {C::ExtPageUp, kKeyPageUp},
        {C::ExtPageDown, kKeyPageDown},
        {C::ExtTop, kKeyHome},
        {C::ExtBottom, kKeyEnd},
        {C::ExtFieldLeft, kKeyLeft},
        {C::ExtFieldRight, kKeyRight},
        {C::ExtTrackNext, kKeyTab},
        {C::ExtTrackPrev, kKeyTab, kModShift},
        {C::ExtOctaveDown, kKeyKpDivide},
        {C::ExtOctaveDown, kKeyF1 + 8},
        {C::ExtOctaveUp, kKeyKpMultiply},
        {C::ExtOctaveUp, kKeyF1 + 9},
        {C::ExtStepDown, kKeyDown, kModCtrl},
        {C::ExtStepUp, kKeyUp, kModCtrl},
        {C::ExtInsPrev, kKeyLeft, kModCtrl},
        {C::ExtInsNext, kKeyRight, kModCtrl},
        {C::ExtInsertRow, kKeyInsert},
        {C::ExtDeleteRow, kKeyBackspace},
        {C::ExtNoteOff, '`'},
        {C::ExtClear, kKeyDelete},
        {C::ExtPlayStop, ' '},
        {C::ExtScope, 'o', kModCtrl}, // TRACKER's track scopes OFF / SMALL / LARGE
        {C::Rec, kKeyEscape},
        {C::SelectorPush, kKeyReturn},
        {C::Back, 'b', kModCtrl},
        {C::Home, 'h', kModCtrl},
        {C::ExtCopy, 'c', kModCtrl},
        {C::ExtPaste, 'v', kModCtrl},
        {C::ExtUndo, 'z', kModCtrl},
        {C::ExtRedo, 'z', kModCtrl | kModShift},
        {C::ExtMixer, '1', kModCtrl},
        {C::ExtBrowse, '2', kModCtrl},
        {C::ExtUtility, '3', kModCtrl},
        {C::ExtProject, '4', kModCtrl},
        {C::Bar1, kKeyF1},
        {C::Bar2, kKeyF1 + 1},
        {C::Bar3, kKeyF1 + 2},
        {C::Bar4, kKeyF1 + 3},
        {C::PadModeTrack, kKeyF1 + 4},
        {C::PadModeMute, kKeyF1 + 5},
        {C::PadModeSlice, kKeyF1 + 6},
        {C::PadModeScale, kKeyF1 + 7},
        {C::Scene, kKeyF1 + 10},
        {C::Pattern, kKeyF1 + 11},
    };
    for (const auto& r : rest)
        b.push_back(r);
    return b;
}
} // namespace

const std::vector<Binding>& defaultBindings()
{
    static const std::vector<Binding> kDefaults = makeDefaults();
    return kDefaults;
}

unsigned bindingMods(unsigned mods) noexcept
{
    unsigned m = mods & (kModShift | kModCtrl);
    if ((mods & kModCmd) != 0)
        m |= kModCtrl;
    return m;
}

hal::Control defaultControl(int code, unsigned mods) noexcept
{
    code = normalise(code);
    const unsigned m = bindingMods(mods);
    for (const unsigned want : {m, m & ~static_cast<unsigned>(kModShift)}) // Shift as part of the binding, then not
        for (const auto& b : defaultBindings())
            if (b.code == code && b.mods == want)
                return b.control;
    return hal::kNoControl;
}

bool repeats(hal::Control c) noexcept
{
    return c >= sp16::Control::ExtRowUp && c <= sp16::Control::ExtInsNext;
}

void KeyMap::press(int code, Control c, std::int16_t value, std::int64_t t, std::vector<hal::ControlEvent>& out)
{
    if (heldCount_ < static_cast<int>(held_.size()))
        held_[static_cast<std::size_t>(heldCount_++)] = {code, c};
    out.push_back({hal::ControlEvent::Kind::Press, c, value, hal::kSourceKeyboard, t});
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
        return true; // KEYBOARD MAP's capture

    // Text popup open (UI-122): only Esc (BACK: cancel) and Return (SELECT push) keep a meaning.
    if (textMode_)
    {
        if (code != kKeyEscape && code != kKeyReturn)
            return false;
        bool isDown = false;
        for (int i = 0; i < heldCount_; ++i)
            isDown = isDown || held_[static_cast<std::size_t>(i)].code == code;
        if (! repeat && ! isDown)
            press(code, code == kKeyEscape ? sp16::Control::Back : sp16::Control::SelectorPush, 0, t, out);
        return true;
    }

    Control c = defaultControl(code, mods);
    if (resolver_ != nullptr) // the user's key map
        c = resolver_->resolve(code, bindingMods(mods), c);
    if (c == hal::kNoControl)
        return false;
    bool held = false;
    for (int i = 0; i < heldCount_; ++i)
        held = held || held_[static_cast<std::size_t>(i)].code == code;
    if ((repeat || held) && ! repeats(c))
        return true; // auto-repeat is ignored for notes, pads and buttons (UI-121)
    // Alt = fine: SHIFT around the press (not while Shift is held).
    const bool wrap = (mods & kModAlt) != 0 && repeats(c) && ! shift_;
    if (wrap)
        out.push_back({hal::ControlEvent::Kind::Press, sp16::Control::Shift, 0, hal::kSourceKeyboard, t});
    if (repeat || held) // a cursor key held down: one more press (its release comes with the key's)
        out.push_back({hal::ControlEvent::Kind::Press, c, 0, hal::kSourceKeyboard, t});
    else if (sp16::isPad(c) || sp16::isNoteKey(c))
        press(code, c, static_cast<std::int16_t>(accent_ ? 127 : velocity_), t, out);
    else
    {
        if (c == sp16::Control::ExtAccent)
            accent_ = true;
        press(code, c, 0, t, out);
    }
    if (wrap)
        out.push_back({hal::ControlEvent::Kind::Release, sp16::Control::Shift, 0, hal::kSourceKeyboard, t});
    return true;
}
} // namespace deck::sp16::keyboard
