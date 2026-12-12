// KEYBOARD MAP (UI-120 "all keys remappable"): the user's overrides of the default key map (KeyMap.h's
// defaultBindings), as the KeyMap's KeyResolver and the platform's hal::KeyBindings. A binding is a key with
// modifiers (Ctrl / Cmd, Shift: a "chord", code | mods << 24); fork 0.2.2: any key can be bound (arrows, Tab, Esc …),
// Esc cancels a capture. A control bound to another key no longer answers to its default keys; a key taken from
// another control leaves that one without a key ("—"). Saved as "<control>=<chord>,…" (a plain code = no modifiers,
// as before). Message / UI thread.
#pragma once

#include "deck/boards/sp16/keyboard/KeyMap.h"
#include "deck/hal/Input.h"

#include <map>

namespace deck::sp16::keyboard
{
// "Z", "1", "F1", "SPACE", "ESC", "PGUP", "CTRL+Z", "SHIFT+TAB" … (a chord: code | mods << 24)
std::string keyName(int chord);
constexpr int chordOf(int code, unsigned mods) noexcept { return code | static_cast<int>(mods << 24); }

class KeyBindings final : public hal::KeyBindings, public KeyResolver
{
public:
    KeyBindings();

    // hal::KeyBindings
    std::vector<Row> rows() const override;
    bool capture(hal::Control c) override;
    void cancelCapture() override { capturing_ = hal::kNoControl; }
    hal::Control capturing() const override { return capturing_; }
    void reset(hal::Control c) override;
    std::string save() const override;
    void restore(std::string_view text) override;
    std::uint64_t revision() const noexcept override { return revision_; }

    // KeyResolver
    bool offer(int code, unsigned mods) override;
    hal::Control resolve(int code, unsigned mods, hal::Control fallback) override;

    // The key `c` answers to now (a chord; 0 = none).
    int keyOf(hal::Control c) const;

private:
    void bind(hal::Control c, int code);

    std::map<hal::Control, int> defaults_;  // each control's first default chord (defaultBindings' order)
    std::map<hal::Control, int> overrides_; // control → its chord, when not the default
    hal::Control capturing_ = hal::kNoControl;
    std::uint64_t revision_ = 0;
};
} // namespace deck::sp16::keyboard
