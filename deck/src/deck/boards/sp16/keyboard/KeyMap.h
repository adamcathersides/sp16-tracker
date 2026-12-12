// The computer keyboard → logical controls. Fork 0.2.2 (Developer 2026-12-12: "the note keys need to be exactly like a
// traditional tracker", "allow all of these keys to be customizable"): the default map is a classic tracker keyboard
// (kDefaultBindings below) — two octaves of note keys (Z = C of OCT, Q = an octave up), the cursor on the arrows /
// PgUp / PgDn / Home / End / Tab, Esc = EDIT (REC), Space = PLAY / STOP, Ctrl / Cmd shortcuts — every binding a key
// with modifiers (Ctrl and Cmd count as one), all remappable (KeyBindings). Auto-repeat reaches the cursor keys and is
// ignored for notes, pads and other buttons; Alt + row up / down is SHIFT + it (fine); the text-popup mode keeps only
// Esc and Return (UI-122). Originally freesp16's panel-style map (UI-120…122). Device-independent and
// toolkit-independent (keys are KeyCode values); the X11 and Wayland input readers feed it. Ported from v1
// platform/host/input/KeyMap (no longer a JUCE listener). The user's remapping (KEYBOARD MAP) plugs in through
// KeyResolver, implemented above the platform; pad hits reach the engine through the panel (QueuedPanel::inject).
//
// Details the spec leaves open (our choices):
//  - Alt + a repeatable key (row up / down …) is sent wrapped in Shift Press/Release (SHIFT + it = fine), because
//    ControlEvent has no fine flag; nothing is wrapped while Shift is physically held.
//  - Shift is the panel's SHIFT: a binding with Shift (Shift + Tab) wins over the same key without it, else Shift +
//    key = SHIFT + the key's control (Shift + Esc = SHIFT + REC = FOLLOW).
//  - Typed text in the text mode is the window's (ui::Shell::typeText); ControlEvent has no Text kind.
#pragma once

#include "deck/hal/Controls.h"

#include <array>
#include <cstdint>
#include <vector>

namespace deck::sp16::keyboard
{
// Printable keys are their lower-case ASCII code; the others:
enum KeyCode : int
{
    kKeyF1 = 0x10001, // … kKeyF1 + 11 = F12
    kKeyLeft = 0x10020, kKeyRight, kKeyUp, kKeyDown, kKeyReturn, kKeyEscape, kKeyHome, kKeyDelete, kKeyBackspace,
    kKeyPageUp, kKeyPageDown, kKeyEnd, kKeyInsert, kKeyTab, kKeyKpDivide, kKeyKpMultiply, // fork 0.2.2
};
enum KeyModifier : unsigned { kModShift = 1, kModCtrl = 2, kModAlt = 4, kModCmd = 8 };

// The user's key map, implemented above the platform (controllers/). Message/UI thread.
class KeyResolver
{
public:
    virtual ~KeyResolver() = default;
    // True when the key was taken (a KEYBOARD MAP capture in progress).
    virtual bool offer(int code, unsigned mods) = 0;
    // The control for the key, given the default (hal::kNoControl = unmapped).
    virtual hal::Control resolve(int code, unsigned mods, hal::Control fallback) = 0;
};

// One default binding: a key with modifiers (kModCtrl covers Cmd; kModShift only where it is part of the binding).
struct Binding
{
    hal::Control control;
    int code;
    unsigned mods = 0;
};
// The default map, in KEYBOARD MAP's order; a control may have more than one key (its first is its row's).
const std::vector<Binding>& defaultBindings();
// The default control of a key with modifiers (hal::kNoControl = unmapped). Shift is tried as part of the binding first.
hal::Control defaultControl(int code, unsigned mods = 0) noexcept;
// The modifiers a binding compares (Cmd folded into Ctrl, Alt dropped: Alt means fine).
unsigned bindingMods(unsigned mods) noexcept;
// Keys that repeat while held (the cursor, octave, edit step, instrument).
bool repeats(hal::Control c) noexcept;

class KeyMap
{
public:
    // A key went down (repeat = auto-repeat) or up. Appends the logical events (pads carry their velocity).
    // Returns true when the key is mapped.
    bool key(int code, unsigned mods, bool down, bool repeat, std::int64_t timeNs, std::vector<hal::ControlEvent>& out);
    // The modifier state changed (Shift → `shift` Press/Release).
    void modifiers(unsigned mods, std::int64_t timeNs, std::vector<hal::ControlEvent>& out);
    // Releases every held key (focus lost).
    void releaseAll(std::int64_t timeNs, std::vector<hal::ControlEvent>& out);

    void setFixedVelocity(int v) noexcept { velocity_ = v < 1 ? 1 : (v > 127 ? 127 : v); }
    void setTextMode(bool on) noexcept { textMode_ = on; }
    // The remap layer (UI-120 "all keys remappable"); null = the plain default map.
    void setResolver(KeyResolver* resolver) noexcept { resolver_ = resolver; }

private:
    struct Held
    {
        int code;
        hal::Control control;
    };
    void press(int code, hal::Control c, std::int16_t value, std::int64_t t, std::vector<hal::ControlEvent>& out);

    std::array<Held, 32> held_ {};
    int heldCount_ = 0;
    bool shift_ = false, accent_ = false, textMode_ = false;
    int velocity_ = 100;
    KeyResolver* resolver_ = nullptr;
};
} // namespace deck::sp16::keyboard
