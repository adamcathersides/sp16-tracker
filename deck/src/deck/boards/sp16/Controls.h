// The SP-16 board's control vocabulary (ported from v1 io/controllers/ControlSurface.h + ControlNames.cpp, spec
// 03-ui/control-surface.md §2.1): the unit's panel, its touch strip and screen, and the extension controls a computer
// keyboard or a MIDI controller may add. Every input device produces events in this one vocabulary; screens never
// know which device produced an event. The table below is the single source of truth: the controls, the spec names
// ("pad.1", "enc.3", "ext.undo"), the kind, the lamp and the value range all come from it.
//
// hal::Control is an opaque id; this board gives the ids their meaning: sp16::Control::Pad1 … are hal::Control values
// (the table's row numbers), the helpers below read the table.
//
// The table is the vocabulary of the SP-16 family: the DJS-1000 (boards/djs1000) runs the same panel with most of the
// same controls, and its own come last (HOT SLICE, the DJ section: TEMPO, SYNC, MASTER, FX, LIVE SAMPLING, the
// headphone level). New rows are only ever appended, so a control keeps its id.
//
// Columns: enum name, spec name, kind, lamp, largest value (0 = unbounded / n.a.), one-hot lamp group (1 = pad modes,
// 2 = strip mode indicators), part of the SP-16's reference set (false = extension controls a keyboard or MIDI
// controller may offer, and the DJS-1000's own).
#pragma once

#include "deck/hal/Controls.h"

#include <array>
#include <cstddef>
#include <optional>
#include <string_view>

namespace deck::sp16
{
// clang-format off
#define DECK_SP16_CONTROLS(X) \
    X(Pad1, "pad.1", Pad, Rgb, 127, 0, true) \
    X(Pad2, "pad.2", Pad, Rgb, 127, 0, true) \
    X(Pad3, "pad.3", Pad, Rgb, 127, 0, true) \
    X(Pad4, "pad.4", Pad, Rgb, 127, 0, true) \
    X(Pad5, "pad.5", Pad, Rgb, 127, 0, true) \
    X(Pad6, "pad.6", Pad, Rgb, 127, 0, true) \
    X(Pad7, "pad.7", Pad, Rgb, 127, 0, true) \
    X(Pad8, "pad.8", Pad, Rgb, 127, 0, true) \
    X(Pad9, "pad.9", Pad, Rgb, 127, 0, true) \
    X(Pad10, "pad.10", Pad, Rgb, 127, 0, true) \
    X(Pad11, "pad.11", Pad, Rgb, 127, 0, true) \
    X(Pad12, "pad.12", Pad, Rgb, 127, 0, true) \
    X(Pad13, "pad.13", Pad, Rgb, 127, 0, true) \
    X(Pad14, "pad.14", Pad, Rgb, 127, 0, true) \
    X(Pad15, "pad.15", Pad, Rgb, 127, 0, true) \
    X(Pad16, "pad.16", Pad, Rgb, 127, 0, true) \
    X(Step1, "step.1", Button, Rgb, 0, 0, true) \
    X(Step2, "step.2", Button, Rgb, 0, 0, true) \
    X(Step3, "step.3", Button, Rgb, 0, 0, true) \
    X(Step4, "step.4", Button, Rgb, 0, 0, true) \
    X(Step5, "step.5", Button, Rgb, 0, 0, true) \
    X(Step6, "step.6", Button, Rgb, 0, 0, true) \
    X(Step7, "step.7", Button, Rgb, 0, 0, true) \
    X(Step8, "step.8", Button, Rgb, 0, 0, true) \
    X(Step9, "step.9", Button, Rgb, 0, 0, true) \
    X(Step10, "step.10", Button, Rgb, 0, 0, true) \
    X(Step11, "step.11", Button, Rgb, 0, 0, true) \
    X(Step12, "step.12", Button, Rgb, 0, 0, true) \
    X(Step13, "step.13", Button, Rgb, 0, 0, true) \
    X(Step14, "step.14", Button, Rgb, 0, 0, true) \
    X(Step15, "step.15", Button, Rgb, 0, 0, true) \
    X(Step16, "step.16", Button, Rgb, 0, 0, true) \
    X(Bar1, "bar.1", Button, Mono, 0, 0, true) \
    X(Bar2, "bar.2", Button, Mono, 0, 0, true) \
    X(Bar3, "bar.3", Button, Mono, 0, 0, true) \
    X(Bar4, "bar.4", Button, Mono, 0, 0, true) \
    X(PadModeTrack, "padmode.track", Button, Mono, 0, 1, true) \
    X(PadModeMute, "padmode.mute", Button, Mono, 0, 1, true) \
    X(PadModeSlice, "padmode.slice", Button, Mono, 0, 1, true) \
    X(PadModeScale, "padmode.scale", Button, Mono, 0, 1, true) \
    X(Scene, "scene", Button, Mono, 0, 0, true) \
    X(Pattern, "pattern", Button, Mono, 0, 0, true) \
    X(Knob1, "enc.1", Encoder, None, 0, 0, true) \
    X(Knob2, "enc.2", Encoder, None, 0, 0, true) \
    X(Knob3, "enc.3", Encoder, None, 0, 0, true) \
    X(Knob4, "enc.4", Encoder, None, 0, 0, true) \
    X(Knob5, "enc.5", Encoder, None, 0, 0, true) \
    X(Knob6, "enc.6", Encoder, None, 0, 0, true) \
    X(Selector, "sel", Encoder, None, 0, 0, true) \
    X(SelectorPush, "sel.push", Button, None, 0, 0, true) \
    X(Play, "play", Button, Mono, 0, 0, true) \
    X(Stop, "stop", Button, Mono, 0, 0, true) \
    X(Rec, "rec", Button, Mono, 0, 0, true) \
    X(Shift, "shift", Button, None, 0, 0, true) \
    X(Back, "back", Button, None, 0, 0, true) \
    X(Home, "home", Button, None, 0, 0, true) \
    X(UsbStop, "usb.stop", Button, None, 0, 0, true) \
    X(Power, "power", Button, None, 0, 0, true) \
    X(StripMode, "strip.mode", Button, None, 0, 0, true) \
    X(StripHold, "strip.hold", Button, Mono, 0, 0, true) \
    X(AfsActive, "afs.active", Button, Mono, 0, 0, true) \
    X(AfsDrive, "afs.drive", Absolute, None, 1023, 0, true) \
    X(AfsCutoff, "afs.cutoff", Absolute, None, 1023, 0, true) \
    X(AfsResonance, "afs.resonance", Absolute, None, 1023, 0, true) \
    X(AfsHpCutoff, "afs.hpCutoff", Absolute, None, 1023, 0, true) \
    X(MainVolume, "main.volume", Absolute, None, 1023, 0, true) \
    X(Strip, "strip", Strip, None, 127, 0, true) \
    X(Screen, "screen", Screen, None, 2, 0, true) \
    X(StripLed1, "strip.led.1", LampOnly, Mono, 0, 0, true) \
    X(StripLed2, "strip.led.2", LampOnly, Mono, 0, 0, true) \
    X(StripLed3, "strip.led.3", LampOnly, Mono, 0, 0, true) \
    X(StripLed4, "strip.led.4", LampOnly, Mono, 0, 0, true) \
    X(StripLed5, "strip.led.5", LampOnly, Mono, 0, 0, true) \
    X(StripLed6, "strip.led.6", LampOnly, Mono, 0, 0, true) \
    X(StripLed7, "strip.led.7", LampOnly, Mono, 0, 0, true) \
    X(StripLed8, "strip.led.8", LampOnly, Mono, 0, 0, true) \
    X(StripModePitch, "strip.mode.pitch", LampOnly, Mono, 0, 2, true) \
    X(StripModeRepeat, "strip.mode.repeat", LampOnly, Mono, 0, 2, true) \
    X(StripModeUser1, "strip.mode.user1", LampOnly, Mono, 0, 2, true) \
    X(StripModeUser2, "strip.mode.user2", LampOnly, Mono, 0, 2, true) \
    X(AfsOver, "afs.over", LampOnly, Mono, 0, 0, true) \
    X(BarPosition1, "bar.position.1", LampOnly, Mono, 0, 0, true) \
    X(BarPosition2, "bar.position.2", LampOnly, Mono, 0, 0, true) \
    X(BarPosition3, "bar.position.3", LampOnly, Mono, 0, 0, true) \
    X(BarPosition4, "bar.position.4", LampOnly, Mono, 0, 0, true) \
    X(ExtCopy, "ext.copy", Button, None, 0, 0, false) \
    X(ExtPaste, "ext.paste", Button, None, 0, 0, false) \
    X(ExtClear, "ext.clear", Button, None, 0, 0, false) \
    X(ExtUndo, "ext.undo", Button, None, 0, 0, false) \
    X(ExtRedo, "ext.redo", Button, None, 0, 0, false) \
    X(ExtCue, "ext.cue", Button, None, 0, 0, false) \
    X(ExtErase, "ext.erase", Button, None, 0, 0, false) \
    X(ExtTap, "ext.tap", Button, None, 0, 0, false) \
    X(ExtNudgeDown, "ext.nudgeDown", Button, None, 0, 0, false) \
    X(ExtNudgeUp, "ext.nudgeUp", Button, None, 0, 0, false) \
    X(ExtAccent, "ext.accent", Button, None, 0, 0, false) \
    X(ExtMixer, "ext.mixer", Button, None, 0, 0, false) \
    X(ExtBrowse, "ext.browse", Button, None, 0, 0, false) \
    X(ExtUtility, "ext.utility", Button, None, 0, 0, false) \
    X(ExtProject, "ext.project", Button, None, 0, 0, false) \
    X(PadModeHotSlice, "padmode.hotslice", Button, Mono, 0, 1, false) \
    X(TempoFader, "tempo", Absolute, None, 1023, 0, false) \
    X(TempoRange, "tempo.range", Button, None, 0, 0, false) \
    X(TempoReset, "tempo.reset", Button, Mono, 0, 0, false) \
    X(Sync, "sync", Button, Mono, 0, 0, false) \
    X(Master, "master", Button, Mono, 0, 0, false) \
    X(FxOn, "fx.on", Button, Mono, 0, 0, false) \
    X(FxSelect, "fx", Button, Mono, 0, 0, false) \
    X(FxLevel, "fx.level", Absolute, None, 1023, 0, false) \
    X(LiveSampling, "livesampling", Button, Mono, 0, 0, false) \
    X(PhonesLevel, "phones.level", Absolute, None, 1023, 0, false) \
    /* fork 0.2.2: the tracker keyboard (keyboard/KeyMap.h) — 32 note keys (semitones from C of OCT) and the */ \
    /* cursor / edit keys; computer-keyboard only (no panel control), each remappable on KEYBOARD MAP          */ \
    X(ExtNote1, "ext.note.1", Button, None, 0, 0, false) \
    X(ExtNote2, "ext.note.2", Button, None, 0, 0, false) \
    X(ExtNote3, "ext.note.3", Button, None, 0, 0, false) \
    X(ExtNote4, "ext.note.4", Button, None, 0, 0, false) \
    X(ExtNote5, "ext.note.5", Button, None, 0, 0, false) \
    X(ExtNote6, "ext.note.6", Button, None, 0, 0, false) \
    X(ExtNote7, "ext.note.7", Button, None, 0, 0, false) \
    X(ExtNote8, "ext.note.8", Button, None, 0, 0, false) \
    X(ExtNote9, "ext.note.9", Button, None, 0, 0, false) \
    X(ExtNote10, "ext.note.10", Button, None, 0, 0, false) \
    X(ExtNote11, "ext.note.11", Button, None, 0, 0, false) \
    X(ExtNote12, "ext.note.12", Button, None, 0, 0, false) \
    X(ExtNote13, "ext.note.13", Button, None, 0, 0, false) \
    X(ExtNote14, "ext.note.14", Button, None, 0, 0, false) \
    X(ExtNote15, "ext.note.15", Button, None, 0, 0, false) \
    X(ExtNote16, "ext.note.16", Button, None, 0, 0, false) \
    X(ExtNote17, "ext.note.17", Button, None, 0, 0, false) \
    X(ExtNote18, "ext.note.18", Button, None, 0, 0, false) \
    X(ExtNote19, "ext.note.19", Button, None, 0, 0, false) \
    X(ExtNote20, "ext.note.20", Button, None, 0, 0, false) \
    X(ExtNote21, "ext.note.21", Button, None, 0, 0, false) \
    X(ExtNote22, "ext.note.22", Button, None, 0, 0, false) \
    X(ExtNote23, "ext.note.23", Button, None, 0, 0, false) \
    X(ExtNote24, "ext.note.24", Button, None, 0, 0, false) \
    X(ExtNote25, "ext.note.25", Button, None, 0, 0, false) \
    X(ExtNote26, "ext.note.26", Button, None, 0, 0, false) \
    X(ExtNote27, "ext.note.27", Button, None, 0, 0, false) \
    X(ExtNote28, "ext.note.28", Button, None, 0, 0, false) \
    X(ExtNote29, "ext.note.29", Button, None, 0, 0, false) \
    X(ExtNote30, "ext.note.30", Button, None, 0, 0, false) \
    X(ExtNote31, "ext.note.31", Button, None, 0, 0, false) \
    X(ExtNote32, "ext.note.32", Button, None, 0, 0, false) \
    X(ExtRowUp, "ext.rowUp", Button, None, 0, 0, false) \
    X(ExtRowDown, "ext.rowDown", Button, None, 0, 0, false) \
    X(ExtPageUp, "ext.pageUp", Button, None, 0, 0, false) \
    X(ExtPageDown, "ext.pageDown", Button, None, 0, 0, false) \
    X(ExtTop, "ext.top", Button, None, 0, 0, false) \
    X(ExtBottom, "ext.bottom", Button, None, 0, 0, false) \
    X(ExtFieldLeft, "ext.fieldLeft", Button, None, 0, 0, false) \
    X(ExtFieldRight, "ext.fieldRight", Button, None, 0, 0, false) \
    X(ExtTrackPrev, "ext.trackPrev", Button, None, 0, 0, false) \
    X(ExtTrackNext, "ext.trackNext", Button, None, 0, 0, false) \
    X(ExtOctaveDown, "ext.octaveDown", Button, None, 0, 0, false) \
    X(ExtOctaveUp, "ext.octaveUp", Button, None, 0, 0, false) \
    X(ExtStepDown, "ext.stepDown", Button, None, 0, 0, false) \
    X(ExtStepUp, "ext.stepUp", Button, None, 0, 0, false) \
    X(ExtInsPrev, "ext.insPrev", Button, None, 0, 0, false) \
    X(ExtInsNext, "ext.insNext", Button, None, 0, 0, false) \
    X(ExtInsertRow, "ext.insertRow", Button, None, 0, 0, false) \
    X(ExtDeleteRow, "ext.deleteRow", Button, None, 0, 0, false) \
    X(ExtNoteOff, "ext.noteOff", Button, None, 0, 0, false) \
    X(ExtPlayStop, "ext.playStop", Button, None, 0, 0, false) \
    X(ExtScope, "ext.scope", Button, None, 0, 0, false) \
// clang-format on

namespace detail
{
enum Row : std::uint16_t
{
#define DECK_X(e, name, kind, lamp, max, group, ref) e,
    DECK_SP16_CONTROLS(DECK_X)
#undef DECK_X
    kRows
};
} // namespace detail

// The controls: sp16::Control::Selector, sp16::Control::Pad1 … (hal::Control values).
namespace Control
{
#define DECK_X(e, name, kind, lamp, max, group, ref) \
    inline constexpr hal::Control e = static_cast<hal::Control>(detail::e);
DECK_SP16_CONTROLS(DECK_X)
#undef DECK_X
} // namespace Control

inline constexpr std::size_t kControlCount = detail::kRows;

inline constexpr std::array<hal::ControlInfo, kControlCount> kControls {{
#define DECK_X(e, name, kind, lamp, max, group, ref) \
    {name, hal::ControlKind::kind, hal::LampKind::lamp, max, group, ref},
    DECK_SP16_CONTROLS(DECK_X)
#undef DECK_X
}};

// One of this board's controls (not hal::kNoControl, not past the table).
constexpr bool isControl(hal::Control c) noexcept { return static_cast<std::size_t>(c) < kControlCount; }
// The control's row; c must be one of this board's controls (isControl).
constexpr const hal::ControlInfo& info(hal::Control c) noexcept { return kControls[static_cast<std::size_t>(c)]; }
// "" (not a null view: printf("%.*s") callers) for anything that is not one of the board's controls.
constexpr std::string_view nameOf(hal::Control c) noexcept
{
    return isControl(c) ? info(c).name : std::string_view {""};
}

constexpr std::optional<hal::Control> controlFromName(std::string_view name) noexcept
{
    for (std::size_t i = 0; i < kControlCount; ++i)
        if (kControls[i].name == name)
            return static_cast<hal::Control>(i);
    return std::nullopt;
}

// Groups addressed by 1-based number.
constexpr hal::Control nth(hal::Control first, int n) noexcept
{
    return static_cast<hal::Control>(static_cast<int>(first) + n - 1);
}
constexpr hal::Control pad(int n) noexcept { return nth(Control::Pad1, n); }
constexpr hal::Control step(int n) noexcept { return nth(Control::Step1, n); }
constexpr hal::Control knob(int n) noexcept { return nth(Control::Knob1, n); }
// How many pads and knobs the vocabulary has (from the table, so nothing else spells the number).
inline constexpr int kPadCount = static_cast<int>(Control::Pad16) - static_cast<int>(Control::Pad1) + 1;
inline constexpr int kKnobCount = static_cast<int>(Control::Knob6) - static_cast<int>(Control::Knob1) + 1;

constexpr bool isPad(hal::Control c) noexcept { return c >= Control::Pad1 && c <= Control::Pad16; }
constexpr bool isStep(hal::Control c) noexcept { return c >= Control::Step1 && c <= Control::Step16; }
constexpr bool isKnob(hal::Control c) noexcept { return c >= Control::Knob1 && c <= Control::Knob6; }
// Fork 0.2.2: a tracker keyboard note key, and its semitone above C of the octave (0–31).
constexpr bool isNoteKey(hal::Control c) noexcept { return c >= Control::ExtNote1 && c <= Control::ExtNote32; }
constexpr int noteKeySemitone(hal::Control c) noexcept { return static_cast<int>(c) - static_cast<int>(Control::ExtNote1); }
// 1-based index within its group (pad.5 → 5), 0 for single controls.
constexpr int indexOf(hal::Control c) noexcept
{
    return isPad(c)    ? static_cast<int>(c) - static_cast<int>(Control::Pad1) + 1
         : isStep(c)   ? static_cast<int>(c) - static_cast<int>(Control::Step1) + 1
         : isKnob(c)   ? static_cast<int>(c) - static_cast<int>(Control::Knob1) + 1
                       : 0;
}
// The pad fast path's index (hal::TriggerSink): 0-based, −1 for anything that is not a pad.
constexpr int padIndex(hal::Control c) noexcept { return isPad(c) ? indexOf(c) - 1 : -1; }
} // namespace deck::sp16
