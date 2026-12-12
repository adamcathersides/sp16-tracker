// ARRANGER (fork, tracker-first DESIGN-v2 §2c): the song's order list — which pattern each
// song position plays. Reached from the context bar's POS · PAT · ROW readout and the ARRANGER menu button.
//
// The list: one row per position — POS, the pattern's COLOUR swatch, the pattern (decimal 00–255; no "PAT", Developer
// 2026-12-12), its NAME, its length, "empty" when it holds no notes; the playing position marked ▶ (its row
// counting), the cursor highlighted, the pattern TRACKER edits marked EDIT. An empty order list shows one position: the pattern TRACKER edits, looped —
// the first edit here makes it the song's position 00.
// SELECT turn = the cursor; SELECT push (or a tap on the cursor's row) = edit that position's pattern on TRACKER.
// JUMP (0.3.0): SHIFT + SELECT push (or SHIFT + a tap on a row) = playing, that position's row 0 plays from the next
// row; stopped, PLAY starts there (marked START). Not in LIVE mode.
// Rail: NEW (a new empty pattern after the cursor, the same length) · CLONE (a copy as a new pattern, after) · REPEAT
// (the same pattern again, after) · DELETE (the position; its pattern stays; the last one stays) · LOOP (0.3.0: the
// cursor's position repeats; SHIFT + LOOP extends the loop to the cursor; LOOP inside the loop = off; a bracket on the
// list, "LOOP 02–05" on the context bar) · MODE (Developer 2026-12-11): ARRANGEMENT (the order list plays) ↔ LIVE (the
// cursor's pattern loops; LIVE's STEP keys queue others) — the switch happens where the playing pattern ends (stopped:
// at once). NAME (the pattern's name, on-screen keyboard) is the info panel's button beside COLOUR.
// Knobs: POSITION · PATTERN (which pattern the position plays) · ROWS (its length, 1–256; SHIFT: one row, else a beat)
// · LPB (the song's lines per beat) · MOVE (the position up / down the list) · COLOUR (the pattern's: none, 1–16 =
// the track colours). The COLOUR button in the info panel (tap) opens the colour picker (PatternColourScreen.cpp: any
// colour, recent colours; Developer 2026-12-12). NAME and COLOUR belong to the pattern: every position playing it
// shows them.
// Data: view "arranger" (ArrangerView.h); commands arr.* and trk.pattern (app/views/track/Tracker.cpp).
#include "gui/screens/tracker/ArrangerView.h"
#include "gui/screens/tracker/RowDirection.h"

#include "deck/boards/sp16/Controls.h"
#include "gui/core/Layout.h"
#include "gui/core/Owners.h"
#include "gui/core/Popup.h"
#include "gui/core/Touch.h"
#include "gui/core/UiState.h"
#include "gui/screens/Screens.h"
#include "gui/theme/Draw.h"
#include "gui/theme/Theme.h"
#include "gui/widgets/ParamColumn.h"
#include "gui/widgets/RailItem.h"

#include <algorithm>
#include <array>
#include <cmath>
#include <cstdio>
#include <string>
#include <string_view>

namespace gui::screens
{
namespace
{
namespace L = layout;
namespace tk = ::gui::tokens;
using Kind = hal::ControlEvent::Kind;

constexpr RectF kArea {224, L::contentTop, 1040, L::contentH};
constexpr RectF kList {224, L::contentTop, 520, L::contentH};
constexpr float kHeadH = 28, kRowH = 26, kInfoX = 776, kRowsX = 360, kNameX = 128;
constexpr int kKnobs = core::kKnobs;
constexpr std::size_t kTextChars = 128; // the LIVE lines and a 16-character name (UTF-8: up to 64 bytes)
constexpr int kMaxPattern = 255, kMaxRows = 256, kMaxLpb = 32;
// domain::trk::OrderOp
constexpr int kOpNew = 0, kOpClone = 1, kOpRepeat = 2, kOpDelete = 3, kOpUp = 4, kOpDown = 5;
constexpr int kRailNew = 0, kRailClone = 1, kRailRepeat = 2, kRailDelete = 3, kRailLoop = 4, kRailMode = 5;
constexpr int kKnobPos = 0, kKnobPattern = 1, kKnobRows = 2, kKnobLpb = 3, kKnobMove = 4, kKnobColour = 5;
constexpr int kColours = core::kTracks; // knob 6 steps through the track colours (theme::trackColour)
constexpr RectF kColourButton {kInfoX, L::contentTop + 26 + 30 - 18, 140, 36}; // the info panel's COLOUR button
constexpr RectF kNameButton {kInfoX + 150, kColourButton.y, 324, 36};           // … and NAME (with the name)
constexpr float kLoopX = kList.x + kList.w - 10; // the LOOP bracket on the list's right edge
constexpr int kNameMax = 16;   // = domain::trk::kPatternNameMax (characters)
constexpr std::string_view kKnobKeys[kKnobs] = {"arr.position", "arr.patternNo", "arr.rowsNo", "arr.lpbNo", "arr.move", "arr.colourNo"};

ColumnSpec makeColumn(std::string_view label, float lo, float hi)
{
    ColumnSpec c;
    c.label = label;
    c.kind = ColumnSpec::Kind::Integer;
    c.minValue = lo;
    c.maxValue = hi;
    return c;
}
const ColumnSpec kSpecs[kKnobs] = {makeColumn("POSITION", 0, 255), makeColumn("PATTERN", 0, kMaxPattern),
                                   makeColumn("ROWS", 1, kMaxRows),    makeColumn("LPB", 1, kMaxLpb),
                                   makeColumn("MOVE", -1, 1),          makeColumn("COLOUR", -1, kColours - 1)};

class ArrangerBody final : public Widget, public StripOwner, public RailOwner
{
public:
    explicit ArrangerBody(const BodyArgs& a) noexcept : host_(a.host)
    {
        // Back from the colour picker: where the cursor was. Else start on the playing position, else the first one
        // that plays the pattern TRACKER edits.
        const auto& v = view();
        if (host_ != nullptr && host_->state().arrangerReturn >= 0)
        {
            cursor_ = host_->state().arrangerReturn;
            host_->state().arrangerReturn = -1;
            return;
        }
        cursor_ = v.playingPos >= 0 ? v.playingPos : 0;
        if (v.playingPos < 0)
            for (int i = 0; i < v.count; ++i)
                if (v.pattern[static_cast<std::size_t>(i)] == v.editedPattern)
                {
                    cursor_ = i;
                    break;
                }
    }

    RectF bounds() const noexcept override { return kArea; }

    const ArrangerView& view() const
    {
        static const ArrangerView kEmpty {};
        const auto* v = host_ != nullptr ? host_->viewAs<ArrangerView>("arranger") : nullptr;
        return v != nullptr ? *v : kEmpty;
    }
    int cursor() const { return std::clamp(cursor_, 0, std::max(0, view().count - 1)); }
    int patternAt(int pos) const { return view().pattern[static_cast<std::size_t>(std::clamp(pos, 0, ArrangerView::kMaxPositions - 1))]; }
    static int shownRows() { return static_cast<int>((kList.h - kHeadH - 4) / kRowH); }
    int firstShown() const
    {
        const int shown = shownRows();
        return std::clamp(cursor() - shown / 2, 0, std::max(0, view().count - shown));
    }

    void build(DrawList& dl, const UiContext& ctx) const override
    {
        const auto& p = ctx.palette;
        const auto& v = view();
        const int cur = cursor();
        dl.fill(kArea, p.surface1, tk::radiusM);
        dl.text(kList.x + 12, kList.y + kHeadH / 2, Align::Left, TextStyleId::Caption, p.text3, "POS");
        dl.text(kList.x + 92, kList.y + kHeadH / 2, Align::Left, TextStyleId::Caption, p.text3, "PATTERN");
        dl.text(kList.x + kRowsX, kList.y + kHeadH / 2, Align::Left, TextStyleId::Caption, p.text3, "ROWS");
        dl.fill({kList.x + 4, kList.y + kHeadH - 1, kList.w - 8, 1}, p.border);
        char text[kTextChars];
        const int first = firstShown();
        for (int i = first; i < std::min(v.count, first + shownRows()); ++i)
        {
            const float y = kList.y + kHeadH + static_cast<float>(i - first) * kRowH, yc = y + kRowH / 2;
            const int pat = v.pattern[static_cast<std::size_t>(i)];
            const bool plays = v.playingPos == i;
            if (i == cur)
                dl.fill({kList.x + 4, y + 1, kList.w - 8, kRowH - 2}, p.accentWeak, tk::radiusXs);
            if (plays)
                dl.fill({kList.x + 4, y + 1, 4, kRowH - 2}, p.play, 0);
            std::snprintf(text, sizeof text, "%s%02d", plays ? "\xE2\x96\xB6 " : "  ", i); // ▶
            dl.text(kList.x + 12, yc, Align::Left, TextStyleId::Body, plays ? p.play : i == cur ? p.accent : p.text2, text);
            const int colour = v.colour[static_cast<std::size_t>(i)];
            if (colour >= 0) // the pattern's COLOUR: a swatch before its number
                dl.fill({kList.x + 76, y + 5, 8, kRowH - 10}, theme::patternColour(colour), tk::radiusXs);
            std::snprintf(text, sizeof text, "%02d", pat);
            dl.text(kList.x + 92, yc, Align::Left, TextStyleId::Body, v.hasNotes[static_cast<std::size_t>(i)] ? p.text1 : p.text3, text);
            const auto& name = v.name[static_cast<std::size_t>(i)];
            if (name[0] != 0)
                dl.text(kList.x + kNameX, yc, Align::Left, TextStyleId::Body, p.text1, name.data());
            else if (! v.hasNotes[static_cast<std::size_t>(i)])
                dl.text(kList.x + kNameX, yc, Align::Left, TextStyleId::Caption, p.text3, "empty");
            if (plays && v.playRow >= 0)
                std::snprintf(text, sizeof text, "%02d / %d", v.playRow, v.rows[static_cast<std::size_t>(i)]);
            else
                std::snprintf(text, sizeof text, "%d", v.rows[static_cast<std::size_t>(i)]);
            dl.text(kList.x + kRowsX, yc, Align::Left, TextStyleId::Body, plays ? p.play : p.text2, text);
            if (pat == v.editedPattern)
                dl.text(kList.x + kList.w - 22, yc, Align::Right, TextStyleId::Caption, p.accent, "EDIT");
            if (i == v.cuePos) // JUMP while stopped: PLAY starts here
                dl.text(kList.x + kList.w - 64, yc, Align::Right, TextStyleId::Caption, p.play, "START");
            if (i >= v.loopStart && i <= v.loopEnd && v.loopStart >= 0) // the LOOP bracket
            {
                const float top = i == v.loopStart ? y + 4 : y, bottom = i == v.loopEnd ? y + kRowH - 4 : y + kRowH;
                dl.fill({kLoopX, top, 3, bottom - top}, p.mod, 0);
                if (i == v.loopStart)
                    dl.fill({kLoopX - 6, top, 9, 3}, p.mod, 0);
                if (i == v.loopEnd)
                    dl.fill({kLoopX - 6, bottom - 3, 9, 3}, p.mod, 0);
            }
        }

        // The cursor's position.
        float y = kArea.y + 26;
        std::snprintf(text, sizeof text, "POSITION %02d  \xC2\xB7  PATTERN %02d", cur, patternAt(cur));
        dl.text(kInfoX, y, Align::Left, TextStyleId::Title, p.text1, text);
        y += 30;
        {
            const int colour = v.colour[static_cast<std::size_t>(cur)];
            const auto& name = v.name[static_cast<std::size_t>(cur)];
            // The COLOUR button: the pattern's colour (or none); a tap opens the colour picker.
            const RectF b = kColourButton;
            dl.fill(b, p.surface2, tk::radiusS);
            dl.stroke(b, p.border, 1, tk::radiusS);
            if (colour >= 0)
                dl.fill({b.x + 8, b.y + 8, 20, b.h - 16}, theme::patternColour(colour), tk::radiusXs);
            else
                dl.stroke({b.x + 8, b.y + 8, 20, b.h - 16}, p.text3, 1, tk::radiusXs);
            dl.text(b.x + 38, b.y + b.h / 2, Align::Left, TextStyleId::Label, p.text1, "COLOUR");
            // The NAME button (0.3.0: moved from the rail for LOOP): the pattern's name; a tap opens the keyboard.
            const RectF nb = kNameButton;
            dl.fill(nb, p.surface2, tk::radiusS);
            dl.stroke(nb, p.border, 1, tk::radiusS);
            dl.text(nb.x + 12, nb.y + nb.h / 2, Align::Left, TextStyleId::Label, p.text1, "NAME");
            dl.text(nb.x + 76, nb.y + nb.h / 2, Align::Left, TextStyleId::Body, name[0] != 0 ? p.text1 : p.text3,
                    name[0] != 0 ? name.data() : "none");
            y += 40; // below the buttons
        }
        std::snprintf(text, sizeof text, "%d rows  \xC2\xB7  LPB %d  \xC2\xB7  %d positions", v.rows[static_cast<std::size_t>(cur)], v.lpb, v.count);
        dl.text(kInfoX, y, Align::Left, TextStyleId::Body, p.text2, text);
        y += 28;
        modeLine(v, text, sizeof text);
        dl.text(kInfoX, y, Align::Left, TextStyleId::Body, v.live >= 0 ? p.warn : p.play, text);
        y += 24;
        loopLine(v, text, sizeof text);
        dl.text(kInfoX, y, Align::Left, TextStyleId::Body, v.loopStart >= 0 ? p.mod : p.text3, text);
        y += 24;
        if (v.implicit)
        {
            dl.text(kInfoX, y, Align::Left, TextStyleId::Caption, p.text2, "No song yet: PLAY loops the pattern TRACKER edits.");
            dl.text(kInfoX, y + 20, Align::Left, TextStyleId::Caption, p.text2, "NEW / CLONE / REPEAT start the song from it.");
            y += 44;
        }
        y += 12;
        static constexpr std::string_view kHelp[] = {
            "SELECT push: edit this pattern on TRACKER",
            "NEW: a new empty pattern after this one",
            "CLONE: a copy of this pattern, as a new pattern",
            "REPEAT: this pattern again (the same pattern)",
            "DELETE: remove the position (the pattern stays)",
            "LOOP: repeat this position (SHIFT + LOOP: up to here)",
            "SHIFT + SELECT push: jump here (stopped: start here)",
            "MODE: ARRANGEMENT \xE2\x86\x94 LIVE (loops this pattern)",
            "Knobs: PATTERN changes it, ROWS its length,",
            "MOVE shifts the position up / down",
        };
        for (const auto line : kHelp)
        {
            dl.text(kInfoX, y, Align::Left, TextStyleId::Caption, p.text3, line);
            y += 20;
        }
    }

    bool dirty(double) const override { return host_ != nullptr && host_->state().playing; }

    bool handle(const hal::ControlEvent& e, UiContext&) override
    {
        if (host_ == nullptr)
            return false;
        if (e.control == sp16::Control::Selector && e.kind == Kind::Turn)
        {
            cursor_ = std::clamp(cursor() + e.value * rowDirection(host_), 0, std::max(0, view().count - 1));
            return true;
        }
        if (e.control == sp16::Control::SelectorPush && e.kind == Kind::Press)
        {
            if (host_->state().shift)
                jump(cursor());
            else
                edit();
            return true;
        }
        if (touch::isTouch(e) && e.value == touch::kDown)
        {
            const float x = touch::x(e), y = touch::y(e);
            if (contains(kColourButton, x, y))
            {
                openColourPicker();
                return true;
            }
            if (contains(kNameButton, x, y))
            {
                askName();
                return true;
            }
            if (! contains(kList, x, y) || y < kList.y + kHeadH)
                return false;
            const int i = firstShown() + static_cast<int>((y - kList.y - kHeadH) / kRowH);
            if (i < view().count)
            {
                if (host_->state().shift) // SHIFT + a tap: JUMP there
                {
                    cursor_ = i;
                    jump(i);
                }
                else if (i == cursor()) // a tap on the cursor's row: edit it
                    edit();
                else
                    cursor_ = i;
            }
            return true;
        }
        return false;
    }

    // --- rail ---
    bool railActivate(int index, const RailItemSpec&, float, float) override
    {
        const int cur = cursor();
        switch (index)
        {
        case kRailNew: op(kOpNew, cur + 1, "NEW PATTERN"); return true;
        case kRailClone: op(kOpClone, cur + 1, "CLONED"); return true;
        case kRailRepeat: op(kOpRepeat, cur + 1, "REPEATED"); return true;
        case kRailDelete:
            if (view().count <= 1)
                host_->showToast("The song keeps one position");
            else
                op(kOpDelete, std::min(cur, view().count - 2), "POSITION DELETED");
            return true;
        case kRailLoop: loop(cur); return true;
        case kRailMode: toggleMode(); return true;
        default: return false;
        }
    }
    bool railTapKeepsBodyFocus() const override { return true; } // SELECT stays on the positions after a tap
    bool ownsShiftPush() const override { return true; }         // SHIFT + SELECT push = JUMP (0.3.0)
    void railState(int index, const RailItemSpec&, RailItemState& s) const override
    {
        if (index == kRailDelete)
            s.disabled = view().count <= 1;
        if (index == kRailMode)
            s.value = view().live >= 0 ? "LIVE" : "ARRANGEMENT";
        if (index == kRailLoop)
        {
            const auto& v = view();
            if (v.loopStart < 0)
                s.value = "OFF";
            else
            {
                if (v.loopStart == v.loopEnd)
                    std::snprintf(loopText_.data(), loopText_.size(), "%02d", v.loopStart);
                else
                    std::snprintf(loopText_.data(), loopText_.size(), "%02d\xE2\x80\x93%02d", v.loopStart, v.loopEnd);
                s.value = loopText_.data();
            }
        }
    }

    // --- knobs ---
    const ColumnSpec* stripSpec(std::string_view key) const override
    {
        for (int k = 0; k < kKnobs; ++k)
            if (! kKnobKeys[k].empty() && key == kKnobKeys[k])
                return &kSpecs[k];
        return nullptr;
    }
    void stripColumn(int column, ParamColumnModel& c) const override
    {
        if (column < 0 || column >= kKnobs)
            return;
        const auto& v = view();
        const int cur = cursor();
        auto& text = text_[static_cast<std::size_t>(column)];
        int len = 0;
        switch (column)
        {
        case kKnobPos: c.value = static_cast<float>(cur); len = std::snprintf(text.data(), text.size(), "%02d", cur); break;
        case kKnobPattern: c.value = static_cast<float>(patternAt(cur)); len = std::snprintf(text.data(), text.size(), "%02d", patternAt(cur)); break;
        case kKnobRows:
            c.value = static_cast<float>(v.rows[static_cast<std::size_t>(cur)]);
            len = std::snprintf(text.data(), text.size(), "%d", v.rows[static_cast<std::size_t>(cur)]);
            break;
        case kKnobLpb: c.value = static_cast<float>(v.lpb); len = std::snprintf(text.data(), text.size(), "%d", v.lpb); break;
        case kKnobMove: c.value = 0; len = std::snprintf(text.data(), text.size(), "\xE2\x96\xB2\xE2\x96\xBC"); break; // ▲▼
        case kKnobColour:
        {
            const int k = paletteIndex(v.colour[static_cast<std::size_t>(cur)]);
            c.value = static_cast<float>(std::max(k, -1));
            len = v.colour[static_cast<std::size_t>(cur)] < 0 ? std::snprintf(text.data(), text.size(), "NONE")
                  : k >= 0 ? std::snprintf(text.data(), text.size(), "%02d", k + 1)
                           : std::snprintf(text.data(), text.size(), "OWN"); // a colour from the picker
            break;
        }
        default: c.disabled = true; return;
        }
        c.valueText = std::string_view(text.data(), static_cast<std::size_t>(std::clamp(len, 0, static_cast<int>(text.size()) - 1)));
    }
    long long stripSteps(int, const ColumnSpec&, bool) const override { return 0; } // relative: one per detent
    bool stripTurn(int column, const ColumnSpec&, int detents, bool fine) override
    {
        if (host_ == nullptr)
            return false;
        const auto& v = view();
        const int cur = cursor();
        switch (column)
        {
        case kKnobPos: cursor_ = std::clamp(cur + detents * rowDirection(host_), 0, std::max(0, v.count - 1)); return true;
        case kKnobPattern: host_->command({"arr.pattern", cur, std::clamp(patternAt(cur) + detents, 0, kMaxPattern), 0}); return true;
        case kKnobRows: // a beat (LPB rows) per detent; SHIFT: one row
        {
            const int step = fine ? 1 : std::max(1, v.lpb);
            host_->command({"arr.rows", patternAt(cur), std::clamp(v.rows[static_cast<std::size_t>(cur)] + detents * step, 1, kMaxRows), 0});
            return true;
        }
        case kKnobLpb: host_->command({"arr.lpb", std::clamp(v.lpb + detents, 1, kMaxLpb), 0, 0}); return true;
        case kKnobMove:
            for (int i = 0; i < std::abs(detents); ++i)
                op(detents > 0 ? kOpDown : kOpUp, std::clamp(cursor() + (detents > 0 ? 1 : -1), 0, std::max(0, v.count - 1)), nullptr);
            return true;
        case kKnobColour: // NONE, then the 16 track colours (a picked colour of its own: from NONE)
        {
            const int k = std::clamp(std::max(paletteIndex(v.colour[static_cast<std::size_t>(cur)]), -1) + detents, -1, kColours - 1);
            host_->command({"arr.colour", patternAt(cur), k < 0 ? -1 : static_cast<int>(theme::trackColour(k + 1) & 0x00FFFFFFu), 0});
            return true;
        }
        default: return false;
        }
    }

private:
    // A COLOUR's track colour index 0–15 (knob 6), −1 = none, −2 = a colour of its own (the picker).
    static int paletteIndex(int rgb)
    {
        if (rgb < 0)
            return -1;
        for (int k = 0; k < kColours; ++k)
            if (static_cast<std::uint32_t>(rgb) == (theme::trackColour(k + 1) & 0x00FFFFFFu))
                return k;
        return -2;
    }
    void openColourPicker()
    {
        auto& st = host_->state();
        st.colourPattern = patternAt(cursor());
        st.colourStart = view().colour[static_cast<std::size_t>(cursor())];
        st.arrangerReturn = cursor();
        host_->open("track.patternColour");
    }
    // An order edit at the cursor; on success the cursor goes to `next` (where domain::trk::editOrder leaves it).
    void op(int what, int next, const char* toast)
    {
        if (! host_->command({"arr.op", what, cursor(), 0}))
            return;
        cursor_ = next;
        if (toast != nullptr)
            host_->showToast(toast);
    }
    void edit()
    {
        host_->command({"trk.pattern", patternAt(cursor()), 0, 0});
        host_->open("track.tracker");
    }
    // The mode line: ARRANGEMENT plays the order list, LIVE loops a pattern (and what is queued next).
    static void modeLine(const ArrangerView& v, char* text, std::size_t size)
    {
        char next[40] = "";
        if (v.queued >= 0)
            std::snprintf(next, sizeof next, "  \xE2\x86\x92  PAT %02d next", v.queued);
        else if (v.queued == -1)
            std::snprintf(next, sizeof next, "  \xE2\x86\x92  ARRANGEMENT next");
        if (v.live >= 0)
            std::snprintf(text, size, "MODE  LIVE  \xC2\xB7  PAT %02d loops%s", v.live, next);
        else
            std::snprintf(text, size, "MODE  ARRANGEMENT%s", next);
    }
    // The LOOP line: the positions that repeat, or how to set them.
    static void loopLine(const ArrangerView& v, char* text, std::size_t size)
    {
        if (v.loopStart < 0)
            std::snprintf(text, size, "LOOP  OFF");
        else if (v.loopStart == v.loopEnd)
            std::snprintf(text, size, "LOOP  %02d  (this position repeats)", v.loopStart);
        else
            std::snprintf(text, size, "LOOP  %02d\xE2\x80\x93%02d  (these positions repeat)", v.loopStart, v.loopEnd);
    }
    // LOOP (0.3.0): the cursor's position loops; SHIFT: the loop reaches to it; inside the loop: off (arr.loop).
    void loop(int pos)
    {
        const auto& v = view();
        const bool extend = host_->state().shift && v.loopStart >= 0;
        const bool off = ! extend && v.loopStart >= 0 && pos >= v.loopStart && pos <= v.loopEnd;
        if (! host_->command({"arr.loop", pos, extend ? 1 : 0, 0}))
            return;
        char text[48];
        const int from = extend ? std::min(v.loopStart, pos) : pos;
        const int to = extend ? (pos < v.loopStart ? v.loopEnd : pos) : pos;
        if (off)
            std::snprintf(text, sizeof text, "LOOP OFF");
        else if (from == to)
            std::snprintf(text, sizeof text, "LOOP %02d", from);
        else
            std::snprintf(text, sizeof text, "LOOP %02d\xE2\x80\x93%02d", from, to);
        host_->showToast(text);
    }
    // JUMP (0.3.0, SHIFT + SELECT push / SHIFT + tap): playing, `pos` plays from the next row; stopped, PLAY starts there.
    void jump(int pos)
    {
        if (view().live >= 0)
        {
            host_->showToast("JUMP plays in ARRANGEMENT mode");
            return;
        }
        if (! host_->command({"arr.jump", pos, 0, 0}))
            return;
        char text[40];
        std::snprintf(text, sizeof text, host_->state().playing ? "JUMP  %02d" : "START  %02d", pos);
        host_->showToast(text);
    }
    // MODE: ARRANGEMENT → LIVE looping the cursor's pattern; LIVE → ARRANGEMENT. Where the playing pattern ends.
    void toggleMode()
    {
        const bool toLive = view().live < 0;
        const int pattern = patternAt(cursor());
        if (! host_->command({"trk.queue", toLive ? pattern : -1, 0, 0}))
            return;
        char text[48];
        const char* when = host_->state().playing ? " next" : "";
        if (toLive)
            std::snprintf(text, sizeof text, "LIVE  \xC2\xB7  PAT %02d%s", pattern, when);
        else
            std::snprintf(text, sizeof text, "ARRANGEMENT%s", when);
        host_->showToast(text);
    }
    // NAME: the pattern's name (the shell's Dialog + keyboard, as TRACK NAME). Empty = none.
    void askName()
    {
        const int pattern = patternAt(cursor());
        DialogRequest r;
        r.title = "PATTERN NAME";
        char prompt[32];
        std::snprintf(prompt, sizeof prompt, "PATTERN %02d", pattern);
        r.prompt = prompt;
        r.text = std::string(view().name[static_cast<std::size_t>(cursor())].data());
        r.hint = "Up to 16 characters. Empty = no name.";
        r.buttons = {{"CANCEL", ButtonStyle::Plain}, {"OK", ButtonStyle::Primary}};
        r.allowEmpty = true;
        r.validate = [](std::string_view t) -> std::string
        {
            int chars = 0;
            for (const char c : t)
                chars += (static_cast<unsigned char>(c) & 0xC0u) != 0x80u ? 1 : 0; // lint-ok: UTF-8 lead bytes
            return chars > kNameMax ? "Too long" : std::string();
        };
        r.onResult = [h = host_, pattern](int button, std::string_view text)
        {
            const auto* v = h->viewAs<ArrangerView>("arranger");
            if (button == 1 && v != nullptr && v->setName)
                v->setName(pattern, text);
        };
        host_->showDialog(std::move(r));
    }

    ScreenHost* host_;
    int cursor_ = 0;
    mutable std::array<std::array<char, 16>, kKnobs> text_ {};
    mutable std::array<char, 16> loopText_ {}; // the LOOP rail item's value
};

std::unique_ptr<Widget> makeArrangerBody(const ScreenSpec&, const BodyArgs& a)
{
    return std::make_unique<ArrangerBody>(a);
}

constexpr RailItemSpec kArrangerRail[] = {{RailItemSpec::Kind::Button, "NEW"},
                                          {RailItemSpec::Kind::Button, "CLONE"},
                                          {RailItemSpec::Kind::Button, "REPEAT"},
                                          {RailItemSpec::Kind::Button, "DELETE"},
                                          {RailItemSpec::Kind::Option, "LOOP"},
                                          {RailItemSpec::Kind::Option, "MODE"}};
} // namespace

void registerArranger(ScreenRegistry& screens, BodyRegistry& bodies)
{
    bodies.add("Arranger", &makeArrangerBody);
    screens.add(ScreenSpec {.id = "track.arranger",
                            .title = "ARRANGER",
                            .parent = "track.tracker",
                            .body = BodyTemplate::RailContent,
                            .contextBar = ContextBarKind::Menu,
                            .rail = kArrangerRail,
                            .bodyComponent = "Arranger",
                            .strip = {"ARRANGER", {kKnobKeys[0], kKnobKeys[1], kKnobKeys[2], kKnobKeys[3], kKnobKeys[4], kKnobKeys[5]}, 0}});
}
} // namespace gui::screens
