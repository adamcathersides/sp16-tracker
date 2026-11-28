// What the effect screens and TRACK MENU's FX cards know about the effect slots (v1 ui/screens/effects/FxSlots.h
// FxSlotAccess, read through fx::environment()): view "fx.slots" — the four slots of the selected track in the
// current scene (FX1 / FX2 inserts, the scene's SEND and MASTER), each with the effect it holds, its name and icon,
// its bypass and the six knob keys its strip binds. The app fills it from the model's effect slots and the effect
// descriptors; null = every slot NONE (v1's fresh slots). Edits go through UiCommands (Commands.md).
#pragma once

#include "base/Limits.h"

#include <array>
#include <cstdint>
#include <string_view>

namespace gui::screens
{
enum class FxSlot : std::uint8_t
{
    Fx1,
    Fx2,
    Send,
    Master
};

// Knob-strip tab and SELECT FX title note of a slot (screens/effects.md "Knob strip").
constexpr std::string_view fxTab(FxSlot s) noexcept
{
    constexpr std::string_view t[] = {"FX1", "FX2", "SEND FX", "MASTER FX"};
    return t[static_cast<int>(s)];
}
// v1's NONE id; an empty id means the same (FX-091: a fresh slot is Off).
constexpr bool fxIsNone(std::string_view id) noexcept
{
    return id.empty() || id == "none";
}

struct FxSlotView
{
    std::string_view effect {}; // descriptor id; empty / "none" = NONE
    std::string_view name {};   // display name ("DELAY"); empty = the id
    std::string_view icon {};   // icon id (EffectIcon); empty = the effect id's own, else EXT
    bool bypass = false;
    // The strip's six knob keys (the synced forms while the effect's SYNC is on); empty = an empty column.
    std::array<std::string_view, base::kKnobs> columns {};
};

struct FxSlotsView
{
    std::array<FxSlotView, 4> slots {}; // by FxSlot
    std::uint32_t changes = 0;          // bumps on every change (strips rebind)
};

inline const FxSlotView& fxSlotOf(const FxSlotsView* v, FxSlot s) noexcept
{
    static constexpr FxSlotView kNone {};
    return v == nullptr ? kNone : v->slots[static_cast<std::size_t>(s)];
}
} // namespace gui::screens
