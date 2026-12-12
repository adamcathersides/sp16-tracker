// The shell's view state: what the frame shows and every screen reads (selected track UI-205/UID-502, transport
// indicators, context-bar readouts, SHIFT and step-hold state UID-161/166, master meter, the track summaries HOME
// draws). The shell owns it, fills it from the engine feeds once per frame, and hands a pointer to every body widget
// (WidgetArgs::state). Strings are fixed buffers or views of storage that outlives the frame: reading it never
// allocates.
#pragma once

#include "core/Limits.h"
#include "deck/base/Compiler.h"

#include <array>
#include <cstdarg>
#include <cstdint>
#include <cstdio>
#include <string_view>

namespace gui
{
struct TrackSummary
{
    std::string_view name{};                     // the track's own name, else the sample / source name; empty = none
    std::string_view ownName{};                  // the track's own name (TRACK NAME); empty = none
    std::string_view sampleName{};               // the sample / source name (shown after an own name)
    std::string_view typeBadge = "SMPL";         // SMPL / THRU / MIDI / AS-1
    std::string_view stretchBadge = "OFF";       // OFF / RSMPL / M.TMP
    std::string_view loopGlyph = "\xE2\x86\x92"; // → one shot (home.md "Tile status glyphs")
    bool hasContent = false;
    bool muted = false, soloed = false, missing = false;
    bool unsavedTake = false; // plays a recorded take not saved yet: the tile's UNSAVED TAKE badge (sampling.md W3)
    double lastHitMs = -1e9; // trigger flash start (pad hit or meter feed)
    // SET SCALE's selected key (the manual's 1.6: the key last selected by pressing a pad, drawn white): the pitch that
    // pad played, as semitones over the track's PITCH (SAMPLE) or the MIDI note (MIDI / AS-1); kNoKey = none yet.
    static constexpr int kNoKey = -10000;
    int scaleKey = kNoKey;
    float levelDb = -120.0f; // mini level
    float loading = -1.0f;   // 0–1 while the pool loads the track's sample (UI-410), < 0 = not loading
};

// A short fixed text (BPM "120.0", position "001:01:01"): set with printf-style formatting, read as a view.
template <std::size_t N> struct FixedText
{
    char text[N]{};
    int length = 0;
    FixedText() = default;
    FixedText(std::string_view s) { set(s); } // NOLINT: implicit from literals in fixtures
    void set(std::string_view s) noexcept
    {
        length = static_cast<int>(s.size() < N - 1 ? s.size() : N - 1);
        for (int i = 0; i < length; ++i)
            text[i] = s[static_cast<std::size_t>(i)];
        text[length] = 0;
    }
    DECK_PRINTF_FORMAT(2, 3) void format(const char* fmt, ...) noexcept
    {
        std::va_list args;
        va_start(args, fmt);
        const int n = std::vsnprintf(text, N, fmt, args);
        va_end(args);
        length = n < 0 ? 0 : (n < static_cast<int>(N) ? n : static_cast<int>(N) - 1);
    }
    std::string_view view() const noexcept { return {text, static_cast<std::size_t>(length)}; }
};

struct UiState
{
    int selectedTrack = 1; // 1–16, persists across screens (UID-502)
    int scene = 1, pattern = 1;
    bool playing = false, recArmed = false, dirty = false;
    bool shift = false; // SHIFT held: fine steps + FINE captions (UID-161)
    int screenRec = -1; // fork: a screen's own REC state for the REC lamp (TRACKER's EDIT), −1 = none
    // fork: TRACKER's sample slots on the STEP / BAR keys: the page (BAR 1–4, 0–3; −1 = the keys are the sequencer's),
    // the selected slot (0–63, −1 = none) and which of the 64 slots hold a sample (bit n = slot n).
    int screenStepPage = -1, screenStepSelected = -1;
    std::uint64_t screenStepLoaded = 0, screenStepPlugins = 0; // …and which of them are PLUGIN instruments
    int screenStepQueued = -1; // fork, P3c: JAM's queued pattern (its STEP blinks), −1 = none
    // fork: LIVE's pattern COLOURS on the STEP keys (0xRRGGBB, −1 = none) for the 64 patterns of the 4 BAR banks; all
    // −1 on other screens (Developer 2026-12-12: a coloured pattern with notes lights dim in its colour).
    std::array<std::int32_t, 64> screenStepColours = [] {
        std::array<std::int32_t, 64> c {};
        c.fill(-1);
        return c;
    }();
    // fork: the pattern ARRANGER's colour picker (track.patternColour) edits, and its colour when it opened.
    int colourPattern = 0, colourStart = -1;
    int arrangerReturn = -1; // fork: ARRANGER's cursor to restore when the picker returns there (−1 = none)
    int browseInstrument = -1; // fork: the instrument slot LOAD INSTRUMENT (track.browseInstrument) loads into
    // fork, P2 POOL: the context bar's INSTRUMENT chip (tracker mode; −1 = step mode: SCENE | PATTERN as before) — the
    // selected pool slot 0–63, its label ("" = empty), whether it is a plug-in. Filled by the app every frame.
    int pool = -1;
    FixedText<40> poolName{};
    bool poolPlugin = false;
    bool poolOpen = false; // the POOL panel is open (the SCENE lamp and the chip show it)
    // fork, DESIGN-v2 §2b: the FX pages (FX1 / FX2, SELECT FX, the effect knobs) edit this pool instrument's own FX —
    // set by the INSTRUMENT MENU; −1 (the TRACK MENU, the MIXER) = the selected track's (the channel's).
    int fxInstrument = -1;
    // fork, P3 JAM: the pads' mode (= domain::PadMode: 0 PLAY, 1 TRACK, 2 MUTE, 3 SLICE, 4 SCALE), set by the app.
    int padMode = 0;
    int stepHeld = 0;   // 1–16 while a step key is held (UID-166), 0 = none
    int shownBar = 0;   // 0–3: the bar the step keys show, toggle and lock on (the BAR keys, SEQUENCE's BAR)
    int stepEntry = 0;  // SEQUENCE's TRIGGER TYPE, what a step key enters: 0 FULL, 1 HALF, 2 PARAM (SEQ-011)
    // BYPASS mode (UI-221): lit by the context bar's BYPASS; while on, a tap or push on a bypassable module toggles
    // its bypass instead of focusing or opening it. Ends with a second BYPASS tap or when the screen changes.
    bool bypassMode = false;
    FixedText<12> bpm{"120.0"}, quantize{"1/16"}, position{"001:01:01"};
    // Fork (ARRANGER, DESIGN-v2 §2c): the readout's caption — the app sets "POS · PAT · ROW" (song position, pattern,
    // row) with `position` in that form; a tap on it opens ARRANGER.
    std::string_view positionCaption = "BAR:BEAT:STEP";
    FixedText<20> positionTag{}; // fork (ARRANGER LOOP, 0.3.0): "LOOP 02–05" in place of the caption, empty = none
    std::string_view syncBadge{}; // empty = INTERNAL (hidden); "MIDI" / "LINK"
    bool syncLost = false;
    double midiInAtMs = -1e9, midiOutAtMs = -1e9;
    float masterDb[2] = {-120.0f, -120.0f}, masterPeakDb[2] = {-120.0f, -120.0f};
    double masterPeakAtMs[2] = {0, 0};
    float masterGain = 1.0f;
    std::array<TrackSummary, core::kTracks> tracks{};
    bool dark = true;          // UID-051 (SET preference), default dark
    bool reduceMotion = false; // UID-066
    // The SCENE | PATTERN context item is greyed (UI-206): set by the body each frame while switching is
    // blocked (SAMPLING/EDIT open, SMP-008; the song plays, ARR-007); the shell clears it on every screen entry.
    bool sceneLocked = false;
    // The sampler records / waits (SAMPLING/EDIT, LIVE SAMPLING: UID-777) — the status-row REC shows it too;
    // set by the body each frame (blinking in standby), cleared on every screen entry.
    bool samplerRec = false;
    // The pads' MUTE key, for the status row's MUTE / SOLO badge: Mute = MUTE pad mode (pads toggle mutes), Solo = the
    // MUTE key held (pads toggle solos); Latch = the mute latch's MUTE + TRACK gesture is open, Armed = tracks are
    // armed to change at the pattern end. Set by the composition root every frame from the pad controller.
    enum class PadMuteView : std::uint8_t { None, Mute, Solo, Latch, Armed } padMuteView = PadMuteView::None;
    // Which THRU / sampling SOURCE the running devices deliver: the view "audio.inputs" (gui/popups/InputSourcesView.h);
    // a THRU track's `missing` is set by the app from it.

    // The pattern step (1–64) the held step key locks: its step in the shown bar; 0 = none held.
    int heldPatternStep() const noexcept
    {
        return stepHeld > 0 ? (shownBar & 3) * (core::kStepsPerPattern / 4) + stepHeld : 0;
    }
    const TrackSummary& selected() const noexcept { return tracks[static_cast<std::size_t>((selectedTrack - 1) & (core::kTracks - 1))]; }
    // engine::ParamChange scope of a track parameter of the selected track in the current scene.
    std::uint16_t trackScope(int track1Based = 0) const noexcept
    {
        const int t = track1Based > 0 ? track1Based : selectedTrack;
        return static_cast<std::uint16_t>(((scene - 1) & (core::kScenes - 1)) << 4 | ((t - 1) & (core::kTracks - 1)));
    }
};
} // namespace gui
