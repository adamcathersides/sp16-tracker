#include "deck/boards/sp16/keyboard/KeyBindings.h"

#include "deck/boards/sp16/Controls.h"

#include <charconv>

namespace deck::sp16::keyboard
{
namespace
{
using hal::Control;
constexpr int kFunctionKeys = 12;
constexpr int kCodeMask = 0xFFFFFF;

int codeOf(int chord) noexcept { return chord & kCodeMask; }
unsigned modsOf(int chord) noexcept { return static_cast<unsigned>(chord) >> 24; }

std::string baseName(int code)
{
    switch (code)
    {
    case 0: return "\xE2\x80\x94"; // —
    case ' ': return "SPACE";
    case kKeyLeft: return "LEFT";
    case kKeyRight: return "RIGHT";
    case kKeyUp: return "UP";
    case kKeyDown: return "DOWN";
    case kKeyReturn: return "RETURN";
    case kKeyEscape: return "ESC";
    case kKeyHome: return "HOME";
    case kKeyEnd: return "END";
    case kKeyDelete: return "DEL";
    case kKeyBackspace: return "BACKSPACE";
    case kKeyPageUp: return "PGUP";
    case kKeyPageDown: return "PGDN";
    case kKeyInsert: return "INS";
    case kKeyTab: return "TAB";
    case kKeyKpDivide: return "NUM /";
    case kKeyKpMultiply: return "NUM *";
    default: break;
    }
    if (code >= kKeyF1 && code < kKeyF1 + kFunctionKeys)
        return "F" + std::to_string(code - kKeyF1 + 1);
    if (code >= 'a' && code <= 'z')
        return std::string(1, static_cast<char>(code - 'a' + 'A'));
    if (code > ' ' && code < 127)
        return std::string(1, static_cast<char>(code));
    return "#" + std::to_string(code);
}
} // namespace

std::string keyName(int chord)
{
    if (chord == 0)
        return baseName(0);
    const unsigned m = modsOf(chord);
    std::string out;
    if ((m & kModCtrl) != 0)
        out += "CTRL+";
    if ((m & kModShift) != 0)
        out += "SHIFT+";
    return out + baseName(codeOf(chord));
}

KeyBindings::KeyBindings()
{
    for (const auto& b : defaultBindings())
        defaults_.try_emplace(b.control, chordOf(b.code, b.mods));
}

int KeyBindings::keyOf(Control c) const
{
    if (const auto it = overrides_.find(c); it != overrides_.end())
        return it->second;
    const auto d = defaults_.find(c);
    if (d == defaults_.end())
        return 0;
    for (const auto& [other, chord] : overrides_)
        if (chord == d->second && other != c)
            return 0; // its key went to another control
    return d->second;
}

std::vector<hal::KeyBindings::Row> KeyBindings::rows() const
{
    std::vector<Row> out;
    for (const auto& [c, chord] : defaults_) // std::map: the controls' order
    {
        const int now = keyOf(c);
        out.push_back({c, keyName(now), now != chord});
    }
    return out;
}

bool KeyBindings::capture(Control c)
{
    if (! defaults_.contains(c))
        return false;
    capturing_ = c;
    return true;
}

void KeyBindings::bind(Control c, int chord)
{
    std::erase_if(overrides_, [&](const auto& o) { return o.second == chord && o.first != c; });
    if (defaults_.at(c) == chord)
        overrides_.erase(c);
    else
        overrides_[c] = chord;
    ++revision_;
}

void KeyBindings::reset(Control c)
{
    const auto d = defaults_.find(c);
    if (d == defaults_.end())
        return;
    bind(c, d->second);
    if (capturing_ == c)
        capturing_ = hal::kNoControl;
}

bool KeyBindings::offer(int code, unsigned mods)
{
    if (capturing_ == hal::kNoControl)
        return false;
    if (code == kKeyEscape && bindingMods(mods) == 0)
    {
        capturing_ = hal::kNoControl; // cancelled
        return true;
    }
    bind(capturing_, chordOf(code, bindingMods(mods)));
    capturing_ = hal::kNoControl;
    return true;
}

Control KeyBindings::resolve(int code, unsigned mods, Control fallback)
{
    const unsigned m = bindingMods(mods);
    for (const unsigned want : {m, m & ~static_cast<unsigned>(kModShift)}) // with Shift as part of it, then not
        for (const auto& [c, chord] : overrides_)
            if (chord == chordOf(code, want))
                return c;
    if (fallback != hal::kNoControl && overrides_.contains(fallback))
        return hal::kNoControl; // the control moved to another key
    // The default key of a control whose row key was given to another control still answers only while that
    // key is not taken: a taken key belongs to its new control (handled above).
    return fallback;
}

std::string KeyBindings::save() const
{
    std::string out;
    for (const auto& [c, chord] : overrides_)
        out += (out.empty() ? "" : ",") + std::string(sp16::nameOf(c)) + "=" + std::to_string(chord);
    return out;
}

void KeyBindings::restore(std::string_view text)
{
    overrides_.clear();
    while (! text.empty())
    {
        const auto comma = text.find(',');
        const auto item = text.substr(0, comma);
        text = comma == std::string_view::npos ? std::string_view {} : text.substr(comma + 1);
        const auto eq = item.find('=');
        if (eq == std::string_view::npos)
            continue;
        const auto c = sp16::controlFromName(item.substr(0, eq));
        int chord = 0;
        const auto v = item.substr(eq + 1);
        const bool parsed = std::from_chars(v.data(), v.data() + v.size(), chord).ec == std::errc {};
        if (! c || ! defaults_.contains(*c) || ! parsed || codeOf(chord) <= 0)
            continue;
        bind(*c, chord);
    }
    ++revision_;
}
} // namespace deck::sp16::keyboard
