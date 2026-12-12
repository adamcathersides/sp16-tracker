// PATTERN COLOUR (fork; Developer 2026-12-12: "select a colour from a colour picker … keep a history of previously
// picked colours"): ARRANGER's colour picker for one pattern (UiState::colourPattern; opened by the COLOUR button in
// ARRANGER's info panel, ArrangerScreen.cpp).
//
// Any colour: a HUE × SATURATION field (touch or drag), a BRIGHTNESS bar beside it, the new colour beside the one the
// pattern had (WAS), and a RECENT row: the last 8 colours picked here, newest first, shared by every project (the
// preference arranger.recentColours, kept by the app). Knobs: HUE · SAT · BRIGHT (SHIFT: fine). SELECT turn = the
// recent colours, SELECT push = OK. Rail: OK (sets it; it goes first in RECENT) · NONE (no colour) · CANCEL (BACK too).
// Command: arr.colour a = pattern, b = 0xRRGGBB / −1, c = 1 (from the picker).
#include "gui/screens/tracker/ArrangerView.h"

#include "deck/boards/sp16/Controls.h"
#include "gui/core/Layout.h"
#include "gui/core/Owners.h"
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
#include <string_view>

namespace gui::screens
{
namespace
{
namespace L = layout;
namespace tk = ::gui::tokens;
using Kind = hal::ControlEvent::Kind;

constexpr RectF kArea {224, L::contentTop, 1040, L::contentH};
constexpr RectF kField {240, L::contentTop + 16, 600, 300};     // hue → right, saturation ↓ (full at the top)
constexpr RectF kBar {864, L::contentTop + 16, 44, 300};        // brightness ↓ (full at the top)
constexpr RectF kNew {936, L::contentTop + 16, 148, 96}, kWas {1100, L::contentTop + 16, 148, 96};
constexpr float kRecentY = L::contentTop + 360, kSwatch = 56, kSwatchGap = 12, kRecentX = 340;
constexpr int kHueCells = 60, kSatCells = 10, kBarCells = 20;
constexpr int kKnobs = core::kKnobs;
constexpr int kKnobHue = 0, kKnobSat = 1, kKnobBright = 2;
constexpr int kRailOk = 0, kRailNone = 1, kRailCancel = 2;
constexpr int kRecent = ArrangerView::kRecentColours;
constexpr std::string_view kKnobKeys[kKnobs] = {"pcol.hue", "pcol.sat", "pcol.bright", "", "", ""};

struct Hsv
{
    float h = 210, s = 70, v = 90; // degrees 0–359, percent 0–100, percent 0–100
};

int toRgb(const Hsv& c)
{
    const float h = std::fmod(std::max(c.h, 0.0f), 360.0f) / 60.0f, s = std::clamp(c.s, 0.0f, 100.0f) / 100.0f,
                v = std::clamp(c.v, 0.0f, 100.0f) / 100.0f;
    const float chroma = v * s, x = chroma * (1.0f - std::fabs(std::fmod(h, 2.0f) - 1.0f)), m = v - chroma;
    float r = 0, g = 0, b = 0;
    switch (static_cast<int>(h))
    {
    case 0: r = chroma, g = x; break;
    case 1: r = x, g = chroma; break;
    case 2: g = chroma, b = x; break;
    case 3: g = x, b = chroma; break;
    case 4: r = x, b = chroma; break;
    default: r = chroma, b = x; break;
    }
    const auto byte = [m](float f) { return std::clamp(static_cast<int>(std::lround((f + m) * 255.0f)), 0, 255); };
    return byte(r) << 16 | byte(g) << 8 | byte(b);
}

Hsv toHsv(int rgb)
{
    const float r = static_cast<float>(rgb >> 16 & 0xFF) / 255.0f, g = static_cast<float>(rgb >> 8 & 0xFF) / 255.0f,
                b = static_cast<float>(rgb & 0xFF) / 255.0f;
    const float mx = std::max({r, g, b}), mn = std::min({r, g, b}), d = mx - mn;
    Hsv c;
    c.v = mx * 100.0f;
    c.s = mx > 0 ? d / mx * 100.0f : 0.0f;
    if (d <= 0)
        c.h = 0;
    else if (mx == r)
        c.h = 60.0f * std::fmod((g - b) / d + 6.0f, 6.0f);
    else if (mx == g)
        c.h = 60.0f * ((b - r) / d + 2.0f);
    else
        c.h = 60.0f * ((r - g) / d + 4.0f);
    return c;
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
const ColumnSpec kSpecs[3] = {makeColumn("HUE", 0, 359), makeColumn("SAT", 0, 100), makeColumn("BRIGHT", 0, 100)};

class PatternColourBody final : public Widget, public StripOwner, public RailOwner
{
public:
    explicit PatternColourBody(const BodyArgs& a) noexcept : host_(a.host)
    {
        if (host_ == nullptr)
            return;
        pattern_ = host_->state().colourPattern;
        was_ = host_->state().colourStart;
        if (was_ >= 0)
            hsv_ = toHsv(was_);
        else if (view().recentCount > 0)
            hsv_ = toHsv(view().recent[0]);
    }

    RectF bounds() const noexcept override { return kArea; }

    const ArrangerView& view() const
    {
        static const ArrangerView kEmpty {};
        const auto* v = host_ != nullptr ? host_->viewAs<ArrangerView>("arranger") : nullptr;
        return v != nullptr ? *v : kEmpty;
    }
    int rgb() const { return toRgb(hsv_); }

    void build(DrawList& dl, const UiContext& ctx) const override
    {
        const auto& p = ctx.palette;
        dl.fill(kArea, p.surface1, tk::radiusM);

        // HUE × SATURATION at the current brightness.
        const float cw = kField.w / kHueCells, ch = kField.h / kSatCells;
        for (int sRow = 0; sRow < kSatCells; ++sRow)
            for (int hCol = 0; hCol < kHueCells; ++hCol)
            {
                const Hsv c {(static_cast<float>(hCol) + 0.5f) * 360.0f / kHueCells,
                             100.0f - static_cast<float>(sRow) * 100.0f / (kSatCells - 1), hsv_.v};
                dl.fill({kField.x + static_cast<float>(hCol) * cw, kField.y + static_cast<float>(sRow) * ch, cw + 0.5f, ch + 0.5f},
                        theme::patternColour(toRgb(c)));
            }
        dl.stroke(kField, p.border, 1);
        const float mx = kField.x + hsv_.h / 360.0f * kField.w, my = kField.y + (100.0f - hsv_.s) / 100.0f * kField.h;
        dl.stroke({mx - 9, my - 9, 18, 18}, 0xFF000000u, 3, 9);
        dl.stroke({mx - 8, my - 8, 16, 16}, 0xFFFFFFFFu, 2, 8);

        // BRIGHTNESS for this hue and saturation.
        const float bh = kBar.h / kBarCells;
        for (int k = 0; k < kBarCells; ++k)
            dl.fill({kBar.x, kBar.y + static_cast<float>(k) * bh, kBar.w, bh + 0.5f},
                    theme::patternColour(toRgb({hsv_.h, hsv_.s, 100.0f - static_cast<float>(k) * 100.0f / (kBarCells - 1)})));
        dl.stroke(kBar, p.border, 1);
        const float by = kBar.y + (100.0f - hsv_.v) / 100.0f * kBar.h;
        dl.fill({kBar.x - 6, by - 2, kBar.w + 12, 4}, 0xFFFFFFFFu, 2);
        dl.stroke({kBar.x - 6, by - 3, kBar.w + 12, 6}, 0xFF000000u, 1, 3);
        dl.text(kBar.x + kBar.w / 2, kBar.y + kBar.h + 14, Align::Centre, TextStyleId::Caption, p.text3, "BRIGHT");
        dl.text(kField.x, kField.y + kField.h + 14, Align::Left, TextStyleId::Caption, p.text3, "HUE \xE2\x86\x92   SATURATION \xE2\x86\x93");

        // NEW beside WAS.
        char text[48];
        swatch(dl, p, kNew, rgb(), "NEW");
        swatch(dl, p, kWas, was_, "WAS");
        std::snprintf(text, sizeof text, "#%06X", static_cast<unsigned>(rgb()));
        dl.text(kNew.x, kNew.y + kNew.h + 40, Align::Left, TextStyleId::Title, p.text1, text);
        std::snprintf(text, sizeof text, "H %d\xC2\xB0  \xC2\xB7  S %d  \xC2\xB7  B %d", static_cast<int>(std::lround(hsv_.h)) % 360,
                      static_cast<int>(std::lround(hsv_.s)), static_cast<int>(std::lround(hsv_.v)));
        dl.text(kNew.x, kNew.y + kNew.h + 72, Align::Left, TextStyleId::Body, p.text2, text);
        std::snprintf(text, sizeof text, "PATTERN %02d", pattern_);
        dl.text(kNew.x, kNew.y + kNew.h + 104, Align::Left, TextStyleId::Body, p.text2, text);

        // RECENT: the colours picked last (newest first).
        const auto& v = view();
        dl.text(kField.x, kRecentY + kSwatch / 2, Align::Left, TextStyleId::Caption, p.text3, "RECENT");
        for (int k = 0; k < kRecent; ++k)
        {
            const RectF r = recentRect(k);
            if (k < v.recentCount)
                dl.fill(r, theme::patternColour(v.recent[static_cast<std::size_t>(k)]), tk::radiusS);
            else
                dl.stroke(r, p.border, 1, tk::radiusS);
            if (k == recent_ && k < v.recentCount)
                draw::focusRing(dl, p, r, tk::radiusS);
        }
        if (v.recentCount == 0)
            dl.text(kRecentX + 8, kRecentY + kSwatch + 18, Align::Left, TextStyleId::Caption, p.text3,
                    "Colours you pick with OK appear here.");
        dl.text(kField.x, kArea.y + kArea.h - 20, Align::Left, TextStyleId::Caption, p.text3,
                "Touch the field and the bar  \xC2\xB7  knobs HUE / SAT / BRIGHT  \xC2\xB7  SELECT turn = recent, push = OK");
    }

    bool handle(const hal::ControlEvent& e, UiContext&) override
    {
        if (host_ == nullptr)
            return false;
        if (e.control == sp16::Control::Selector && e.kind == Kind::Turn)
        {
            const int n = view().recentCount;
            if (n > 0)
            {
                recent_ = recent_ < 0 ? (e.value > 0 ? 0 : n - 1) : std::clamp(recent_ + e.value, 0, n - 1);
                hsv_ = toHsv(view().recent[static_cast<std::size_t>(recent_)]);
            }
            return true;
        }
        if (e.control == sp16::Control::SelectorPush && e.kind == Kind::Press)
        {
            ok();
            return true;
        }
        if (! touch::isTouch(e) || e.value == touch::kUp)
            return false;
        const float x = touch::x(e), y = touch::y(e);
        if (e.value == touch::kDown)
            drag_ = contains(kField, x, y) ? Drag::Field : contains(grow(kBar, 12), x, y) ? Drag::Bar : Drag::None;
        switch (drag_)
        {
        case Drag::Field:
            hsv_.h = std::clamp((x - kField.x) / kField.w, 0.0f, 0.9999f) * 360.0f;
            hsv_.s = 100.0f - std::clamp((y - kField.y) / kField.h, 0.0f, 1.0f) * 100.0f;
            recent_ = -1;
            return true;
        case Drag::Bar:
            hsv_.v = 100.0f - std::clamp((y - kBar.y) / kBar.h, 0.0f, 1.0f) * 100.0f;
            recent_ = -1;
            return true;
        case Drag::None: break;
        }
        if (e.value == touch::kDown)
            for (int k = 0; k < view().recentCount; ++k)
                if (contains(recentRect(k), x, y))
                {
                    recent_ = k;
                    hsv_ = toHsv(view().recent[static_cast<std::size_t>(k)]);
                    return true;
                }
        return contains(kArea, x, y);
    }

    // --- rail ---
    bool railActivate(int index, const RailItemSpec&, float, float) override
    {
        switch (index)
        {
        case kRailOk: ok(); return true;
        case kRailNone:
            host_->command({"arr.colour", pattern_, -1, 0});
            host_->back();
            return true;
        case kRailCancel: host_->back(); return true;
        default: return false;
        }
    }
    bool railTapKeepsBodyFocus() const override { return true; }

    // --- knobs ---
    const ColumnSpec* stripSpec(std::string_view key) const override
    {
        for (int k = 0; k < 3; ++k)
            if (key == kKnobKeys[k])
                return &kSpecs[k];
        return nullptr;
    }
    void stripColumn(int column, ParamColumnModel& c) const override
    {
        if (column < 0 || column >= 3)
        {
            c.disabled = true;
            return;
        }
        const float value = column == kKnobHue ? hsv_.h : column == kKnobSat ? hsv_.s : hsv_.v;
        c.value = value;
        auto& text = text_[static_cast<std::size_t>(column)];
        const int len = std::snprintf(text.data(), text.size(), column == kKnobHue ? "%d\xC2\xB0" : "%d",
                                      static_cast<int>(std::lround(value)) % (column == kKnobHue ? 360 : 101));
        c.valueText = std::string_view(text.data(), static_cast<std::size_t>(std::clamp(len, 0, static_cast<int>(text.size()) - 1)));
    }
    long long stripSteps(int, const ColumnSpec&, bool) const override { return 0; } // relative: one per detent
    bool stripTurn(int column, const ColumnSpec&, int detents, bool fine) override
    {
        const float d = static_cast<float>(detents);
        switch (column)
        {
        case kKnobHue: hsv_.h = std::fmod(hsv_.h + d * (fine ? 1.0f : 5.0f) + 3600.0f, 360.0f); break;
        case kKnobSat: hsv_.s = std::clamp(hsv_.s + d * (fine ? 1.0f : 4.0f), 0.0f, 100.0f); break;
        case kKnobBright: hsv_.v = std::clamp(hsv_.v + d * (fine ? 1.0f : 4.0f), 0.0f, 100.0f); break;
        default: return false;
        }
        recent_ = -1;
        return true;
    }

private:
    enum class Drag : std::uint8_t { None, Field, Bar };

    static RectF recentRect(int k)
    {
        return {kRecentX + static_cast<float>(k) * (kSwatch + kSwatchGap), kRecentY, kSwatch, kSwatch};
    }
    static RectF grow(RectF r, float by) { return {r.x - by, r.y, r.w + 2 * by, r.h}; }
    static void swatch(DrawList& dl, const tk::Palette& p, RectF r, int rgb, std::string_view label)
    {
        if (rgb >= 0)
            dl.fill(r, theme::patternColour(rgb), tk::radiusS);
        else
        {
            dl.stroke(r, p.border, 1, tk::radiusS);
            dl.text(r.x + r.w / 2, r.y + r.h / 2, Align::Centre, TextStyleId::Body, p.text3, "NONE");
        }
        dl.text(r.x, r.y + r.h + 14, Align::Left, TextStyleId::Caption, p.text3, label);
    }
    void ok()
    {
        host_->command({"arr.colour", pattern_, rgb(), 1});
        host_->back();
    }

    ScreenHost* host_;
    int pattern_ = 0, was_ = -1;
    Hsv hsv_ {};
    int recent_ = -1; // the RECENT colour SELECT is on (−1 = a colour of its own)
    Drag drag_ = Drag::None;
    mutable std::array<std::array<char, 16>, 3> text_ {};
};

std::unique_ptr<Widget> makePatternColourBody(const ScreenSpec&, const BodyArgs& a)
{
    return std::make_unique<PatternColourBody>(a);
}

constexpr RailItemSpec kRail[] = {{RailItemSpec::Kind::Button, "OK"},
                                  {RailItemSpec::Kind::Button, "NONE"},
                                  {RailItemSpec::Kind::Button, "CANCEL"}};
} // namespace

void registerPatternColour(ScreenRegistry& screens, BodyRegistry& bodies)
{
    bodies.add("PatternColour", &makePatternColourBody);
    screens.add(ScreenSpec {.id = "track.patternColour",
                            .title = "PATTERN COLOUR",
                            .parent = "track.arranger",
                            .body = BodyTemplate::RailContent,
                            .contextBar = ContextBarKind::Menu,
                            .rail = kRail,
                            .bodyComponent = "PatternColour",
                            .strip = {"COLOUR", {kKnobKeys[0], kKnobKeys[1], kKnobKeys[2], kKnobKeys[3], kKnobKeys[4], kKnobKeys[5]}, 0}});
}
} // namespace gui::screens
