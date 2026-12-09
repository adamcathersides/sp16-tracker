// ARRANGER (fork, tracker-first DESIGN-v2 §2c): the song's order list — which pattern each
// song position plays. Reached from the context bar's POS · PAT · ROW readout and the ARRANGER menu button.
//
// The list: one row per position — POS, the pattern (PAT, decimal 00–255), its length, a dot when it holds notes; the
// playing position marked ▶ (its row counting), the cursor highlighted, the pattern TRACKER edits marked EDIT. An empty
// order list shows one position: the pattern TRACKER edits, looped — the first edit here makes it the song's position 00.
// SELECT turn = the cursor; SELECT push = edit that position's pattern on TRACKER.
// Rail: NEW (a new empty pattern after the cursor, the same length) · CLONE (a copy as a new pattern, after) · REPEAT
// (the same pattern again, after) · DELETE (the position; its pattern stays; the last one stays) · EDIT (= SELECT push).
// Knobs: POSITION · PATTERN (which pattern the position plays) · ROWS (its length, 1–256; SHIFT: one row, else a beat)
// · LPB (the song's lines per beat) · MOVE (the position up / down the list).
// Data: view "arranger" (ArrangerView.h); commands arr.* and trk.pattern (app/views/track/Tracker.cpp).
#include "gui/screens/tracker/ArrangerView.h"

#include "deck/boards/sp16/Controls.h"
#include "gui/core/Layout.h"
#include "gui/core/Owners.h"
#include "gui/core/Touch.h"
#include "gui/core/UiState.h"
#include "gui/screens/Screens.h"
#include "gui/theme/Draw.h"
#include "gui/widgets/ParamColumn.h"
#include "gui/widgets/RailItem.h"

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

constexpr RectF kArea {224, L::contentTop, 1040, L::contentH};
constexpr RectF kList {224, L::contentTop, 520, L::contentH};
constexpr float kHeadH = 28, kRowH = 26, kInfoX = 776;
constexpr int kKnobs = core::kKnobs;
constexpr std::size_t kTextChars = 96; // the JAM live-loop line alone is 63 characters
constexpr int kMaxPattern = 255, kMaxRows = 256, kMaxLpb = 32;
// domain::trk::OrderOp
constexpr int kOpNew = 0, kOpClone = 1, kOpRepeat = 2, kOpDelete = 3, kOpUp = 4, kOpDown = 5;
constexpr int kRailNew = 0, kRailClone = 1, kRailRepeat = 2, kRailDelete = 3, kRailEdit = 4;
constexpr int kKnobPos = 0, kKnobPattern = 1, kKnobRows = 2, kKnobLpb = 3, kKnobMove = 4;
constexpr std::string_view kKnobKeys[kKnobs] = {"arr.position", "arr.patternNo", "arr.rowsNo", "arr.lpbNo", "arr.move", ""};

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
                                   makeColumn("MOVE", -1, 1),          makeColumn("", 0, 0)};

class ArrangerBody final : public Widget, public StripOwner, public RailOwner
{
public:
    explicit ArrangerBody(const BodyArgs& a) noexcept : host_(a.host)
    {
        // Start on the playing position, else the first one that plays the pattern TRACKER edits.
        const auto& v = view();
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
        dl.text(kList.x + 12, kList.y + kHeadH / 2, Align::Left, TextStyleId::Caption, p.text3, "POS    PATTERN       ROWS");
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
            std::snprintf(text, sizeof text, "PAT %02d", pat);
            dl.text(kList.x + 90, yc, Align::Left, TextStyleId::Body, v.hasNotes[static_cast<std::size_t>(i)] ? p.text1 : p.text3, text);
            if (plays && v.playRow >= 0)
                std::snprintf(text, sizeof text, "%02d / %d", v.playRow, v.rows[static_cast<std::size_t>(i)]);
            else
                std::snprintf(text, sizeof text, "%d", v.rows[static_cast<std::size_t>(i)]);
            dl.text(kList.x + 220, yc, Align::Left, TextStyleId::Body, plays ? p.play : p.text2, text);
            if (! v.hasNotes[static_cast<std::size_t>(i)])
                dl.text(kList.x + 330, yc, Align::Left, TextStyleId::Caption, p.text3, "empty");
            if (pat == v.editedPattern)
                dl.text(kList.x + kList.w - 16, yc, Align::Right, TextStyleId::Caption, p.accent, "EDIT");
        }

        // The cursor's position.
        float y = kArea.y + 26;
        std::snprintf(text, sizeof text, "POSITION %02d  \xC2\xB7  PATTERN %02d", cur, patternAt(cur));
        dl.text(kInfoX, y, Align::Left, TextStyleId::Title, p.text1, text);
        y += 36;
        std::snprintf(text, sizeof text, "%d rows  \xC2\xB7  LPB %d  \xC2\xB7  %d positions", v.rows[static_cast<std::size_t>(cur)], v.lpb, v.count);
        dl.text(kInfoX, y, Align::Left, TextStyleId::Body, p.text2, text);
        y += 28;
        if (v.liveLoop >= 0)
        {
            std::snprintf(text, sizeof text, "JAM loops pattern %02d live (its STEP again: back to the song).", v.liveLoop);
            dl.text(kInfoX, y, Align::Left, TextStyleId::Caption, p.warn, text);
            y += 24;
        }
        if (v.implicit)
        {
            dl.text(kInfoX, y, Align::Left, TextStyleId::Caption, p.text2, "No song yet: PLAY loops the pattern TRACKER edits.");
            dl.text(kInfoX, y + 20, Align::Left, TextStyleId::Caption, p.text2, "NEW / CLONE / REPEAT start the song from it.");
            y += 44;
        }
        y += 12;
        static constexpr std::string_view kHelp[] = {
            "SELECT push / EDIT: edit this pattern on TRACKER",
            "NEW: a new empty pattern after this one",
            "CLONE: a copy of this pattern, as a new pattern",
            "REPEAT: this pattern again (the same pattern)",
            "DELETE: remove the position (the pattern stays)",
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
            cursor_ = std::clamp(cursor() + e.value, 0, std::max(0, view().count - 1));
            return true;
        }
        if (e.control == sp16::Control::SelectorPush && e.kind == Kind::Press)
        {
            edit();
            return true;
        }
        if (touch::isTouch(e) && e.value == touch::kDown)
        {
            const float x = touch::x(e), y = touch::y(e);
            if (! contains(kList, x, y) || y < kList.y + kHeadH)
                return false;
            const int i = firstShown() + static_cast<int>((y - kList.y - kHeadH) / kRowH);
            if (i < view().count)
            {
                if (i == cursor()) // a tap on the cursor's row: edit it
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
        case kRailEdit: edit(); return true;
        default: return false;
        }
    }
    bool railTapKeepsBodyFocus() const override { return true; } // SELECT stays on the positions after a tap
    void railState(int index, const RailItemSpec&, RailItemState& s) const override
    {
        if (index == kRailDelete)
            s.disabled = view().count <= 1;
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
        case kKnobPos: cursor_ = std::clamp(cur + detents, 0, std::max(0, v.count - 1)); return true;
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
        default: return false;
        }
    }

private:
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

    ScreenHost* host_;
    int cursor_ = 0;
    mutable std::array<std::array<char, 16>, kKnobs> text_ {};
};

std::unique_ptr<Widget> makeArrangerBody(const ScreenSpec&, const BodyArgs& a)
{
    return std::make_unique<ArrangerBody>(a);
}

constexpr RailItemSpec kArrangerRail[] = {{RailItemSpec::Kind::Button, "NEW"},
                                          {RailItemSpec::Kind::Button, "CLONE"},
                                          {RailItemSpec::Kind::Button, "REPEAT"},
                                          {RailItemSpec::Kind::Button, "DELETE"},
                                          {RailItemSpec::Kind::Button, "EDIT"}};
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
                            .strip = {"ARRANGER", {kKnobKeys[0], kKnobKeys[1], kKnobKeys[2], kKnobKeys[3], kKnobKeys[4], ""}, 0}});
}
} // namespace gui::screens
