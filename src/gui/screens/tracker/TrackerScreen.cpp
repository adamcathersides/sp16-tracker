// TRACKER (fork: DESIGN-v2.md). A tracker view of the current pattern: rows down (one per step),
// the 16 tracks across, a fixed cursor band the rows scroll through (the playing row while playing).
// Commands in Commands.md, data from the "tracker" view (TrackerView.h).
//
// Densities (the VIEW knob): AUTO picks the widest that fits all 16 tracks; FULL = NOTE VEL FX (the step's first
// lock and how many more), WIDE = NOTE VEL +n, MEDIUM = NOTE VEL, COMPACT = NOTE, RAIN = one glyph per cell. The
// cursor's track is always drawn FULL ("focus column") so a narrow view still edits.
//
// EDIT and FOLLOW work as in a classic tracker's pattern editor:
//   REC = EDIT mode on/off (a red border). Off: pads only sound their note. On: a pad writes its note at the cursor and
//   the cursor moves EDIT STEP rows; NOTE / VEL / clear / cut / paste edit (they do nothing with EDIT off).
//   SHIFT + REC = FOLLOW on/off (kept as a setting). While the pattern plays, FOLLOW ties the cursor to the playing row
//   (EDIT + FOLLOW + PLAY = live recording: a pad writes at the row being played, a hit late in a row on the next one);
//   with FOLLOW off the cursor stays where you put it and the playing row is a separate highlight, so you edit while
//   it plays.
// BLOCK: SHIFT + BAR 1 = mark (the block runs from the mark to the cursor; again: unmark), SHIFT + BAR 2 = copy,
//   SHIFT + BAR 3 = cut, SHIFT + BAR 4 = paste at the cursor. SHIFT + STEP 15 = insert a row on the cursor's track
//   (the rows below move down), SHIFT + STEP 16 = delete it (the rows below move up), in EDIT. A computer keyboard's Ctrl+C / Ctrl+V / Delete copy,
//   paste and clear (the block, else the cell).
// Panel: SELECT turn = row, SHIFT + SELECT turn = the field across all tracks (NOTE VEL VOL FX, then the next track; 0.2.1), SELECT push = OFF / clear the cell (below), SHIFT + SELECT
// push = NOTE ↔ VEL column (swapped, Developer 2026-12-11);
// SAMPLE SLOTS (Developer, 2026-12-07): STEP 1–16 = instrument slot 1–16 of the page (the current instrument: the pads play
// it, new notes get it), BAR 1–4 = the page (slots 01–10, 11–20, 21–30, 31–3F hex; setting tracker.slotPage). Lamps:
// the selected slot white, slots holding a sample amber, the page's BAR key lit. The selected slot's STEP again opens
// it: empty → LOAD INSTRUMENT (BROWSE into the slot; also the desktop BROWSE key), else its INSTRUMENT page. The footer
// names the current instrument. The cursor's track: the TRK knob or
// SHIFT + SELECT turn (field by field). Pads = notes (pad 1 = C of OCTAVE, the pad's velocity),
// written at the cursor, which then moves EDIT STEP rows; the note sounds while the pad is held (trk.audition).
// VIEW, OCTAVE and EDIT STEP are settings (tracker.view / .octave / .editStep): kept across screens and restarts.
// INS (B2): the step's instrument (01–64; .. = the track's last instrument, classic tracker). SHIFT + TRK·INS knob picks the instrument new
// notes get (kept as a setting); SHIFT + STEP 14 is free (FROM TRACK went with P1 one pool).
// SHIFT + STEP 13 opens INSTRUMENT (the instruments and their phrases; InstrumentScreen.cpp).
// Knobs: ROW (SHIFT: a beat) · TRACK · NOTE (± semitone at the cursor; below the lowest note OFF, then CUT) | VEL ·
// OCT·STEP (SHIFT: EDIT STEP) · VIEW. SHIFT + NOTE turn = insert (right) / delete (left) a cell at the cursor on its
// track (the notes below move down / up; Developer 2026-12-08). SELECT push: an empty cell gets OFF (the note stop),
// anything else is cleared. MUTE: a tap mutes / unmutes the cursor's track, MUTE held + pad n = track n (Developer
// 2026-12-08: the MUTE key no longer writes OFF).
// Computer keyboard (0.2.2, deck keyboard/KeyMap.h, remappable on KEYBOARD MAP): a classic tracker keyboard — note
// keys over two octaves from C of OCT (Z…/ and Q…]), ↑ ↓ rows (SHIFT / Alt: a beat), PgUp / PgDn 16 rows, Home / End
// top / bottom, ← → fields, Tab / Shift + Tab tracks, NUM / * octave, Ctrl + ↑ ↓ EDIT STEP, Ctrl + ← → the
// instrument, Insert / Backspace insert / delete a row, ` OFF, Esc EDIT, Space PLAY / STOP.
// Knob page 2 (Developer 2026-12-12): a tap on the strip's tab (TRACKER 1/2 ↔ PATTERN 2/2) swaps the knobs to PATTERN ·
// ROWS · LPB · COLOUR of the edited pattern (as ARRANGER's knobs; arr.rows / arr.lpb / arr.colour, trk.pattern).
// ROW is first so the desktop's ↑ ↓ (which turn the selected knob, column 1 at start) move through the rows.
#include "gui/screens/tracker/TrackerView.h"
#include "gui/screens/tracker/RowDirection.h"

#include "deck/boards/sp16/Controls.h"
#include "gui/core/Feeds.h"
#include "gui/widgets/Meter.h"
#include "gui/core/Layout.h"
#include "gui/core/Owners.h"
#include "gui/core/Touch.h"
#include "gui/core/UiState.h"
#include "gui/screens/Screens.h"
#include "gui/screens/TrackInfo.h"
#include "gui/theme/Draw.h"
#include "gui/widgets/ParamColumn.h"

#include <algorithm>
#include <array>
#include <utility>
#include <cmath>
#include <cstdint>
#include <cstdio>
#include <cstring>

namespace gui::screens
{
namespace
{
namespace L = layout;
namespace tk = ::gui::tokens;
using Kind = hal::ControlEvent::Kind;

enum class Density : int { Auto, Full, Wide, Medium, Compact, Rain };
constexpr int kDensities = 6;
constexpr std::string_view kDensityNames[kDensities] = {"AUTO", "FULL", "WIDE", "MEDIUM", "COMPACT", "RAIN"};

// Geometry (canvas lpx).
constexpr RectF kArea {16, L::contentTop, 1248, L::contentH};
constexpr float kHeadH = 28, kRowH = 20, kGutterW = 40, kFootH = 26; // kFootH: the current instrument's line
constexpr float kNoteW = 34, kInsW = 20, kVelW = 22, kVolW = 22, kFxW = 36, kFieldGap = 4;
constexpr float kVelX = kNoteW + kFieldGap + kInsW + kFieldGap; // VEL's offset in a column (after NOTE, INS)
constexpr float kVolX = kVelX + kVelW + kFieldGap;              // VOL's (0.2.0)
constexpr float kFxX = kVolX + kVolW + kFieldGap;               // the FX column's (fx1: Sxx, Wxx)
// Column width per density (index = Density): fields + the gap after the column.
constexpr float kColW[kDensities] = {0,
                                     kFxX + kFxW + 10, // FULL: NOTE INS VEL VOL FX
                                     kFxX + 10,        // WIDE: NOTE INS VEL VOL
                                     kNoteW + kFieldGap + kInsW + 10, // MEDIUM: NOTE INS
                                     kNoteW + 8,
                                     14};
constexpr float kCursorBand = 0.4f; // the cursor row's place in the rows area (above the middle, for editing)

// The cursor's field (SHIFT + SELECT push cycles them; a tap picks one): knob 3 / 4 edit it.
constexpr int kColNote = 0, kColVel = 1, kColVol = 2, kColFx = 3, kCols = 4;
// The FX column's commands (knob 3 on the FX field): none, S = play from slice, W = SEND AMOUNT (held; 0.2.0).
constexpr char kFxCommands[] = {0, 'S', 'W', 'Z'}; // Z (0.3.0): Z00 plain hit, Z01–Z16 = that phrase
constexpr int kPhraseMax = 16;                         // Zxx: the instrument's phrases, decimal
constexpr int kFxCommandCount = static_cast<int>(sizeof kFxCommands);
// The settings that keep VIEW, OCTAVE and EDIT STEP (utility/SettingsColumns.cpp).
constexpr std::string_view kSetView = "tracker.view", kSetOctave = "tracker.octave", kSetEditStep = "tracker.editStep",
                           kSetFollow = "tracker.follow", kSetInstrument = "tracker.currentInstrument",
                           kSetSlotPage = "tracker.slotPage", kSetScope = "tracker.scope",
                           kSetScopeLine = "tracker.scopeLine", kSetScopeMeter = "tracker.scopeMeter";
// Track waveforms ("scopes" in the code; Developer 2026-12-12): a lane under the headers, each track's output in its colour; OFF / SMALL / LARGE.
constexpr int kScopeSizes = 3;
constexpr float kScopeH[kScopeSizes] = {0, 20, 40};
constexpr std::string_view kScopeNames[kScopeSizes] = {"OFF", "SMALL", "LARGE"};
// WAVEFORM LINE (UTILITY › DISPLAY): half the trace's thickness in lpx — FINE ≈ 0.6, THIN ≈ 0.9 (default), MEDIUM ≈ 1.25,
// THICK ≈ 1.75 px on the unit (its 800 px show the 1280 lpx canvas).
constexpr float kScopeHalfLine[] = {0.5f, 0.7f, 1.0f, 1.4f};
constexpr int kScopeLines = static_cast<int>(std::size(kScopeHalfLine));
// The lane's level meter (Developer: "optionally a VU meter too, like the ones in the mixer"): two bars (L, R) right
// of the waveform in the mixer's zones and peak line, on a scale fitted to the lane (−48 dB … +3 dB).
constexpr float kLaneBarW = 4, kLaneBarGap = 2, kLaneMeterW = 2 * kLaneBarW + kLaneBarGap, kLaneMeterGap = 3;
constexpr float kLaneFloorDb = -48.0f, kLaneTopDb = 3.0f;
constexpr float kLaneMinWaveW = 16; // lpx: a narrower waveform beside the meter is left out
constexpr int kScopeShown = 128; // points drawn (of gui::ScopeSnapshot::kPoints): ≈ 10 ms, triggered on a rising zero
constexpr int kSlotsPerPage = core::kTracks, kSlotPages = 4; // STEP 1–16 × BAR 1–4
constexpr int kKnobs = core::kKnobs;
constexpr int kDeleteKey = core::kTracks, kInsertKey = kDeleteKey - 1, kFreeKey = kInsertKey - 1 /* SHIFT + STEP 14: free */, kPhraseKey = kFreeKey - 1; // SHIFT + STEP 13–16
constexpr int kMaxPattern = 255; // model::trk::kMaxPatterns − 1
// Instruments are numbered 01–64 on screen (STEP 1–16 × BAR 1–4); the engine pool holds more, unused for now.
constexpr int kMaxInstrument = 16 * 4 - 1;
constexpr std::size_t kTextChars = 24; // a formatted field or caption
constexpr int kPadModeSlice = 3; // domain::PadMode::Slice (UiState::padMode)
constexpr int kSliceNote = 60;   // C-4: no transpose
constexpr int kKnobRow = 0, kKnobTrack = 1, kKnobNote = 2, kKnobVel = 3, kKnobOctave = 4, kKnobView = 5;
constexpr std::string_view kKnobKeys[kKnobs] = {"trk.row", "trk.track", "trk.note", "trk.velocity", "trk.octave", "trk.view"};

constexpr std::string_view kNoteNames[12] = {"C-", "C#", "D-", "D#", "E-", "F-", "F#", "G-", "G#", "A-", "A#", "B-"};

int formatNote(int note, char* buf, int n) noexcept
{
    if (note == -2) // song mode: OFF / CUT
        return std::snprintf(buf, static_cast<std::size_t>(n > 0 ? n : 0), "OFF");
    if (note == -3)
        return std::snprintf(buf, static_cast<std::size_t>(n > 0 ? n : 0), "^^^");
    if (note < 0)
        return std::snprintf(buf, static_cast<std::size_t>(n > 0 ? n : 0), "---");
    const auto& name = kNoteNames[static_cast<std::size_t>(note % 12)];
    return std::snprintf(buf, static_cast<std::size_t>(n > 0 ? n : 0), "%.*s%d", static_cast<int>(name.size()),
                         name.data(), note / 12 - 1); // MIDI 60 = C-4
}

ColumnSpec makeColumn(std::string_view label, float lo, float hi)
{
    ColumnSpec c;
    c.label = label;
    c.kind = ColumnSpec::Kind::Integer;
    c.minValue = lo;
    c.maxValue = hi;
    return c;
}
const ColumnSpec kSpecs[kKnobs] = {makeColumn("ROW", 0, 63),        makeColumn("TRK\xC2\xB7INS", 1, 16),
                                   makeColumn("NOTE", 0, 119),      makeColumn("VEL", 1, 127),
                                   makeColumn("OCT\xC2\xB7STEP", 0, 8), makeColumn("VIEW\xC2\xB7PAT", 0, kDensities - 1)};
// Knobs 3 / 4 on the VOL and FX fields.
const ColumnSpec kVolSpec = makeColumn("VOL", -1, 128), kCmdSpec = makeColumn("FX CMD", 0, kFxCommandCount - 1),
                 kFxValueSpec = makeColumn("FX VALUE", 0, 255);

// Knob page 2, PATTERN (Developer 2026-12-12: "the number of pattern rows and LPB on the pattern screen"): a tap on the
// strip's tab swaps pages. PATTERN (the one edited) · ROWS (its length; a beat per detent, SHIFT: one row) · LPB (the
// song's) · COLOUR (NONE + the 16 track colours, as ARRANGER's knob 6); the other columns stay empty.
constexpr int kPageKnobs = 6, kKnobPattern = 0, kKnobRows = 1, kKnobLpb = 2, kKnobColour = 3, kKnobScope = 4,
              kKnobMeter = 5;
constexpr int kMaxRowsN = 256, kMaxLpb = 32, kColours = core::kTracks;
constexpr std::string_view kPageKeys[kPageKnobs] = {"trk.pagePattern", "trk.pageRows", "trk.pageLpb", "trk.pageColour",
                                                    "trk.pageScope", "trk.pageMeter"};
const ColumnSpec kPageSpecs[kPageKnobs] = {makeColumn("PATTERN", 0, kMaxPattern), makeColumn("ROWS", 1, kMaxRowsN),
                                           makeColumn("LPB", 1, kMaxLpb), makeColumn("COLOUR", -1, kColours - 1),
                                           makeColumn("WAVEFORM", 0, kScopeSizes - 1), makeColumn("METER", 0, 1)};
constexpr std::string_view kTabNotes = "TRACKER  1/2", kTabPattern = "PATTERN  2/2";
constexpr StripSpec kPatternStrip {kTabPattern, {kPageKeys[0], kPageKeys[1], kPageKeys[2], kPageKeys[3], kPageKeys[4], kPageKeys[5]}, 0};
// A COLOUR's track colour index 0–15, −1 = none, −2 = a colour of its own (the picker).
int paletteIndex(int rgb)
{
    if (rgb < 0)
        return -1;
    for (int k = 0; k < kColours; ++k)
        if (static_cast<std::uint32_t>(rgb) == (theme::trackColour(k + 1) & 0x00FFFFFFu))
            return k;
    return -2;
}

class TrackerBody final : public Widget, public StripOwner
{
public:
    explicit TrackerBody(const BodyArgs& a) noexcept : host_(a.host)
    {
        if (host_ == nullptr)
            return;
        track_ = std::clamp(host_->state().selectedTrack - 1, 0, core::kTracks - 1);
        density_ = static_cast<Density>(std::clamp(setting(kSetView, 0), 0, kDensities - 1));
        octave_ = std::clamp(setting(kSetOctave, 4), 0, 8);
        editStep_ = std::clamp(setting(kSetEditStep, 1), 0, 16);
        follow_ = setting(kSetFollow, 1) != 0;
        instrument_ = std::clamp(setting(kSetInstrument, 0), 0, kMaxInstrument);
        slotPage_ = std::clamp(setting(kSetSlotPage, instrument_ >= 0 ? instrument_ / kSlotsPerPage : 0), 0, kSlotPages - 1);
        host_->state().screenRec = 0; // EDIT starts off (the REC lamp follows it)
    }
    // No release in a destructor: at quit the app's command handlers may be gone before the shell. A pad lifted after
    // the screen closed releases nothing of ours; on a GATE track or a note track its note then rings to the next one.

    RectF bounds() const noexcept override { return kArea; }

    const TrackerView& view() const
    {
        static const TrackerView kEmpty {};
        const auto* v = host_ != nullptr ? host_->viewAs<TrackerView>("tracker") : nullptr;
        return v != nullptr ? *v : kEmpty;
    }

    int rows() const { return std::clamp(view().patternLength, 1, TrackerView::kMaxRows); }

    bool playing() const { return view().playStep > 0; }
    bool following() const { return follow_ && playing(); }
    // The row the band shows: the playing row while FOLLOW ties the cursor to it, else the cursor.
    int bandRow() const { return following() ? view().playStep - 1 : row_; }
    // The row an edit goes to: the cursor; while following, the row being played (a hit in the second half of a row
    // goes to the next one, so a slightly early hit still lands on its beat).
    int targetRow() const
    {
        if (! following())
            return row_;
        const auto& v = view();
        const int r = v.playStep - 1;
        return v.playFraction > 0.5f ? (r + 1) % rows() : r;
    }
    // Live recording's micro timing (1/24 step) relative to targetRow(): late in its row +, early (next row) −.
    int targetOffset() const
    {
        const float f = view().playFraction;
        const float rel = f > 0.5f ? f - 1.0f : f;
        return std::clamp(static_cast<int>(std::lround(rel * 24.0f)), -23, 23);
    }
    bool inBlock(int t, int r) const
    {
        return marking_ && t >= std::min(markTrack_, track_) && t <= std::max(markTrack_, track_)
            && r >= std::min(markRow_, row_) && r <= std::max(markRow_, row_);
    }

    // Rows the area holds, and the first one shown: the band sits at kCursorBand of the area and the list scrolls
    // under it, except at the pattern's ends, where the band moves instead (no empty rows above row 0).
    int scopeSize() const { return std::clamp(setting(kSetScope, 0), 0, kScopeSizes - 1); }
    float scopeH() const { return kScopeH[scopeSize()]; }
    bool meterOn() const { return setting(kSetScopeMeter, 0) != 0; }
    float headH() const { return kHeadH + scopeH(); } // the headers + the scope lane
    int visibleRows() const { return static_cast<int>((kArea.h - headH() - kFootH - 4) / kRowH); }
    int firstRowShown(int centre) const
    {
        const int shown = visibleRows();
        const int lead = static_cast<int>(static_cast<float>(shown) * kCursorBand);
        return std::clamp(centre - lead, 0, std::max(0, rows() - shown));
    }

    Density density() const
    {
        if (density_ != Density::Auto)
            return density_;
        const float avail = kArea.w - kGutterW;
        for (int d = 1; d < kDensities; ++d)
            if (kColW[d] * static_cast<float>(core::kTracks - 1) + kColW[1] <= avail) // the focus column is FULL
                return static_cast<Density>(d);
        return Density::Rain;
    }

    void build(DrawList& dl, const UiContext& ctx) const override
    {
        if (host_ != nullptr)
        {
            syncSlot(); // the slot may have been picked elsewhere (POOL panel, another screen's STEP keys)
            publishSlots();
        }
        const auto& p = ctx.palette;
        const auto& v = view();
        const int n = rows();
        const Density dens = density();
        if (following())
            row_ = v.playStep - 1; // FOLLOW: the cursor rides the playing row (and stays there when it stops)
        row_ = std::clamp(row_, 0, n - 1);
        dl.fill(kArea, p.surface1, tk::radiusM);
        if (edit_)
            dl.stroke(kArea, p.rec, 2, tk::radiusM); // EDIT: the red border
        if (edit_)
            dl.text(kArea.x + 8, kArea.y + kHeadH / 2, Align::Left, TextStyleId::Caption, p.rec, "EDIT");

        // Columns: the cursor's track FULL, the others at the density; scrolled so the cursor's track is shown.
        const float avail = kArea.w - kGutterW - 8;
        auto widthOf = [&](int t) { return t == track_ ? kColW[1] : kColW[static_cast<int>(dens)]; };
        int first = std::clamp(first_, 0, track_);
        for (;;) // move right until the cursor's column fits
        {
            float w = 0;
            for (int t = first; t <= track_; ++t)
                w += widthOf(t);
            if (w <= avail || first == track_)
                break;
            ++first;
        }
        first_ = first;
        std::array<float, core::kTracks + 1> colX {};
        int last = first;
        float x = kArea.x + kGutterW + 4;
        for (int t = first; t < core::kTracks; ++t)
        {
            if (x + widthOf(t) - 10 > kArea.x + kArea.w)
                break;
            colX[static_cast<std::size_t>(t)] = x;
            x += widthOf(t);
            last = t + 1;
        }

        // Header: track number and name; muted dim; each track's colour (see below).
        const float headY = kArea.y + kHeadH / 2;
        for (int t = first; t < last; ++t)
        {
            const auto& tv = v.tracks[static_cast<std::size_t>(t)];
            const float cx = colX[static_cast<std::size_t>(t)];
            char head[kTextChars];
            // The track's number and name (Developer 2026-12-08: tracks are renamed from their CHANNEL menu — a tap on the
            // selected track's header opens it); MUTE in place of the name while muted.
            const Density hd = t == track_ ? Density::Full : dens;
            const std::string_view name = tv.muted ? std::string_view("MUTE") : host_ != nullptr ? host_->state().tracks[static_cast<std::size_t>(t)].ownName : std::string_view {};
            const int nameChars = hd == Density::Full ? 13 : hd == Density::Wide ? 10 : hd == Density::Medium ? 4 : 0;
            if (hd == Density::Rain)
                std::snprintf(head, sizeof head, "%d", (t + 1) % 10);
            else if (nameChars == 0 || name.empty())
                std::snprintf(head, sizeof head, "%02d", t + 1);
            else
                std::snprintf(head, sizeof head, "%02d %.*s", t + 1, static_cast<int>(std::min<std::size_t>(name.size(), static_cast<std::size_t>(nameChars))),
                              name.data());
            // Each track in its own colour (Developer, 2026-12-09; the context bar's track box shows the cursor's track
            // in the same colour): a strip under every header, the cursor's track's name in that colour.
            const std::uint32_t own = theme::trackColour(t + 1);
            const std::uint32_t c = t == track_ ? (tv.muted ? theme::withOpacity(own, 0.5f) : own) : tv.muted ? p.text3 : p.text2;
            dl.text(cx, headY, Align::Left, TextStyleId::Caption, c, head);
            const float stripW = widthOf(t) - 8;
            const std::uint32_t strip = tv.muted ? theme::withOpacity(theme::trackColour(t + 1, true), 0.4f)
                                        : t == track_ ? own
                                                      : theme::trackColour(t + 1, true);
            dl.fill({cx, kArea.y + kHeadH - 4, stripW, t == track_ ? 3.0f : 2.0f}, strip);
        }
        if (scopeH() > 0)
            for (int t = first; t < last; ++t)
                drawScope(dl, ctx, t, {colX[static_cast<std::size_t>(t)], kArea.y + kHeadH + 1, widthOf(t) - 8, scopeH() - 3},
                          v.tracks[static_cast<std::size_t>(t)].muted);
        dl.fill({kArea.x + 4, kArea.y + headH() - 1, kArea.w - 8, 1}, p.border);

        // Rows: the band at kCursorBand of the rows area; rows above and below scroll past it.
        const float top = kArea.y + headH();
        const int centre = bandRow();
        const int firstRow = firstRowShown(centre);
        const bool isPlaying = playing();
        const int shownRows = std::min(n, firstRow + visibleRows());
        // The playing row (when the cursor is not on it) and the cursor's row.
        if (isPlaying && ! following())
        {
            const int pr = v.playStep - 1;
            if (pr >= firstRow && pr < shownRows)
                dl.fill({kArea.x + 4, top + static_cast<float>(pr - firstRow) * kRowH, kArea.w - 8, kRowH},
                        theme::withOpacity(p.playhead, 0.18f), tk::radiusXs);
        }
        const float bandY = top + static_cast<float>(centre - firstRow) * kRowH;
        dl.fill({kArea.x + 4, bandY, kArea.w - 8, kRowH},
                following() ? theme::withOpacity(p.playhead, 0.3f) : edit_ ? theme::withOpacity(p.rec, 0.18f) : p.surface2,
                tk::radiusXs);
        for (int r = firstRow; r < shownRows; ++r)
        {
            const int k = r - centre;
            const float y = top + static_cast<float>(r - firstRow) * kRowH, yc = y + kRowH / 2;
            char num[kTextChars];
            std::snprintf(num, sizeof num, "%02d", r);
            const bool beat = r % 4 == 0;
            dl.text(kArea.x + 10, yc, Align::Left, TextStyleId::Caption, beat ? p.text1 : p.text3, num);
            if (r % 16 == 0 && k != 0)
                dl.fill({kArea.x + kGutterW, y, kArea.w - kGutterW - 4, 1}, p.border);
            for (int t = first; t < last; ++t)
            {
                const float cx = colX[static_cast<std::size_t>(t)];
                if (inBlock(t, r)) // the BLOCK being marked
                    dl.fill({cx - 3, y, widthOf(t) - 6, kRowH}, theme::withOpacity(p.accent, 0.22f), 0);
                drawCell(dl, ctx, v, t, r, cx, yc, t == track_ ? Density::Full : dens, k == 0 && t == track_);
            }
        }
        drawInstrumentLine(dl, ctx, v);
    }

    // The footer: the current instrument (what the pads play and new notes get): "INS 03 · SMP · Kick", its state, and
    // what to do with an empty slot; on the right the octave and edit step.
    void drawInstrumentLine(DrawList& dl, const UiContext& ctx, const TrackerView& v) const
    {
        const auto& p = ctx.palette;
        const float y = kArea.y + kArea.h - kFootH;
        dl.fill({kArea.x + 4, y, kArea.w - 8, 1}, p.border);
        const float yc = y + kFootH / 2;
        char text[kTextChars * 4];
        std::uint32_t colour = p.text1;
        {
            const auto i = static_cast<std::size_t>(instrument_);
            const auto& name = v.instrumentNames[i];
            if (name[0] == 0)
            {
                std::snprintf(text, sizeof text, "INS %02d  \xC2\xB7  EMPTY  \xC2\xB7  BROWSE loads a sample, plugin or MIDI here", instrument_ + 1);
                colour = p.text3;
            }
            else
            {
                const auto kind = v.instrumentKind[i];
                const auto state = v.instrumentState[i];
                const char* badge = kind == TrackerView::InstrumentKind::Midi     ? "MIDI" // 0.10.0
                                    : kind == TrackerView::InstrumentKind::Plugin ? "PLUG"
                                                                                  : "SMP";
                std::snprintf(text, sizeof text, "INS %02d  \xC2\xB7  %s  \xC2\xB7  %s%s", instrument_ + 1, badge,
                              name.data(), state == 1 ? "  (loading)" : state == 3 ? "  (MISSING)" : "");
                colour = state == 3 ? p.rec : p.accent;
            }
        }
        dl.text(kArea.x + 10, yc, Align::Left, TextStyleId::Body, colour, text);
        char right[kTextChars * 2];
        std::snprintf(right, sizeof right, "PUSH = OFF / CLEAR  \xC2\xB7  OCT %d  \xC2\xB7  STEP %d", octave_, editStep_);
        dl.text(kArea.x + kArea.w - 10, yc, Align::Right, TextStyleId::Caption, p.text2, right);
        // The pattern edited, with ARRANGER's COLOUR and NAME, left of the hints.
        const float rightW = ctx.measure ? ctx.measure(TextStyleId::Caption, right) : 8.0f * static_cast<float>(std::strlen(right));
        char pat[96];
        std::snprintf(pat, sizeof pat, "PAT %02d%s%s", v.songPattern, v.songPatternName[0] != 0 ? "  " : "", v.songPatternName.data());
        const float patX = kArea.x + kArea.w - 10 - rightW - 24;
        const bool coloured = v.songPatternColour >= 0;
        // the text stays readable whatever the colour: the swatch shows it
        dl.text(patX, yc, Align::Right, TextStyleId::Body, coloured ? p.text1 : p.text2, pat);
        if (coloured)
        {
            const float patW = ctx.measure ? ctx.measure(TextStyleId::Body, pat) : 9.0f * static_cast<float>(std::strlen(pat));
            dl.fill({patX - patW - 16, yc - 7, 8, 14}, theme::patternColour(v.songPatternColour), tk::radiusXs);
        }
    }

    void drawCell(DrawList& dl, const UiContext& ctx, const TrackerView& v, int t, int r, float x, float yc, Density d,
                  bool cursor) const
    {
        const auto& p = ctx.palette;
        const auto& tv = v.tracks[static_cast<std::size_t>(t)];
        const auto& c = v.cells[static_cast<std::size_t>(t)][static_cast<std::size_t>(r)];
        const bool past = tv.length > 0 && r >= tv.length; // beyond the track's own length
        const float dim = tv.muted || past ? 0.45f : 1.0f;
        if (cursor)
        {
            constexpr float kFieldX[kCols] = {0, kVelX, kVolX, kFxX}, kFieldW[kCols] = {kNoteW, kVelW, kVolW, kFxW};
            const float cx = x + kFieldX[col_] - 2;
            const float cw = kFieldW[col_] + 4;
            dl.fill({cx, yc - kRowH / 2 + 1, cw, kRowH - 2}, p.accentWeak, tk::radiusXs);
        }
        const bool has = c.kind == TrackerCellKind::Full || c.kind == TrackerCellKind::Half;
        if (! has && c.note <= -2) // song mode OFF / CUT
        {
            char off[8];
            formatNote(c.note, off, sizeof off);
            dl.text(x, yc, Align::Left, TextStyleId::Caption, theme::withOpacity(p.text2, dim), d == Density::Rain ? "-" : off);
            return;
        }
        if (d == Density::Rain)
        {
            const bool more = c.locks > 0 || c.level >= 0 || c.fxCommand != 0;
            const std::uint32_t col = has ? p.text1 : more ? p.warn : p.text3;
            dl.text(x, yc, Align::Left, TextStyleId::Caption, theme::withOpacity(col, dim), has ? "#" : more ? "+" : "\xC2\xB7");
            return;
        }
        char note[8];
        formatNote(has ? c.note : -1, note, sizeof note);
        const std::uint32_t noteCol = has ? (c.kind == TrackerCellKind::Half ? p.text2 : p.text1) : p.text3;
        dl.text(x, yc, Align::Left, TextStyleId::Caption, theme::withOpacity(noteCol, dim), note);
        if (d == Density::Compact)
            return;
        char ins[8]; // INS: the step's instrument 01–64, ".." = the track's last one (01 before any)
        if (has && c.instrument >= 0)
            std::snprintf(ins, sizeof ins, "%02d", c.instrument + 1);
        else
            std::snprintf(ins, sizeof ins, "..");
        dl.text(x + kNoteW + kFieldGap, yc, Align::Left, TextStyleId::Caption,
                theme::withOpacity(has && c.instrument >= 0 ? p.accent : p.text3, dim), ins);
        if (d == Density::Medium)
            return;
        char vel[8];
        if (has)
            std::snprintf(vel, sizeof vel, "%02X", c.velocity);
        else
            std::snprintf(vel, sizeof vel, "..");
        const float vx = x + kVelX;
        dl.text(vx, yc, Align::Left, TextStyleId::Caption, theme::withOpacity(has ? p.play : p.text3, dim), vel);
        // VOL (0.2.0): the track's instrument level from this row on, 00–80 hex.
        char vol[8];
        if (c.level >= 0)
            std::snprintf(vol, sizeof vol, "%02X", c.level);
        else
            std::snprintf(vol, sizeof vol, "..");
        dl.text(x + kVolX, yc, Align::Left, TextStyleId::Caption, theme::withOpacity(c.level >= 0 ? p.accent : p.text3, dim), vol);
        if (d != Density::Full)
            return;
        char fxText[kTextChars];
        if (c.fxCommand == 'S' && c.slice >= 0) // slices shown 01-based, as everywhere
            std::snprintf(fxText, sizeof fxText, "S%02d", c.slice + 1);
        else if (c.fxCommand == 'Z') // phrases in decimal, as on PHRASE
            std::snprintf(fxText, sizeof fxText, "Z%02d", c.fxParam);
        else if (c.fxCommand != 0)
            std::snprintf(fxText, sizeof fxText, "%c%02X", c.fxCommand, c.fxParam);
        else if (c.locks > 0) // step mode leftovers: L<slot>, +n more
            std::snprintf(fxText, sizeof fxText, c.locks > 1 ? "L%02d+" : "L%02d", static_cast<int>(c.fxSlot));
        else
            std::snprintf(fxText, sizeof fxText, "...");
        dl.text(x + kFxX, yc, Align::Left, TextStyleId::Caption,
                theme::withOpacity(c.fxCommand != 0 || c.locks > 0 ? p.warn : p.text3, dim), fxText);
    }

    bool dirty(double) const override
    {
        if (host_ == nullptr)
            return false;
        if (host_->state().playing)
            return true;
        // Stopped with the waveform lane on: while anything in it still moves (an audition, a tail, a falling meter).
        if (scopeSize() == 0)
            return false;
        const auto& f = host_->feeds();
        for (int t = 0; t < core::kTracks; ++t)
        {
            if (meterOn() && Meter::moving(f.track(t + 1)))
                return true;
            if (f.scopesLive())
                for (const auto x : f.scope(t))
                    if (x != 0)
                        return true;
        }
        return false;
    }

    bool handle(const hal::ControlEvent& e, UiContext&) override
    {
        if (host_ == nullptr)
            return false;
        const bool shift = host_->state().shift;
        if (e.control == sp16::Control::Selector && e.kind == Kind::Turn)
        {
            if (shift) // 0.2.1 (Developer 2026-12-12): across every field, NOTE → VEL → VOL → FX → the next track's NOTE
                moveField(e.value);
            else
                moveRow(e.value * rowDirection(host_));
            return true;
        }
        if (e.control == sp16::Control::SelectorPush && e.kind == Kind::Press)
        {
            if (shift) // Developer 2026-12-11: the plain push deletes, SHIFT moves the field: NOTE → VEL → VOL → FX
                col_ = (col_ + 1) % kCols;
            else
                offOrClear();
            return true;
        }
        if (e.control == sp16::Control::Rec)
        {
            if (e.kind != Kind::Press)
                return true;
            if (shift)
            {
                follow_ = ! follow_;
                store(kSetFollow, follow_ ? 1 : 0);
                host_->showToast(follow_ ? "FOLLOW ON" : "FOLLOW OFF");
            }
            else
            {
                edit_ = ! edit_;
                host_->state().screenRec = edit_ ? 1 : 0; // the REC lamp shows EDIT
                host_->showToast(edit_ ? "EDIT ON" : "EDIT OFF");
            }
            return true;
        }
        // MUTE (Developer 2026-12-08): a tap mutes / unmutes the cursor's track; held, the pads mute / unmute their tracks.
        if (e.control == sp16::Control::PadModeMute)
        {
            if (e.kind == Kind::Press)
            {
                muteHeld_ = true;
                mutedWhileHeld_ = false;
            }
            else if (e.kind == Kind::Release)
            {
                if (muteHeld_ && ! mutedWhileHeld_)
                    toggleMute(track_);
                muteHeld_ = false;
            }
            return true;
        }
        if (e.kind == Kind::Press && e.control == sp16::Control::ExtCopy)
        {
            copyBlock(false);
            return true;
        }
        if (e.kind == Kind::Press && e.control == sp16::Control::ExtPaste)
        {
            paste();
            return true;
        }
        if (e.kind == Kind::Press && e.control == sp16::Control::ExtClear)
        {
            clearAtCursor();
            return true;
        }
        if (sp16::isStep(e.control) && e.kind == Kind::Press)
        {
            const int n = sp16::indexOf(e.control);
            if (shift && n == kPhraseKey) // SHIFT + STEP 13: INSTRUMENT (the instruments and their phrases)
            {
                host_->open("track.instrument");
                return true;
            }
            if (shift && (n == kInsertKey || n == kDeleteKey)) // SHIFT + STEP 15 / 16: insert / delete a row
            {
                if (needEdit())
                    host_->command({n == kInsertKey ? "trk.insertRow" : "trk.deleteRow", track_, row_, 0});
            }
            else if (! shift) // STEP 1–16: that slot of the page is the current instrument
                selectSlot(slotPage_ * kSlotsPerPage + n - 1);
            return true;
        }
        if (sp16::isStep(e.control) && e.kind == Kind::Release)
            return true;
        if (e.kind == Kind::Press && e.control >= sp16::Control::Bar1 && e.control <= sp16::Control::Bar4)
        {
            const int bar = static_cast<int>(e.control) - static_cast<int>(sp16::Control::Bar1);
            if (! shift) // BAR 1–4: the page of slots the STEP keys pick from
            {
                slotPage_ = bar;
                store(kSetSlotPage, slotPage_);
                char text[kTextChars * 2];
                std::snprintf(text, sizeof text, "INSTRUMENTS %02d-%02d", bar * kSlotsPerPage + 1, bar * kSlotsPerPage + kSlotsPerPage);
                host_->showToast(text);
            }
            else if (bar == 0) // SHIFT + BAR 1: mark / unmark
            {
                marking_ = ! marking_;
                markTrack_ = track_;
                markRow_ = row_;
            }
            else if (bar == 1)
                copyBlock(false);
            else if (bar == 2)
                copyBlock(true);
            else
                paste();
            return true;
        }
        if (keyboardKey(e))
            return true;
        if (sp16::isPad(e.control) && e.kind == Kind::Press && muteHeld_)
        {
            mutedWhileHeld_ = true;
            toggleMute(sp16::indexOf(e.control) - 1);
            return true;
        }
        if (sp16::isPad(e.control) && e.kind == Kind::Press)
        {
            const int pad = sp16::indexOf(e.control) - 1;
            // The instrument's ENTRY VEL (AMP ENVELOPE knob 6; Developer 2026-12-12) replaces the pad's, else how hard it was hit.
            const int fixed = view().instrumentPlay[static_cast<std::size_t>(instrument_)].entryVelocity;
            const int velocity = fixed > 0 ? std::min(fixed, 127) : std::clamp<int>(e.value, 1, 127);
            // SLICE pad mode: pad n = slice 16 · AREA + n of the current instrument, written as C-4 + Sxx
            const bool slicePads = host_->state().padMode == kPadModeSlice;
            const int slice = slicePads ? std::clamp(view().instrumentPlay[static_cast<std::size_t>(instrument_)].area * 16 + pad, 0, 126) : -1;
            const int key = slicePads ? kSliceNote : octave_ * 12 + 12 + pad;
            const int phrase = slicePads ? 0 : phraseBits(); // the cell's Zxx, read before the cursor moves
            const int note = edit_ ? enterNote(key, velocity, slice) : clampNote(key);
            release(pad); // a press without its release (focus lost): end that note first
            held_[static_cast<std::size_t>(pad)] = {track_, note};
            host_->command({"trk.audition", track_, note | instrumentBits(), velocity | (slice + 1) << 8 | phrase << 16});
            return true;
        }
        if (sp16::isPad(e.control) && e.kind == Kind::Release)
        {
            release(sp16::indexOf(e.control) - 1);
            return true;
        }
        if (sp16::isPad(e.control))
            return true; // releases, pressure: the pads are this screen's keyboard
        if (touch::isTouch(e) && e.value == touch::kDown)
            return touchAt(touch::x(e), touch::y(e));
        return false;
    }

    // --- knob strip: screen-local columns ---
    const ColumnSpec* stripSpec(std::string_view key) const override
    {
        for (int i = 0; i < kKnobs; ++i)
            if (key == kKnobKeys[i])
                return &kSpecs[i];
        for (int i = 0; i < kPageKnobs; ++i)
            if (key == kPageKeys[i])
                return &kPageSpecs[i];
        return nullptr;
    }
    bool stripTabTap() override
    {
        if (host_ == nullptr)
            return false;
        page_ = page_ == 0 ? 1 : 0;
        host_->bindStrip(page_ == 1 ? &kPatternStrip : nullptr);
        return true;
    }
    void stripColumn(int column, ParamColumnModel& c) const override
    {
        if (column < 0 || column >= kKnobs)
            return;
        if (page_ == 1)
        {
            patternColumn(column, c);
            return;
        }
        const auto& cell = view().cells[static_cast<std::size_t>(track_)][static_cast<std::size_t>(row_)];
        const bool has = cell.kind == TrackerCellKind::Full || cell.kind == TrackerCellKind::Half;
        auto& text = text_[static_cast<std::size_t>(column)];
        int len = 0;
        switch (column)
        {
        case kKnobNote:
            if (col_ == kColFx) // FX CMD: none, S, W
            {
                c.spec = &kCmdSpec;
                c.value = static_cast<float>(fxCommandIndex(cell.fxCommand));
                len = cell.fxCommand != 0 ? std::snprintf(text.data(), text.size(), "%c", cell.fxCommand)
                                          : std::snprintf(text.data(), text.size(), "--");
                break;
            }
            c.value = static_cast<float>(has ? cell.note : 0);
            len = formatNote(has ? cell.note : -1, text.data(), static_cast<int>(text.size()));
            break;
        case kKnobVel:
            if (col_ == kColVol)
            {
                c.spec = &kVolSpec;
                c.value = static_cast<float>(cell.level);
                len = cell.level >= 0 ? std::snprintf(text.data(), text.size(), "%02X", cell.level)
                                      : std::snprintf(text.data(), text.size(), "--");
                break;
            }
            if (col_ == kColFx)
            {
                c.spec = &kFxValueSpec;
                c.value = static_cast<float>(cell.fxParam);
                len = cell.fxCommand == 0  ? std::snprintf(text.data(), text.size(), "--")
                      : cell.fxCommand == 'S' ? std::snprintf(text.data(), text.size(), "%02d", cell.fxParam + 1) // slices 01-based
                      : cell.fxCommand == 'Z' ? (cell.fxParam == 0 ? std::snprintf(text.data(), text.size(), "HIT")
                                                                   : std::snprintf(text.data(), text.size(), "PHR %02d", cell.fxParam))
                                              : std::snprintf(text.data(), text.size(), "%02X", cell.fxParam);
                break;
            }
            c.value = static_cast<float>(has ? cell.velocity : 0);
            len = has ? std::snprintf(text.data(), text.size(), "%d", cell.velocity)
                      : std::snprintf(text.data(), text.size(), "--");
            break;
        case kKnobOctave:
            c.value = static_cast<float>(octave_);
            len = std::snprintf(text.data(), text.size(), "%d\xC2\xB7%d", octave_, editStep_);
            break;
        case kKnobTrack: // TRK·INS: the cursor's track · the instrument new notes get (SHIFT turns it)
            c.value = static_cast<float>(track_ + 1);
            len = instrument_ >= 0
                      ? std::snprintf(text.data(), text.size(), "%02d\xC2\xB7%02d", track_ + 1, instrument_ + 1)
                      : std::snprintf(text.data(), text.size(), "%02d\xC2\xB7--", track_ + 1);
            break;
        case kKnobView: // VIEW · the song pattern edited (SHIFT turns it), "STEP" in the step sequencer mode
            c.value = static_cast<float>(density_);
            if (view().songMode)
                len = std::snprintf(text.data(), text.size(), "%.*s\xC2\xB7%02d",
                                    static_cast<int>(kDensityNames[static_cast<int>(density_)].size()),
                                    kDensityNames[static_cast<int>(density_)].data(), view().songPattern);
            else
                len = std::snprintf(text.data(), text.size(), "%.*s\xC2\xB7STEP",
                                    static_cast<int>(kDensityNames[static_cast<int>(density_)].size()),
                                    kDensityNames[static_cast<int>(density_)].data());
            break;
        case kKnobRow:
            c.value = static_cast<float>(row_);
            len = std::snprintf(text.data(), text.size(), "%02d", row_);
            break;
        default:
            break;
        }
        c.disabled = false;
        c.valueText = std::string_view(text.data(), static_cast<std::size_t>(std::clamp(len, 0, static_cast<int>(kTextChars) - 1)));
    }
    long long stripSteps(int, const ColumnSpec&, bool) const override { return 0; } // relative: one per detent
    bool stripTurn(int column, const ColumnSpec&, int detents, bool fine) override
    {
        if (host_ == nullptr)
            return false;
        if (page_ == 1)
            return patternTurn(column, detents, fine);
        const auto& v = view();
        const auto& tv = v.tracks[static_cast<std::size_t>(track_)];
        const auto& cell = v.cells[static_cast<std::size_t>(track_)][static_cast<std::size_t>(row_)];
        const bool has = cell.kind == TrackerCellKind::Full || cell.kind == TrackerCellKind::Half;
        switch (column)
        {
        case kKnobNote:
        {
            if (! needEdit())
                return true;
            if (col_ == kColFx) // FX CMD: none, S, W, Z (the value kept; Z clamps it to 16)
            {
                const int k = std::clamp(fxCommandIndex(cell.fxCommand) + (detents > 0 ? 1 : -1), 0, kFxCommandCount - 1);
                const int command = static_cast<unsigned char>(kFxCommands[k]);
                const int param = command == 'Z' ? std::min<int>(cell.fxParam, kPhraseMax) : cell.fxParam;
                host_->command({"trk.fx", track_, row_, command == 0 ? 0 : command << 8 | param});
                return true;
            }
            if (fine) // SHIFT: insert (right) / delete (left) cells at the cursor on its track; the notes below follow
            {
                for (int i = 0; i < std::abs(detents); ++i)
                    host_->command({detents > 0 ? "trk.insertRow" : "trk.deleteRow", track_, row_, 0});
                host_->showToast(detents > 0 ? "INSERT" : "DELETE");
                return true;
            }
            // Below the lowest note: OFF, then CUT (song mode) — the note stop as a value of the NOTE knob. Positions:
            // noteMin − 1 = OFF, noteMin − 2 = CUT, else the note.
            const int lo = tv.noteMin, offPos = lo - 1, cutPos = lo - 2;
            const bool song = view().songMode;
            const int at = has ? cell.note : cell.note == -2 ? offPos : cell.note == -3 ? cutPos : lastNote_;
            const int pos = std::clamp(at + detents, song ? cutPos : lo, static_cast<int>(tv.noteMax));
            if (pos < lo)
            {
                host_->command({"trk.off", track_, row_, pos == cutPos ? 1 : 0});
                return true;
            }
            lastNote_ = pos;
            host_->command({"trk.note", track_, row_, pos});
            return true;
        }
        case kKnobVel: // SHIFT: SLICE (Sxx, play from that slice; below 01 = none)
            if (col_ == kColVol) // VOL 00–80: 4 per detent (SHIFT: 1), below 00 = none; from none: 80
            {
                if (needEdit())
                {
                    const int from = cell.level >= 0 ? cell.level : detents > 0 ? 128 - detents * (fine ? 1 : 4) : 128;
                    const int level = std::clamp(from + detents * (fine ? 1 : 4), -1, 128);
                    host_->command({"trk.level", track_, row_, level});
                }
                return true;
            }
            if (col_ == kColFx) // FX VALUE 00–FF: 4 per detent (SHIFT: 1); a cell without a command gets W
            {
                if (needEdit())
                {
                    const int command = cell.fxCommand != 0 ? static_cast<unsigned char>(cell.fxCommand) : 'W';
                    const int value = command == 'Z' // Zxx: one phrase per detent, 00–16
                                          ? std::clamp(cell.fxParam + detents, 0, kPhraseMax)
                                          : std::clamp((cell.fxCommand != 0 ? cell.fxParam : 0) + detents * (fine ? 1 : 4), 0, 255);
                    host_->command({"trk.fx", track_, row_, command << 8 | value});
                }
                return true;
            }
            if (has && needEdit())
            {
                if (fine)
                    host_->command({"trk.slice", track_, row_, std::clamp(cell.slice + detents, -1, 255)});
                else
                    host_->command({"trk.velocity", track_, row_, std::clamp(cell.velocity + detents * 4, 1, 127)});
            }
            return true;
        case kKnobOctave: // SHIFT: EDIT STEP
            if (fine)
            {
                editStep_ = std::clamp(editStep_ + detents, 0, 16);
                store(kSetEditStep, editStep_);
            }
            else
            {
                octave_ = std::clamp(octave_ + detents, 0, 8);
                store(kSetOctave, octave_);
            }
            return true;
        case kKnobTrack:
            if (fine) // SHIFT: the current instrument
            {
                instrument_ = std::clamp(instrument_ + detents, 0, kMaxInstrument);
                store(kSetInstrument, instrument_);
                if (instrument_ >= 0 && instrument_ < kSlotsPerPage * kSlotPages) // the BAR page follows
                {
                    slotPage_ = instrument_ / kSlotsPerPage;
                    store(kSetSlotPage, slotPage_);
                }
                showInstrument();
            }
            else
                selectTrack(std::clamp(track_ + detents, 0, core::kTracks - 1));
            return true;
        case kKnobView:
            if (fine && view().songMode) // SHIFT: the song pattern edited (and looped while there is no order list)
            {
                // Computed once: the view re-reads the pattern after the command, so adding detents again would
                // show the pattern after the one selected.
                const int pattern = std::clamp(view().songPattern + detents, 0, kMaxPattern);
                host_->command({"trk.pattern", pattern, 0, 0});
                char text[kTextChars];
                std::snprintf(text, sizeof text, "PATTERN %02d", pattern);
                host_->showToast(text);
                return true;
            }
            density_ = static_cast<Density>(std::clamp(static_cast<int>(density_) + detents, 0, kDensities - 1));
            store(kSetView, static_cast<int>(density_));
            return true;
        case kKnobRow: // SHIFT: a beat; ROW DIRECTION picks which way is down
            moveRow(detents * (fine ? 4 : 1) * rowDirection(host_));
            return true;
        default:
            return false;
        }
    }

private:
    // Fork 0.2.2: the tracker keyboard's keys (deck keyboard/KeyMap.h; remappable on KEYBOARD MAP). Notes play and
    // (EDIT) write as the pads do, over two octaves from C of OCT; the cursor keys move the cursor directly.
    bool keyboardKey(const hal::ControlEvent& e)
    {
        namespace C = sp16::Control;
        if (sp16::isNoteKey(e.control))
        {
            const int k = sp16::noteKeySemitone(e.control);
            if (e.kind == Kind::Release)
            {
                auto& h = keyHeld_[static_cast<std::size_t>(k)];
                if (h.note >= 0)
                    host_->command({"trk.audition", h.track, h.note, 0});
                h = {};
                return true;
            }
            if (e.kind != Kind::Press)
                return true;
            const int fixed = view().instrumentPlay[static_cast<std::size_t>(instrument_)].entryVelocity;
            const int velocity = fixed > 0 ? std::min(fixed, 127) : std::clamp<int>(e.value, 1, 127);
            const int key = octave_ * 12 + 12 + k;
            const int phrase = phraseBits(); // the cell's Zxx, read before the cursor moves
            const int note = edit_ ? enterNote(key, velocity) : clampNote(key);
            keyHeld_[static_cast<std::size_t>(k)] = {track_, note};
            host_->command({"trk.audition", track_, note | instrumentBits(), velocity | phrase << 16});
            return true;
        }
        if (e.kind != Kind::Press)
            return e.control >= C::ExtRowUp && e.control <= C::ExtPlayStop && e.control != C::ExtPlayStop;
        const bool shift = host_->state().shift;
        switch (e.control)
        {
        case C::ExtRowUp: moveRow(shift ? -4 : -1); return true;
        case C::ExtRowDown: moveRow(shift ? 4 : 1); return true;
        case C::ExtPageUp: row_ = std::max(0, row_ - 16); return true;
        case C::ExtPageDown: row_ = std::min(rows() - 1, row_ + 16); return true;
        case C::ExtTop: row_ = 0; return true;
        case C::ExtBottom: row_ = rows() - 1; return true;
        case C::ExtFieldLeft: moveField(-1); return true;
        case C::ExtFieldRight: moveField(1); return true;
        case C::ExtTrackPrev: selectTrack(track_ - 1); return true;
        case C::ExtTrackNext: selectTrack(track_ + 1); return true;
        case C::ExtOctaveDown:
        case C::ExtOctaveUp:
        {
            octave_ = std::clamp(octave_ + (e.control == C::ExtOctaveUp ? 1 : -1), 0, 8);
            store(kSetOctave, octave_);
            char text[kTextChars];
            std::snprintf(text, sizeof text, "OCTAVE %d", octave_);
            host_->showToast(text);
            return true;
        }
        case C::ExtStepDown:
        case C::ExtStepUp:
        {
            editStep_ = std::clamp(editStep_ + (e.control == C::ExtStepUp ? 1 : -1), 0, 16);
            store(kSetEditStep, editStep_);
            char text[kTextChars];
            std::snprintf(text, sizeof text, "EDIT STEP %d", editStep_);
            host_->showToast(text);
            return true;
        }
        case C::ExtInsPrev:
        case C::ExtInsNext:
            instrument_ = std::clamp(instrument_ + (e.control == C::ExtInsNext ? 1 : -1), 0, kMaxInstrument);
            store(kSetInstrument, instrument_);
            slotPage_ = instrument_ / kSlotsPerPage;
            store(kSetSlotPage, slotPage_);
            showInstrument();
            return true;
        case C::ExtInsertRow:
        case C::ExtDeleteRow:
            if (needEdit())
                host_->command({e.control == C::ExtInsertRow ? "trk.insertRow" : "trk.deleteRow", track_, row_, 0});
            return true;
        case C::ExtNoteOff:
            if (needEdit())
                enterOff(false);
            return true;
        case C::ExtScope: setScope((scopeSize() + 1) % kScopeSizes); return true; // OFF › SMALL › LARGE
        default: return false;
        }
    }
    static int fxCommandIndex(char command)
    {
        for (int k = 0; k < kFxCommandCount; ++k)
            if (kFxCommands[k] == command)
                return k;
        return 0;
    }
    // Knob page 2 (PATTERN): the edited pattern's number, length, colour and the song's LPB.
    void patternColumn(int column, ParamColumnModel& c) const
    {
        const auto& v = view();
        auto& text = text_[static_cast<std::size_t>(column)];
        int len = 0;
        switch (column)
        {
        case kKnobPattern: c.value = static_cast<float>(v.songPattern); len = std::snprintf(text.data(), text.size(), "%02d", v.songPattern); break;
        case kKnobRows: c.value = static_cast<float>(rows()); len = std::snprintf(text.data(), text.size(), "%d", rows()); break;
        case kKnobLpb: c.value = static_cast<float>(v.lpb); len = std::snprintf(text.data(), text.size(), "%d", v.lpb); break;
        case kKnobColour:
        {
            const int k = paletteIndex(v.songPatternColour);
            c.value = static_cast<float>(std::max(k, -1));
            len = v.songPatternColour < 0 ? std::snprintf(text.data(), text.size(), "NONE")
                  : k >= 0                ? std::snprintf(text.data(), text.size(), "%02d", k + 1)
                                          : std::snprintf(text.data(), text.size(), "OWN"); // picked in ARRANGER
            break;
        }
        case kKnobMeter:
            c.value = meterOn() ? 1.0f : 0.0f;
            len = std::snprintf(text.data(), text.size(), "%s", meterOn() ? "ON" : "OFF");
            break;
        case kKnobScope:
        {
            const int k = scopeSize();
            c.value = static_cast<float>(k);
            len = std::snprintf(text.data(), text.size(), "%.*s", static_cast<int>(kScopeNames[k].size()), kScopeNames[k].data());
            break;
        }
        default: c.disabled = true; return;
        }
        c.disabled = false;
        c.valueText = std::string_view(text.data(), static_cast<std::size_t>(std::clamp(len, 0, static_cast<int>(kTextChars) - 1)));
    }
    void setScope(int size)
    {
        size = std::clamp(size, 0, kScopeSizes - 1);
        store(kSetScope, size);
        char t[32];
        std::snprintf(t, sizeof t, "WAVEFORM %.*s", static_cast<int>(kScopeNames[size].size()), kScopeNames[size].data());
        host_->showToast(t);
    }
    // One track's scope in `r`: its output (gui::EngineFeeds::scope) from a rising zero crossing, kScopeShown points,
    // scaled up to ×4 for quiet tracks; a flat line when silent, muted or the feed is not live.
    void drawScope(DrawList& dl, const UiContext& ctx, int t, RectF r, bool muted) const
    {
        if (meterOn())
        {
            // The meter at the right; a column too narrow for a useful waveform (RAIN, COMPACT) shows the meter only.
            const float mw = std::min(kLaneMeterW, r.w);
            drawLaneMeter(dl, ctx, t, {r.x + r.w - mw, r.y, mw, r.h}, muted);
            r.w -= mw + kLaneMeterGap;
            if (r.w < kLaneMinWaveW)
                return;
        }
        const auto& p = ctx.palette;
        dl.fill(r, theme::withOpacity(p.text3, 0.10f), tk::radiusXs);
        const std::uint32_t colour = theme::withOpacity(theme::trackColour(t + 1), muted ? 0.35f : 1.0f);
        const float mid = r.y + r.h / 2;
        const bool live = host_ != nullptr && host_->feeds().scopesLive();
        if (! live || r.w < 4)
        {
            dl.fill({r.x, mid, r.w, 1}, colour);
            return;
        }
        const auto& w = host_->feeds().scope(t);
        constexpr int kN = gui::ScopeSnapshot::kPoints;
        // The newest window, moved back to the latest rising zero crossing before it (a steady picture of a tone).
        int start = kN - kScopeShown;
        for (int i = kN - kScopeShown; i > 0; --i)
            if (w[static_cast<std::size_t>(i - 1)] < 0 && w[static_cast<std::size_t>(i)] >= 0)
            {
                start = i;
                break;
            }
        int peak = 0;
        for (int i = start; i < start + kScopeShown; ++i)
            peak = std::max(peak, std::abs(static_cast<int>(w[static_cast<std::size_t>(i)])));
        if (peak == 0)
        {
            dl.fill({r.x, mid, r.w, 1}, colour);
            return;
        }
        const float half = r.h / 2 - 1;
        const float gain = half / static_cast<float>(std::max(peak, 32)); // full height from −12 dB, louder clips not
        // The trace as a line of even thickness: one column per screen pixel of the unit (its 800 px show the 1280 lpx
        // canvas), each spanning the waveform between its edges — read between the points (linear), with every point
        // inside — widened by the line's thickness; the renderers' edge coverage smooths the fractional ends.
        constexpr float kStep = 1.6f;
        const float halfLine = kScopeHalfLine[std::clamp(setting(kSetScopeLine, 1), 0, kScopeLines - 1)];
        constexpr float kLast = static_cast<float>(kScopeShown - 1);
        auto yAt = [&](float pos) {
            const int i = std::min(static_cast<int>(pos), kScopeShown - 2);
            const float f = pos - static_cast<float>(i);
            const float a0 = w[static_cast<std::size_t>(start + i)], a1 = w[static_cast<std::size_t>(start + i + 1)];
            return mid - (a0 + (a1 - a0) * f) * gain;
        };
        const int cols = std::max(1, static_cast<int>(r.w / kStep));
        const float step = r.w / static_cast<float>(cols);
        for (int c = 0; c < cols; ++c)
        {
            const float p0 = kLast * static_cast<float>(c) / static_cast<float>(cols);
            const float p1 = kLast * static_cast<float>(c + 1) / static_cast<float>(cols);
            float lo = std::min(yAt(p0), yAt(p1)), hi = std::max(yAt(p0), yAt(p1));
            for (int i = static_cast<int>(p0) + 1; static_cast<float>(i) < p1; ++i)
            {
                const float y = yAt(static_cast<float>(i));
                lo = std::min(lo, y);
                hi = std::max(hi, y);
            }
            dl.fill({r.x + static_cast<float>(c) * step, lo - halfLine, step, hi - lo + 2 * halfLine}, colour);
        }
    }
    // The lane's level meter: the track's post-fader level (EngineFeeds, as the MIXER's), L and R, in the mixer's
    // zones (meter-low, -mid from −6 dB, -high from −1 dB) with its peak line; dimmed while muted.
    void drawLaneMeter(DrawList& dl, const UiContext& ctx, int t, RectF r, bool muted) const
    {
        const auto& p = ctx.palette;
        const auto& l = host_->feeds().track(t + 1);
        const float op = muted ? 0.4f : 1.0f;
        auto yOf = [&](float db) {
            const float k = (std::clamp(db, kLaneFloorDb, kLaneTopDb) - kLaneFloorDb) / (kLaneTopDb - kLaneFloorDb);
            return r.y + r.h - k * r.h;
        };
        const float bw = std::min(kLaneBarW, (r.w - kLaneBarGap) / 2);
        const float yMid = yOf(-6.0f), yHigh = yOf(-1.0f), bottom = r.y + r.h;
        for (int ch = 0; ch < 2; ++ch)
        {
            const float bx = r.x + static_cast<float>(ch) * (bw + kLaneBarGap);
            dl.fill({bx, r.y, bw, r.h}, p.surface3, 1);
            const float db = l.db[ch];
            if (db > kLaneFloorDb)
            {
                const float y = yOf(db);
                const float lowTop = std::max(y, yMid);
                dl.fill({bx, lowTop, bw, bottom - lowTop}, theme::withOpacity(p.meterLow, op));
                if (y < yMid)
                    dl.fill({bx, std::max(y, yHigh), bw, yMid - std::max(y, yHigh)}, theme::withOpacity(p.meterMid, op));
                if (y < yHigh)
                    dl.fill({bx, y, bw, yHigh - y}, theme::withOpacity(p.meterHigh, op));
            }
            if (l.peakDb[ch] > kLaneFloorDb)
                dl.fill({bx, yOf(l.peakDb[ch]) - 0.5f, bw, 1.5f}, theme::withOpacity(p.text1, op));
        }
    }
    bool patternTurn(int column, int detents, bool fine)
    {
        const auto& v = view();
        switch (column)
        {
        case kKnobPattern:
        {
            const int pattern = std::clamp(v.songPattern + detents, 0, kMaxPattern);
            host_->command({"trk.pattern", pattern, 0, 0});
            return true;
        }
        case kKnobRows: // a beat (LPB rows) per detent; SHIFT: one row
        {
            const int step = fine ? 1 : std::max(1, v.lpb);
            host_->command({"arr.rows", v.songPattern, std::clamp(rows() + detents * step, 1, kMaxRowsN), 0});
            return true;
        }
        case kKnobLpb: host_->command({"arr.lpb", std::clamp(v.lpb + detents, 1, kMaxLpb), 0, 0}); return true;
        case kKnobScope: setScope(scopeSize() + (detents > 0 ? 1 : -1)); return true;
        case kKnobMeter:
            store(kSetScopeMeter, detents > 0 ? 1 : 0);
            host_->showToast(detents > 0 ? "METER ON" : "METER OFF");
            return true;
        case kKnobColour:
        {
            const int k = std::clamp(std::max(paletteIndex(v.songPatternColour), -1) + detents, -1, kColours - 1);
            host_->command({"arr.colour", v.songPattern, k < 0 ? -1 : static_cast<int>(theme::trackColour(k + 1) & 0x00FFFFFFu), 0});
            return true;
        }
        default: return false;
        }
    }
    // The cursor across the fields of all tracks (SHIFT + SELECT turn): stops at track 01's NOTE and track 16's FX.
    void moveField(int by)
    {
        const int at = std::clamp(track_ * kCols + col_ + by, 0, core::kTracks * kCols - 1);
        if (at / kCols != track_)
            selectTrack(at / kCols);
        col_ = at % kCols;
    }
    void moveRow(int by)
    {
        const int n = rows();
        row_ = ((row_ + by) % n + n) % n;
    }
    void selectTrack(int t)
    {
        track_ = std::clamp(t, 0, core::kTracks - 1);
        if (host_ != nullptr)
            host_->state().selectedTrack = track_ + 1; // the other screens follow (UID-502)
    }
    // Writes the note at the cursor and moves EDIT STEP rows; returns the note written (clamped to the track's range).
    int enterNote(int note, int velocity, int slice = -1)
    {
        const int sx = (slice + 1) & 0x7F; // trk.note / noteAt: Sxx + 1 (0 = none)
        const auto& tv = view().tracks[static_cast<std::size_t>(track_)];
        note = std::clamp(note, static_cast<int>(tv.noteMin), static_cast<int>(tv.noteMax));
        lastNote_ = note;
        if (following()) // live recording: where in the row it was played; the playhead moves on by itself
            host_->command({"trk.noteAt", track_, targetRow() | instrumentBits(), note | velocity << 8 | (targetOffset() + 64) << 16 | sx << 24});
        else
        {
            host_->command({"trk.note", track_, targetRow() | instrumentBits(), note | velocity << 8 | sx << 16});
            moveRow(editStep_);
        }
        return note;
    }
    // OFF / CUT at the cursor (or the playing row while live recording), then EDIT STEP rows on as after a note.
    void enterOff(bool cut)
    {
        host_->command({"trk.off", track_, following() ? targetRow() : row_, cut ? 1 : 0});
        if (! following())
            moveRow(editStep_);
    }
    int clampNote(int note) const
    {
        const auto& tv = view().tracks[static_cast<std::size_t>(track_)];
        return std::clamp(note, static_cast<int>(tv.noteMin), static_cast<int>(tv.noteMax));
    }
    // A note's INSTR (trk.note's b bits 8–15): the current instrument, or 0 (leave the step's) without one.
    int instrumentBits() const { return instrument_ >= 0 ? (instrument_ + 2) << 8 : 0; }
    // 0.3.0: which phrase the audition plays (trk.audition c bits 16–23): the cell's Zxx (Z00 = 0 a plain note,
    // Znn = nn + 1 its phrase nn), else 1 = the instrument's own phrase — as the song will play it.
    int phraseBits() const
    {
        const auto& c = view().cells[static_cast<std::size_t>(track_)][static_cast<std::size_t>(targetRow())];
        if (c.fxCommand == 'Z')
            return c.fxParam == 0 ? 0 : std::min<int>(c.fxParam, kPhraseMax) + 1;
        return 1;
    }
    // STEP: picks the slot; the selected slot's STEP again opens it — an empty slot LOAD INSTRUMENT (BROWSE into it),
    // one holding an instrument its INSTRUMENT page.
    void selectSlot(int slot)
    {
        slot = std::clamp(slot, 0, kMaxInstrument);
        if (slot == instrument_)
        {
            openSlot(slot);
            return;
        }
        instrument_ = slot;
        store(kSetInstrument, instrument_);
        showInstrument();
    }
    void openSlot(int slot)
    {
        if (view().instrumentNames[static_cast<std::size_t>(slot)][0] == 0)
        {
            host_->state().browseInstrument = slot;
            host_->open("track.browseInstrument");
        }
        else
            host_->open("instrument.menu"); // DESIGN-v2 §2b: the TRACK MENU of the instrument
    }
    // The STEP / BAR lamps' state (SurfaceHost reads it while TRACKER shows): page, selected slot, slots holding samples.
    void publishSlots() const
    {
        auto& st = host_->state();
        const auto& v = view();
        std::uint64_t loaded = 0, plugins = 0, midi = 0;
        for (int i = 0; i < kSlotsPerPage * kSlotPages && i < TrackerView::kInstruments; ++i)
            if (v.instrumentNames[static_cast<std::size_t>(i)][0] != 0)
            {
                loaded |= std::uint64_t {1} << i;
                if (v.instrumentKind[static_cast<std::size_t>(i)] == TrackerView::InstrumentKind::Plugin)
                    plugins |= std::uint64_t {1} << i;
                if (v.instrumentKind[static_cast<std::size_t>(i)] == TrackerView::InstrumentKind::Midi)
                    midi |= std::uint64_t {1} << i; // 0.10.0: green
            }
        st.screenStepPage = slotPage_;
        st.screenStepSelected = instrument_ < kSlotsPerPage * kSlotPages ? instrument_ : -1;
        st.screenStepLoaded = loaded;
        st.screenStepPlugins = plugins;
        st.screenStepMidi = midi;
    }
    void showInstrument()
    {
        char text[kTextChars * 2];
        const auto& name = view().instrumentNames[static_cast<std::size_t>(instrument_)];
        std::snprintf(text, sizeof text, "INS %02d %s", instrument_ + 1, name[0] != 0 ? name.data() : "(empty)");
        host_->showToast(text);
    }
    bool needEdit()
    {
        if (! edit_ && host_ != nullptr)
            host_->showToast("EDIT is off (REC)");
        return edit_;
    }
    // The block (marked: mark → cursor; else the cursor's cell) as the commands' a / b.
    std::pair<int, int> blockArgs() const
    {
        const int t0 = marking_ ? std::min(markTrack_, track_) : track_, t1 = marking_ ? std::max(markTrack_, track_) : track_;
        const int r0 = marking_ ? std::min(markRow_, row_) : row_, r1 = marking_ ? std::max(markRow_, row_) : row_;
        return {t0 | t1 << 8, r0 | r1 << 8};
    }
    void copyBlock(bool cut)
    {
        if (cut && ! needEdit())
            return;
        const auto [a, b] = blockArgs();
        host_->command({cut ? "trk.cut" : "trk.copy", a, b, 0});
        const int tracks = ((a >> 8) & 0xFF) - (a & 0xFF) + 1, rowsN = ((b >> 8) & 0xFF) - (b & 0xFF) + 1;
        char text[kTextChars * 2];
        std::snprintf(text, sizeof text, "%s %d x %d", cut ? "CUT" : "COPIED", rowsN, tracks);
        host_->showToast(text);
        marking_ = false;
    }
    void paste()
    {
        if (! needEdit())
            return;
        if (view().clipTracks == 0)
        {
            host_->showToast("Nothing to paste");
            return;
        }
        host_->command({"trk.paste", track_, row_, 0});
    }
    void clearAtCursor()
    {
        if (! needEdit())
            return;
        if (marking_)
        {
            const auto [a, b] = blockArgs();
            host_->command({"trk.clearBlock", a, b, 0});
            marking_ = false;
        }
        else
            host_->command({"trk.clear", track_, targetRow(), 0});
    }
    // SELECT push (Developer 2026-12-08; no SHIFT since 2026-12-11): an empty cell gets OFF, a cell holding anything is cleared (a marked
    // block is cleared).
    void offOrClear()
    {
        if (! needEdit())
            return;
        const auto& c = view().cells[static_cast<std::size_t>(track_)][static_cast<std::size_t>(targetRow())];
        // On the VOL / FX field: clear that field only (0.2.0).
        if (! marking_ && col_ == kColVol && c.level >= 0)
        {
            host_->command({"trk.level", track_, targetRow(), -1});
            return;
        }
        if (! marking_ && col_ == kColFx && c.fxCommand != 0)
        {
            host_->command({"trk.fx", track_, targetRow(), 0});
            return;
        }
        const bool empty = c.kind == TrackerCellKind::Empty && c.note > -2 && c.locks == 0 && c.level < 0 && c.fxCommand == 0;
        if (empty && ! marking_)
            enterOff(false);
        else
            clearAtCursor();
    }
    void toggleMute(int t)
    {
        const int track = std::clamp(t, 0, core::kTracks - 1) + 1;
        const bool on = ! trackFlag(*host_, "track.mute", track);
        setTrackParam(*host_, "track.mute", track, on ? 1.0f : 0.0f);
        char text[kTextChars];
        std::snprintf(text, sizeof text, "TRACK %02d %s", track, on ? "MUTED" : "ON");
        host_->showToast(text);
    }
    void syncSlot() const
    {
        const int slot = std::clamp(setting(kSetInstrument, instrument_), 0, kMaxInstrument);
        if (slot != instrument_)
            instrument_ = slot;
        slotPage_ = std::clamp(setting(kSetSlotPage, slotPage_), 0, kSlotPages - 1);
    }
    void release(int pad)
    {
        auto& h = held_[static_cast<std::size_t>(pad & (core::kPads - 1))];
        if (h.note >= 0 && host_ != nullptr)
            host_->command({"trk.audition", h.track, h.note, 0});
        h = {};
    }
    int setting(std::string_view key, int fallback) const
    {
        if (host_ == nullptr || host_->values().spec(key) == nullptr)
            return fallback;
        return static_cast<int>(std::lround(host_->values().get(key, 0)));
    }
    void store(std::string_view key, int value)
    {
        if (host_ != nullptr && host_->values().spec(key) != nullptr)
            host_->values().set(key, 0, static_cast<float>(value));
    }
    bool touchAt(float x, float y)
    {
        if (! contains(kArea, x, y))
            return false;
        // A tap on a header picks the track (on the selected one: its CHANNEL menu — name, FX1 / FX2, mixer); a tap in
        // the rows picks the row relative to the band (the scope lane counts as the header).
        const float top = kArea.y + headH();
        const Density dens = density();
        float cx = kArea.x + kGutterW + 4;
        for (int t = first_; t < core::kTracks; ++t)
        {
            const float w = t == track_ ? kColW[1] : kColW[static_cast<int>(dens)];
            if (x >= cx && x < cx + w)
            {
                if (y < top && t == track_)
                {
                    host_->open("channel.menu");
                    return true;
                }
                selectTrack(t);
                const float fx = x - cx;
                col_ = t != track_ ? kColNote : fx >= kFxX - 2 ? kColFx : fx >= kVolX - 2 ? kColVol : fx >= kVelX - 2 ? kColVel : kColNote;
                break;
            }
            cx += w;
        }
        if (y >= top)
        {
            const int r = firstRowShown(bandRow()) + static_cast<int>((y - top) / kRowH);
            if (r < rows())
                row_ = r;
        }
        return true;
    }

    ScreenHost* host_;
    int track_ = 0, col_ = kColNote;
    mutable int row_ = 0; // FOLLOW moves it with the playing row (build)
    bool edit_ = false, follow_ = true;
    mutable int instrument_ = 0; // the instrument new notes get (INSTR) and the pads play: always a slot (P1 one pool)
    mutable int slotPage_ = 0;    // BAR 1–4: the page of instrument slots STEP 1–16 pick
    bool muteHeld_ = false, mutedWhileHeld_ = false; // MUTE: held + pads = track mutes; a tap = the cursor's track
    bool marking_ = false;
    int markTrack_ = 0, markRow_ = 0;
    int octave_ = 4, editStep_ = 1, lastNote_ = 60;
    int page_ = 0; // the knob page: 0 = TRACKER (notes), 1 = PATTERN (tap the strip's tab)
    Density density_ = Density::Auto;
    struct Held
    {
        int track = 0, note = -1; // the note a pad's press auditions, −1 = none
    };
    std::array<Held, core::kPads> held_ {};
    std::array<Held, 32> keyHeld_ {}; // the tracker keyboard's 32 note keys
    mutable int first_ = 0; // the first track shown (scrolled to keep the cursor's track in view)
    mutable std::array<std::array<char, kTextChars>, kKnobs> text_ {};
};

std::unique_ptr<Widget> makeTrackerBody(const ScreenSpec&, const BodyArgs& a)
{
    return std::make_unique<TrackerBody>(a);
}
} // namespace

void registerTracker(ScreenRegistry& screens, BodyRegistry& bodies)
{
    bodies.add("Tracker", &makeTrackerBody);
    screens.add(ScreenSpec {.id = "track.tracker",
                            .title = "TRACKER",
                            .parent = "home", // fork, tracker-first: the tracker is a top screen (BACK → HOME)
                            .body = BodyTemplate::Grid,
                            .contextBar = ContextBarKind::TrackContext,
                            .rail = {},
                            .bodyComponent = "Tracker",
                            .strip = {kTabNotes,
                                      {"trk.row", "trk.track", "trk.note", "trk.velocity", "trk.octave", "trk.view"},
                                      1u << 3}});
}
} // namespace gui::screens
