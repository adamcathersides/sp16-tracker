// ContextBar (components/frame.md "ContextBar", "ContextItem", "MenuButton", "TrackContextBox"; UID-002, UID-115,
// UID-305, UI-207, UI-343): y 40–136 on surface-1 with a 1 lpx border bottom edge. Slot A = PROJECT or BACK, B = BPM |
// QUANTIZE, C = the INSTRUMENT chip (fork, P2 POOL), D = the position readout, E = the menu buttons on top-level
// screens, the selected track's box on track screens, or the PRESET card of a slot with presets (the FX pages, MASTER /
// SEND FX).
// Hit-testing returns which item a touch lands on; the shell decides what it opens.
#pragma once

#include "gui/core/ScreenSpec.h"
#include "gui/core/Widget.h"

#include <string_view>

namespace gui
{
struct ContextBarModel
{
    ContextBarKind kind = ContextBarKind::Menu;
    bool back = false; // slot A shows BACK (PROJECT pages and track screens, UI-343)
    std::string_view bpm = "120.0", quantize = "1/16", position = "001:01:01", positionCaption = "BAR:BEAT:STEP";
    std::string_view positionTag{}; // fork (ARRANGER LOOP): shown instead of the readout caption (mod colour), empty = none
    bool playing = false;
    int menuSelected = -1;      // 0 TRACKS … 3 UTILITY, -1 none
    int pressed = -1;           // Item pressed (surface-3 for motion.fast)
    // TrackContext
    int track = 1;
    std::string_view trackName{}, badge{}; // the track's own name or "TRACK nn"; badge: MUTED while muted
    // PRESET card (gui/core/Presets.h): set by the shell when the screen's body shows a slot with presets; replaces
    // slot E's track box or menu buttons: the track chip, the caption ("PRESET · DELAY"), the preset's name ("Dub
    // Echo *" while modified: the "*" in warn), its origin badge and the ‹ › step buttons.
    bool preset = false;
    std::string_view presetCaption{}, presetName{}, presetOrigin{};
    bool presetModified = false, presetNone = false;
    std::string_view presetChip{}; // "" = the selected track's chip; else a neutral chip with this text (SEND, MST)
    // Fork, P2 POOL: slot C is the INSTRUMENT chip — the selected pool slot (0–63), its label ("" = EMPTY), a plug-in's
    // PLUG badge (0.10.0: a MIDI slot's MIDI); a tap opens the POOL panel.
    int poolSlot = 0;
    std::string_view poolName{};
    bool poolPlugin = false, poolMidi = false, poolOpen = false;
};

class ContextBar final : public Widget
{
public:
    enum Item : int
    {
        None = -1,
        SlotA = 0,
        Bpm,
        Quantize,
        Position,
        Menu0,
        Menu1,
        Menu2,
        Menu3,
        Menu4,
        Menu5,
        TrackBox,
        PresetCard, // the PRESET card: opens the PRESETS browser
        PresetPrev, // ‹ the previous preset
        PresetNext, // › the next preset
        Pool        // fork, P2: the INSTRUMENT chip in slot C (tracker mode)
    };
    // The PRESET card's parts in slot E.
    static RectF presetPrevRect() noexcept;
    static RectF presetNextRect() noexcept;
    void set(const ContextBarModel& m) noexcept { model_ = m; }
    const ContextBarModel& model() const noexcept { return model_; }
    RectF bounds() const noexcept override;
    void build(DrawList&, const UiContext&) const override;
    Item hit(float x, float y) const noexcept; // canvas lpx; 44 lpx hit areas are guaranteed by the 72 lpx items

private:
    ContextBarModel model_;
};
} // namespace gui
