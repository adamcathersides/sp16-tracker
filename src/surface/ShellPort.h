// What the physical UI needs of the touch-screen shell (plan §12.3): the surface may not include gui/, so the app
// implements this port over gui::Shell (app/SurfaceHost). The surface names screens by Destination, never by a screen
// id, and asks the current screen's capture mask instead of comparing screen ids (plan §2 rule 3).
#pragma once

#include "deck/hal/Controls.h"

#include <array>
#include <cstdint>

namespace surface
{
// The screens a key chord opens (KeyChords.h). The app maps each to its screen (SET SCALE: the selected track's —
// SET SCALE (MIDI) on MIDI / AS-1 tracks — with its breadcrumb parent first, so BACK returns there).
enum class Destination : std::uint8_t
{
    SetScale,     // SHIFT + lit SCALE
    SetSlice,     // SHIFT + lit SLICE
    LiveSampling, // SHIFT + TRACK
};

// Controls the current screen takes for itself (its body handles them; the surface leaves them alone).
enum Capture : std::uint32_t
{
    kCaptureNone = 0,
    kCapturePads = 1u << 0,  // pads: the screen's (SAMPLING/EDIT, SCENE MANAGER's pad tab)
    kCaptureSteps = 1u << 1, // step keys: the screen's step editor (SEQUENCE)
    kCaptureBars = 1u << 2,  // BAR keys (SEQUENCE)
    kCaptureRec = 1u << 3,   // REC: the sampler's (SAMPLING/EDIT, LIVE SAMPLING)
    kSharePads = 1u << 4,    // the screen sees the pads too; the surface still plays them (SCENE MANAGER's track tab)
    kCaptureMuteKey = 1u << 5, // fork: the MUTE pad-mode key (TRACKER: OFF, the note stop)
};

class ShellPort
{
public:
    virtual ~ShellPort() = default;

    // The event goes on to the shell (navigation, encoders, the screen's body).
    virtual void forward(const hal::ControlEvent& e, double nowMs) = 0;
    // The one selected track (TRK-041), 0-based; the shell's UI state holds it.
    virtual int selectedTrack() const = 0;
    virtual void selectTrack(int track0) = 0;
    // The bar the step keys show, 0–3; the shell's UI state holds it (the BAR keys and SEQUENCE's BAR set it), so a
    // step key toggles and a held step key locks the same step.
    virtual int shownBar() const = 0;
    virtual void showBar(int bar0) = 0;
    virtual int stepEntry() const { return 0; } // SEQUENCE's TRIGGER TYPE: 0 FULL, 1 HALF, 2 PARAM
    // A pad hit for the screen's track tiles (HOME's flash).
    virtual void trackHit(int /*track0*/, double /*nowMs*/) {}
    virtual bool showing(Destination) const = 0;
    virtual void open(Destination) = 0;
    virtual void back() = 0;
    // The current screen's Capture bits.
    virtual std::uint32_t captures() const { return kCaptureNone; }
    // Fork: a screen that takes REC shows its own REC state on the REC lamp (TRACKER: EDIT); −1 = none.
    virtual int screenRecLamp() const { return -1; }
    // Fork: a screen that uses the STEP / BAR keys as sample slots (TRACKER: STEP = slot of the page, BAR = page).
    struct ScreenSlots
    {
        int page = -1;        // 0–3, −1 = none (the keys show the sequencer)
        int selected = -1;    // 0–63, −1 = none
        std::uint64_t loaded = 0; // bit n = slot n holds an instrument
        std::uint64_t plugins = 0; // bit n = slot n is a PLUGIN instrument (blue)
        int queued = -1;           // fork, P3c: JAM's queued pattern (blinks), −1 = none
        // fork: LIVE's pattern COLOURS (0xRRGGBB, −1 = none): a loaded slot lights dim in its colour, not amber.
        std::array<std::int32_t, 64> colours = [] {
            std::array<std::int32_t, 64> c {};
            c.fill(-1);
            return c;
        }();
    };
    virtual ScreenSlots screenSlots() const { return {}; }
    // Fork, P2 POOL: the SCENE key opens / closes the POOL panel in tracker mode: −1 = not tracker mode (SCENE is
    // freesp16's), 0 = closed, 1 = open (its lamp lit).
    virtual int poolKey() const { return -1; }
    virtual void togglePool() {}
    // The coarse steps of the column encoder `knob0` turns (its span for the acceleration cap; 0 = never accelerate:
    // enums, ON/OFF, nothing bound).
    virtual long long knobSteps(int /*knob0*/) const { return 0; }
    // USB STOP held: safely eject the removable media (BM; needs the platform's safeEject capability).
    virtual void safeEject() {}
};
} // namespace surface
