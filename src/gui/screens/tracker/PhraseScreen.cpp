// PHRASE (fork: DESIGN-v2.md appendix A2). The phrase of the TRACKER's current instrument as one
// tracker column: lines down, NOTE and VEL, the phrase's settings on the right. Opened from INSTRUMENT (EDIT PHRASE,
// NEW PHRASE, SELECT push); BACK returns there. Data from the "tracker.phrase" view (PhraseView.h), commands trk.phrase*.
//
// The phrase you edit is the one the instrument's notes play: knob 2 (PHRASE) moves through them, below 01 = OFF
// (notes play a plain hit). SELECT push with no phrase creates one. In the pattern, a note on this instrument then
// plays the phrase transposed by (the note − BASE): write the line at C-4 and trigger it with F-4, G-4 … to follow
// a progression.
//
// Panel (0.3.0: the same controls as TRACKER): REC = EDIT. SELECT turn = line, SELECT push = a new phrase (when it
// has none), else OFF on an empty line / clear it (EDIT); SHIFT + SELECT push = field NOTE ↔ VEL; pads = notes
// (pad 1 = C of OCTAVE; heard on the selected track, written in EDIT, the cursor moves EDIT STEP lines), SHIFT + pad =
// OFF; BAR 1–4 = lines 0 / 16 / 32 / 48. OCTAVE and EDIT STEP are TRACKER's settings.
// Knobs: LINE · PHRASE · NOTE (on VEL: the velocity; the cursor stays; below the lowest note = OFF; SHIFT: insert /
// delete a line) | LINES (SHIFT: LOOP on/off) · LPB · COLS (1–4 note columns, chords); the strip's tab: BASE.
// 0.10.0 chords: columns side by side (NOTE · VEL each); SHIFT + SELECT turn / ← → move field by field across them;
// pads, keyboard, OFF, Delete write the cursor's column; insert / delete line shift every column. Keyboard: as TRACKER (Delete clears, Insert / Backspace
// insert / delete lines, ← → fields, edit step, octave, ` OFF).
#include "gui/screens/tracker/PhraseView.h"
#include "gui/screens/tracker/TrackerView.h"
#include "gui/screens/tracker/RowDirection.h"

#include "deck/boards/sp16/Controls.h"
#include "gui/core/Layout.h"
#include "gui/core/Owners.h"
#include "gui/core/UiState.h"
#include "gui/screens/Screens.h"
#include "gui/theme/Draw.h"
#include "gui/widgets/ParamColumn.h"

#include <algorithm>
#include <array>
#include <cmath>
#include <cstdio>
#include <string_view>

namespace gui::screens
{
namespace
{
namespace L = layout;
namespace tk = ::gui::tokens;
using Kind = hal::ControlEvent::Kind;

constexpr RectF kArea {16, L::contentTop, 1248, L::contentH};
constexpr RectF kList {16, L::contentTop, 520, L::contentH};
constexpr float kHeadH = 28, kRowH = 20, kInfoX = 568;
constexpr int kKnobs = core::kKnobs;
constexpr std::size_t kTextChars = 24;
constexpr int kKnobLine = 0, kKnobPhrase = 1, kKnobNote = 2, kKnobLines = 3, kKnobLpb = 4, kKnobCols = 5;
constexpr int kKnobBase = 0; // page 2 (tap the strip's tab): BASE
constexpr std::string_view kKnobKeys[kKnobs] = {"phr.line", "phr.phrase", "phr.note", "phr.lines", "phr.lpb", "phr.cols"};
constexpr StripSpec kPage2Strip {"PHRASE  2/2", {"phr.base", "", "", "", "", ""}, 0};
constexpr float kColW = 112; // one note column: NOTE + VEL
constexpr float kColX = 60;  // the first column's x inside the list
constexpr int kPropLines = 0, kPropLpb = 1, kPropLoop = 2, kPropBase = 3; // trk.phraseProps
constexpr int kMaxLpb = 16, kMaxNote = 119;
constexpr int kFieldNote = 0, kFieldVel = 1;
constexpr int kMaxPhrases = 16; // model::kPhrasesPerInstrument
constexpr std::string_view kSetOctave = "tracker.octave", kSetEditStep = "tracker.editStep"; // shared with TRACKER

constexpr std::string_view kNoteNames[12] = {"C-", "C#", "D-", "D#", "E-", "F-", "F#", "G-", "G#", "A-", "A#", "B-"};
int formatNote(int note, char* buf, std::size_t n) noexcept
{
    if (note == PhraseView::kNoteOff)
        return std::snprintf(buf, n, "OFF");
    if (note < 0)
        return std::snprintf(buf, n, "---");
    const auto& name = kNoteNames[static_cast<std::size_t>(note % 12)];
    return std::snprintf(buf, n, "%.*s%d", static_cast<int>(name.size()), name.data(), note / 12 - 1);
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
const ColumnSpec kSpecs[kKnobs] = {makeColumn("LINE", 0, 63),  makeColumn("PHRASE", -1, 15), makeColumn("NOTE", 0, 119),
                                   makeColumn("LINES", 1, 64), makeColumn("LPB", 1, 16),      makeColumn("COLS", 1, PhraseView::kMaxColumns)};
const ColumnSpec kBaseSpec = makeColumn("BASE", 0, 119);
const ColumnSpec kVelSpec = makeColumn("VEL", 1, 127); // knob 3 on the VEL field (0.3.0)

class PhraseBody final : public Widget, public StripOwner
{
public:
    explicit PhraseBody(const BodyArgs& a) noexcept : host_(a.host)
    {
        if (host_ == nullptr)
            return;
        instrument_ = setting("tracker.currentInstrument", -1);
        octave_ = std::clamp(setting("tracker.octave", 4), 0, 8);
        host_->command({"trk.phraseFocus", instrument_, -1});
        host_->state().screenRec = 0;
    }

    RectF bounds() const noexcept override { return kArea; }

    const PhraseView& view() const
    {
        static const PhraseView kEmpty = [] {
            PhraseView v;
            v.note.fill(PhraseView::kNoNote);
            return v;
        }();
        const auto* v = host_ != nullptr ? host_->viewAs<PhraseView>("tracker.phrase") : nullptr;
        return v != nullptr ? *v : kEmpty;
    }

    void build(DrawList& dl, const UiContext& ctx) const override
    {
        const auto& p = ctx.palette;
        const auto& v = view();
        dl.fill(kArea, p.surface1, tk::radiusM);
        if (edit_)
            dl.stroke(kList, p.rec, 2, tk::radiusM);
        char text[kTextChars * 3];
        const float infoY = kArea.y + 24;
        if (v.instrument < 0)
        {
            dl.text(kInfoX, infoY, Align::Left, TextStyleId::Body, p.text1, "No instrument chosen");
            dl.text(kInfoX, infoY + 32, Align::Left, TextStyleId::Caption, p.text2,
                    "Open INSTRUMENT (TRACKER: SHIFT + STEP 13), choose an instrument");
            dl.text(kInfoX, infoY + 52, Align::Left, TextStyleId::Caption, p.text2,
                    "and push SELECT: it walks you through sample, new phrase and edit.");
            return;
        }
        std::snprintf(text, sizeof text, "INS %02d  %s", v.instrument + 1, v.name.data());
        dl.text(kInfoX, infoY, Align::Left, TextStyleId::BodyStrong, p.text1, text);
        if (v.phrase < 0)
        {
            dl.text(kInfoX, infoY + 36, Align::Left, TextStyleId::Body, p.text2, "No phrase yet");
            dl.text(kInfoX, infoY + 64, Align::Left, TextStyleId::Caption, p.text2,
                    "Push SELECT to create one: it then plays when this instrument is triggered.");
            return;
        }
        std::snprintf(text, sizeof text, "PHRASE %02d / %02d   %s", v.phrase + 1, v.phraseCount,
                      v.playing == v.phrase ? "PLAYS" : v.playing < 0 ? "OFF (plain hits)" : "not playing");
        dl.text(kInfoX, infoY + 36, Align::Left, TextStyleId::Body, v.playing == v.phrase ? p.play : p.text2, text);
        char base[8];
        formatNote(v.baseNote, base, sizeof base);
        std::snprintf(text, sizeof text, "LINES %d   LPB %d   LOOP %s   BASE %s", v.lines, v.lpb, v.loop ? "ON" : "OFF", base);
        dl.text(kInfoX, infoY + 68, Align::Left, TextStyleId::Body, p.text2, text);
        std::snprintf(text, sizeof text, "COLS %d", v.columns);
        dl.text(kInfoX, infoY + 92, Align::Left, TextStyleId::Body, p.text2, text);
        if (v.columns > 1 && ! v.chordsPlay)
            dl.text(kInfoX + 90, infoY + 92, Align::Left, TextStyleId::Caption, p.text3, "CHORDS PLAY ON MIDI / PLUGIN SLOTS");
        dl.text(kInfoX, infoY + 114, Align::Left, TextStyleId::Caption, p.text3,
                "A note on this instrument in the pattern plays this phrase, transposed by (note - BASE).");
        if (edit_)
            dl.text(kInfoX, infoY + 138, Align::Left, TextStyleId::Caption, p.rec, "EDIT: pads write notes, SHIFT + pad = OFF");

        // The lines: the cursor's band at 40 % of the list, scrolling as the TRACKER's.
        const int n = std::clamp(v.lines, 1, PhraseView::kMaxLines);
        row_ = std::clamp(row_, 0, n - 1);
        const float top = kList.y + kHeadH;
        const int shown = static_cast<int>((kList.h - kHeadH - 4) / kRowH);
        const int first = std::clamp(row_ - shown * 2 / 5, 0, std::max(0, n - shown));
        dl.text(kList.x + 10, kList.y + kHeadH / 2, Align::Left, TextStyleId::Caption, edit_ ? p.rec : p.text3,
                edit_ ? "EDIT" : "LINE");
        for (int c = 0; c < v.columns; ++c)
        {
            const auto tone = c == 0 || v.chordsPlay ? p.text2 : p.text3;
            dl.text(kList.x + kColX + kColW * static_cast<float>(c), kList.y + kHeadH / 2, Align::Left, TextStyleId::Caption, tone, "NOTE");
            dl.text(kList.x + kColX + 48 + kColW * static_cast<float>(c), kList.y + kHeadH / 2, Align::Left, TextStyleId::Caption, tone, "VEL");
        }
        dl.fill({kList.x + 4, top - 1, kList.w - 8, 1}, p.border);
        for (int r = first; r < std::min(n, first + shown); ++r)
        {
            const float y = top + static_cast<float>(r - first) * kRowH, yc = y + kRowH / 2;
            if (r == row_)
                dl.fill({kList.x + 4, y, kList.w - 8, kRowH}, edit_ ? theme::withOpacity(p.rec, 0.18f) : p.surface2, tk::radiusXs);
            char num[kTextChars];
            std::snprintf(num, sizeof num, "%02d", r);
            dl.text(kList.x + 10, yc, Align::Left, TextStyleId::Caption, r % v.lpb == 0 ? p.text1 : p.text3, num);
            for (int c = 0; c < v.columns; ++c)
            {
                const float cx = kList.x + kColX + kColW * static_cast<float>(c);
                const bool live = c == 0 || v.chordsPlay; // a sample plays column 1 only: the rest is dimmed
                const int note = v.noteAt(c, r);
                char nt[8];
                formatNote(note, nt, sizeof nt);
                if (r == row_ && c == column_()) // the cursor's field
                    dl.fill({cx - 4 + (field_ % 2 == kFieldNote ? 0.0f : 48.0f), y + 2, field_ % 2 == kFieldNote ? 40.0f : 26.0f, kRowH - 4},
                            theme::withOpacity(edit_ ? p.rec : p.accent, 0.35f), tk::radiusXs);
                dl.text(cx, yc, Align::Left, TextStyleId::Caption, note == PhraseView::kNoNote || ! live ? p.text3 : p.text1, nt);
                char vel[8];
                if (note >= 0)
                    std::snprintf(vel, sizeof vel, "%02X", v.velocityAt(c, r));
                else
                    std::snprintf(vel, sizeof vel, "..");
                dl.text(cx + 48, yc, Align::Left, TextStyleId::Caption, note >= 0 && live ? p.play : p.text3, vel);
            }
        }
    }

    bool handle(const hal::ControlEvent& e, UiContext&) override
    {
        if (host_ == nullptr)
            return false;
        const bool shift = host_->state().shift;
        const auto& v = view();
        if (e.control == sp16::Control::Selector && e.kind == Kind::Turn)
        {
            if (shift) // as TRACKER: SHIFT + SELECT turn moves field by field (across the note columns)
                moveField(e.value);
            else
                moveRow(e.value * rowDirection(host_));
            return true;
        }
        if (e.control == sp16::Control::SelectorPush && e.kind == Kind::Press)
        {
            if (v.instrument >= 0 && v.phrase < 0)
                host_->command({"trk.phraseNew", v.instrument, 0, 0});
            else if (shift) // as TRACKER: SHIFT moves the field, the plain push deletes
                field_ ^= 1; // NOTE <-> VEL of the cursor's column
            else
                offOrClear();
            return true;
        }
        if (e.control == sp16::Control::Rec)
        {
            if (e.kind == Kind::Press)
            {
                edit_ = ! edit_;
                host_->state().screenRec = edit_ ? 1 : 0;
                host_->showToast(edit_ ? "EDIT ON" : "EDIT OFF");
            }
            return true;
        }
        if (e.kind == Kind::Press && e.control >= sp16::Control::Bar1 && e.control <= sp16::Control::Bar4)
        {
            row_ = std::min((static_cast<int>(e.control) - static_cast<int>(sp16::Control::Bar1)) * 16, std::max(0, v.lines - 1));
            return true;
        }
        if (sp16::isPad(e.control) && e.kind == Kind::Press)
        {
            const int pad = sp16::indexOf(e.control) - 1;
            const int track = std::clamp(host_->state().selectedTrack - 1, 0, core::kTracks - 1);
            if (shift)
            {
                if (needEdit() && v.phrase >= 0)
                    writeLine(PhraseView::kNoteOff, 0);
                return true;
            }
            const int note = std::clamp(octave_ * 12 + 12 + pad, 0, kMaxNote);
            // The instrument's ENTRY VEL (AMP ENVELOPE knob 6), else how hard the pad was hit.
            const auto* tv = host_->viewAs<TrackerView>("tracker");
            const int fixed = tv != nullptr && instrument_ >= 0 && instrument_ < TrackerView::kInstruments
                                  ? tv->instrumentPlay[static_cast<std::size_t>(instrument_)].entryVelocity : 0;
            const int velocity = fixed > 0 ? std::min(fixed, 127) : std::clamp<int>(e.value, 1, 127);
            held_[static_cast<std::size_t>(pad)] = {track, note};
            host_->command({"trk.audition", track, note | (instrument_ >= 0 ? (instrument_ + 2) << 8 : 0), velocity});
            if (edit_ && v.phrase >= 0)
                writeLine(note, velocity);
            return true;
        }
        if (sp16::isPad(e.control) && e.kind == Kind::Release)
        {
            auto& h = held_[static_cast<std::size_t>((sp16::indexOf(e.control) - 1) & (core::kPads - 1))];
            if (h.note >= 0)
                host_->command({"trk.audition", h.track, h.note, 0});
            h = {};
            return true;
        }
        if (sp16::isPad(e.control) || sp16::isStep(e.control))
            return true;
        if (e.kind == Kind::Press && e.control == sp16::Control::ExtClear) // Delete: clear the line
        {
            if (needEdit() && v.phrase >= 0)
                writeLine(-1, 0, false);
            return true;
        }
        return keyboardKey(e, v);
    }

    // Fork 0.2.2: the tracker keyboard (deck keyboard/KeyMap.h) — note keys over two octaves from C of OCT, the row
    // keys, ` OFF.
    bool keyboardKey(const hal::ControlEvent& e, const PhraseView& v)
    {
        namespace C = sp16::Control;
        if (sp16::isNoteKey(e.control))
        {
            const int k = sp16::noteKeySemitone(e.control);
            auto& h = keyHeld_[static_cast<std::size_t>(k)];
            if (e.kind == Kind::Release)
            {
                if (h.note >= 0)
                    host_->command({"trk.audition", h.track, h.note, 0});
                h = {};
                return true;
            }
            if (e.kind != Kind::Press)
                return true;
            const int track = std::clamp(host_->state().selectedTrack - 1, 0, core::kTracks - 1);
            const int note = std::clamp(octave_ * 12 + 12 + k, 0, kMaxNote);
            const auto* tv = host_->viewAs<TrackerView>("tracker");
            const int fixed = tv != nullptr && instrument_ >= 0 && instrument_ < TrackerView::kInstruments
                                  ? tv->instrumentPlay[static_cast<std::size_t>(instrument_)].entryVelocity : 0;
            const int velocity = fixed > 0 ? std::min(fixed, 127) : std::clamp<int>(e.value, 1, 127);
            h = {track, note};
            host_->command({"trk.audition", track, note | (instrument_ >= 0 ? (instrument_ + 2) << 8 : 0), velocity});
            if (edit_ && v.phrase >= 0)
                writeLine(note, velocity);
            return true;
        }
        if (e.kind != Kind::Press)
            return false;
        switch (e.control)
        {
        case C::ExtRowUp: moveRow(-1); return true;
        case C::ExtRowDown: moveRow(1); return true;
        case C::ExtPageUp: moveRow(-16); return true;
        case C::ExtPageDown: moveRow(16); return true;
        case C::ExtTop: row_ = 0; return true;
        case C::ExtBottom: row_ = std::max(0, v.lines - 1); return true;
        case C::ExtFieldLeft: moveField(-1); return true;
        case C::ExtFieldRight: moveField(1); return true;
        case C::ExtOctaveDown:
        case C::ExtOctaveUp:
        {
            octave_ = std::clamp(setting(kSetOctave, octave_) + (e.control == C::ExtOctaveUp ? 1 : -1), 0, 8);
            store(kSetOctave, octave_);
            char text[kTextChars];
            std::snprintf(text, sizeof text, "OCTAVE %d", octave_);
            host_->showToast(text);
            return true;
        }
        case C::ExtStepDown:
        case C::ExtStepUp:
        {
            const int step = std::clamp(setting(kSetEditStep, 1) + (e.control == C::ExtStepUp ? 1 : -1), 0, 16);
            store(kSetEditStep, step);
            char text[kTextChars];
            std::snprintf(text, sizeof text, "EDIT STEP %d", step);
            host_->showToast(text);
            return true;
        }
        case C::ExtInsertRow:
        case C::ExtDeleteRow:
            if (needEdit())
                shiftLines(e.control == C::ExtInsertRow);
            return true;
        case C::ExtNoteOff:
            if (needEdit() && v.phrase >= 0)
                writeLine(PhraseView::kNoteOff, 0);
            return true;
        default: return false;
        }
    }

    // --- knob strip ---
    const ColumnSpec* stripSpec(std::string_view key) const override
    {
        if (key == "phr.base")
            return &kBaseSpec;
        for (int i = 0; i < kKnobs; ++i)
            if (key == kKnobKeys[i])
                return &kSpecs[i];
        return nullptr;
    }
    void stripColumn(int column, ParamColumnModel& c) const override
    {
        if (column < 0 || column >= kKnobs)
            return;
        const auto& v = view();
        auto& text = text_[static_cast<std::size_t>(column)];
        int len = 0;
        if (page_ == 1)
        {
            c.disabled = v.instrument < 0 || v.phrase < 0 || column != kKnobBase;
            if (column == kKnobBase)
                len = formatNote(v.baseNote, text.data(), text.size());
            c.valueText = std::string_view(text.data(), static_cast<std::size_t>(std::clamp(len, 0, static_cast<int>(kTextChars) - 1)));
            return;
        }
        switch (column)
        {
        case kKnobLine: len = std::snprintf(text.data(), text.size(), "%02d", row_); break;
        case kKnobPhrase:
            len = newPending_      ? std::snprintf(text.data(), text.size(), "NEW")
                  : v.playing >= 0 ? std::snprintf(text.data(), text.size(), "%02d", v.playing + 1)
                                   : std::snprintf(text.data(), text.size(), "OFF");
            break;
        case kKnobNote:
        {
            const int line = row_ & (PhraseView::kMaxLines - 1);
            if (field_ % 2 == kFieldVel)
            {
                c.spec = &kVelSpec;
                const int n = v.noteAt(column_(), line);
                len = n >= 0 ? std::snprintf(text.data(), text.size(), "%d", v.velocityAt(column_(), line))
                             : std::snprintf(text.data(), text.size(), "--");
            }
            else
                len = formatNote(v.noteAt(column_(), line), text.data(), text.size());
            break;
        }
        case kKnobLines:
            len = std::snprintf(text.data(), text.size(), "%d%s", v.lines, v.loop ? " LOOP" : "");
            break;
        case kKnobLpb: len = std::snprintf(text.data(), text.size(), "%d", v.lpb); break;
        case kKnobCols: len = std::snprintf(text.data(), text.size(), "%d", v.columns); break;
        default: break;
        }
        c.disabled = v.instrument < 0 || (v.phrase < 0 && column != kKnobLine);
        c.valueText = std::string_view(text.data(), static_cast<std::size_t>(std::clamp(len, 0, static_cast<int>(kTextChars) - 1)));
    }
    long long stripSteps(int, const ColumnSpec&, bool) const override { return 0; }
    bool stripTabTap() override
    {
        if (host_ == nullptr)
            return false;
        page_ = page_ == 0 ? 1 : 0;
        host_->bindStrip(page_ == 1 ? &kPage2Strip : nullptr);
        return true;
    }
    bool stripTurn(int column, const ColumnSpec&, int detents, bool fine) override
    {
        if (host_ == nullptr)
            return false;
        const auto& v = view();
        if (page_ == 1)
        {
            if (column == kKnobBase && v.instrument >= 0 && v.phrase >= 0)
                host_->command({"trk.phraseProps", v.instrument, v.phrase, kPropBase << 8 | std::clamp(v.baseNote + detents, 0, kMaxNote)});
            return true;
        }
        if (column == kKnobLine)
        {
            moveRow(detents * rowDirection(host_));
            return true;
        }
        if (v.instrument < 0 || v.phrase < 0)
            return true;
        switch (column)
        {
        case kKnobPhrase: // the phrase the instrument plays (and that is edited here); below 01 = OFF
        {
            // 0.3.0: past the last phrase the knob shows NEW; one more detent right makes a new phrase.
            if (detents > 0 && v.phraseCount < kMaxPhrases && (newPending_ || v.playing >= v.phraseCount - 1))
            {
                if (! newPending_)
                {
                    newPending_ = true;
                    host_->showToast("TURN AGAIN FOR A NEW PHRASE");
                    return true;
                }
                newPending_ = false;
                if (host_->command({"trk.phraseNew", v.instrument, 0, 0}))
                {
                    char text[kTextChars];
                    std::snprintf(text, sizeof text, "NEW PHRASE %02d", v.phraseCount + 1);
                    host_->showToast(text);
                }
                return true;
            }
            newPending_ = false;
            const int next = std::clamp(v.playing + detents, -1, v.phraseCount - 1);
            host_->command({"trk.phraseSelect", v.instrument, next, 0});
            if (next >= 0)
                host_->command({"trk.phraseFocus", v.instrument, next, 0});
            return true;
        }
        case kKnobNote: // 0.3.0: the cursor stays (it moved a line per turn)
        {
            if (! needEdit())
                return true;
            const int line = row_ & (PhraseView::kMaxLines - 1);
            const int cur = v.noteAt(column_(), line);
            if (field_ % 2 == kFieldVel) // VEL: 4 per detent (SHIFT: 1), only on a note
            {
                if (cur >= 0)
                    writeLine(cur, std::clamp(v.velocityAt(column_(), line) + detents * (fine ? 1 : 4), 1, 127), false);
                return true;
            }
            if (fine) // SHIFT: insert (right) / delete (left) lines at the cursor, as TRACKER's cells
            {
                for (int i = 0; i < std::abs(detents); ++i)
                    shiftLines(detents > 0);
                host_->showToast(detents > 0 ? "INSERT" : "DELETE");
                return true;
            }
            // As TRACKER: below the lowest note = OFF.
            const int at = cur >= 0 ? cur : cur == PhraseView::kNoteOff ? -1 : lastNote_;
            const int pos = std::clamp(at + detents, -1, kMaxNote);
            writeLine(pos < 0 ? static_cast<int>(PhraseView::kNoteOff) : pos, 0, false);
            return true;
        }
        case kKnobLines:
            if (fine) // SHIFT: LOOP on / off
                host_->command({"trk.phraseProps", v.instrument, v.phrase, kPropLoop << 8 | (v.loop ? 0 : 1)});
            else
                host_->command({"trk.phraseProps", v.instrument, v.phrase,
                                kPropLines << 8 | std::clamp(v.lines + detents, 1, PhraseView::kMaxLines)});
            return true;
        case kKnobLpb:
            host_->command({"trk.phraseProps", v.instrument, v.phrase, kPropLpb << 8 | std::clamp(v.lpb + detents, 1, kMaxLpb)});
            return true;
        case kKnobCols:
            host_->command({"trk.phraseColumns", v.instrument, v.phrase, std::clamp(v.columns + detents, 1, PhraseView::kMaxColumns)});
            return true;
        default: return false;
        }
    }

private:
    // Fields run NOTE, VEL of column 1, then of column 2 …; the cursor's column and field (NOTE / VEL).
    int column_() const noexcept { return std::clamp(field_ / 2, 0, std::max(0, view().columns - 1)); }
    void moveField(int by)
    {
        const int n = std::max(1, view().columns) * 2;
        field_ = ((std::min(field_, n - 1) + by) % n + n) % n;
    }
    void moveRow(int by)
    {
        const int n = std::clamp(view().lines, 1, PhraseView::kMaxLines);
        row_ = ((row_ + by) % n + n) % n;
    }
    bool needEdit()
    {
        if (! edit_ && host_ != nullptr)
            host_->showToast("EDIT is off (REC)");
        return edit_;
    }
    // OFF on an empty line, else clear it (as TRACKER's push); the cursor moves EDIT STEP lines after an OFF.
    void offOrClear()
    {
        const auto& v = view();
        if (v.phrase < 0 || ! needEdit())
            return;
        const int n = v.noteAt(column_(), row_ & (PhraseView::kMaxLines - 1));
        if (n == PhraseView::kNoNote)
            writeLine(PhraseView::kNoteOff, 0);
        else
            writeLine(-1, 0, false);
    }
    void shiftLines(bool insert)
    {
        const auto& v = view();
        if (v.instrument >= 0 && v.phrase >= 0)
            host_->command({"trk.phraseShift", v.instrument, v.phrase | row_ << 8, insert ? 1 : 0});
    }
    void store(std::string_view key, int value)
    {
        if (host_ != nullptr && host_->values().spec(key) != nullptr)
            host_->values().set(key, 0, static_cast<float>(value));
    }
    // note: MIDI note, PhraseView::kNoteOff, or −1 = clear; velocity 0 = keep. With `advance`, the cursor then moves
    // EDIT STEP lines (TRACKER's setting).
    void writeLine(int note, int velocity, bool advance = true)
    {
        const auto& v = view();
        if (v.instrument < 0 || v.phrase < 0)
            return;
        const int code = note == PhraseView::kNoteOff ? 0 : note < 0 ? 1 : note + 2;
        host_->command({"trk.phraseLine", v.instrument, v.phrase | row_ << 8, code | velocity << 8 | column_() << 16});
        if (note >= 0)
            lastNote_ = note;
        if (advance)
            moveRow(setting(kSetEditStep, 1));
    }
    int setting(std::string_view key, int fallback) const
    {
        if (host_ == nullptr || host_->values().spec(key) == nullptr)
            return fallback;
        return static_cast<int>(std::lround(host_->values().get(key, 0)));
    }

    struct Held
    {
        int track = 0, note = -1;
    };
    ScreenHost* host_;
    int instrument_ = -1, octave_ = 4, lastNote_ = 60;
    int field_ = kFieldNote; // 0.3.0: NOTE / VEL (0.10.0: 2 per column: column = field_ / 2, VEL = odd)
    int page_ = 0;           // the knob page: 0 = LINE … COLS, 1 = BASE (tap the strip's tab)
    mutable bool newPending_ = false; // 0.3.0: the PHRASE knob is past the last phrase (NEW)
    struct KeyHeld
    {
        int track = 0, note = -1;
    };
    std::array<KeyHeld, 32> keyHeld_ {}; // the tracker keyboard's note keys
    mutable int row_ = 0;
    bool edit_ = false;
    std::array<Held, core::kPads> held_ {};
    mutable std::array<std::array<char, kTextChars>, kKnobs> text_ {};
};

std::unique_ptr<Widget> makePhraseBody(const ScreenSpec&, const BodyArgs& a)
{
    return std::make_unique<PhraseBody>(a);
}
} // namespace

void registerPhrase(ScreenRegistry& screens, BodyRegistry& bodies)
{
    bodies.add("Phrase", &makePhraseBody);
    screens.add(ScreenSpec {.id = "track.phrase",
                            .title = "PHRASE",
                            .parent = "track.instrument",
                            .body = BodyTemplate::Grid,
                            .contextBar = ContextBarKind::TrackContext,
                            .rail = {},
                            .bodyComponent = "Phrase",
                            .strip = {"PHRASE  1/2",
                                      {"phr.line", "phr.phrase", "phr.note", "phr.lines", "phr.lpb", "phr.cols"},
                                      1u << 3}});
}
} // namespace gui::screens
