// ANALOG FILTER — the PROCESSOR sub-page of the ANALOG FILTER SETTING popup (07-ui-design/screens/mixer.md "Popups" row
// 4 PROCESSOR › MODEL / EXTERNAL; AFS-004, AFS-005; v1 ui/screens/mixer/afs/AfsProcessorScreen.cpp). Screen id
// `mixer.afs`, parent MIXER, template Full, context bar menu.
//
// Body, top to bottom (canvas lpx):
//   PROCESSOR   MODEL | EXTERNAL     two buttons, the current one Primary (afs.processor)
//   SLOPE       24 dB | 12 dB        the model's 4-pole output or its 2-pole tap (afs.slope)
//   LOOP        latency readout (afs.latency: "--" not measured, FAILED, or "<n> smp  <ms> ms") and MEASURE, which
//               bumps afs.ping (the engine measures the external loop)
//   hint        one line about AFS SEND / AFS RETURN (OUTPUT CHANNEL MAP, MIX-032)
// Knob strip (tab ANALOG FILTER): DRIVE · LP CUTOFF · RESONANCE · HP CUTOFF | ENV AMOUNT · LFO AMOUNT. The afs.* keys
// are gui/screens/mixer/Afs.h's (no catalogue rows yet).
#include "gui/core/Touch.h"
#include "gui/screens/Screens.h"
#include "gui/screens/mixer/Afs.h"
#include "gui/theme/Draw.h"
#include "gui/widgets/Button.h"

#include <cmath>
#include <cstdio>

namespace gui::screens
{
namespace
{
constexpr RectF kModel {240, 184, 240, 72}, kExternal {496, 184, 240, 72}, kSteep {240, 288, 240, 72},
    kGentle {496, 288, 240, 72}, kMeasure {752, 392, 240, 72};
constexpr float kCaptionX = 48, kLatencyX = 240;

class AfsProcessorPage final : public Widget
{
public:
    explicit AfsProcessorPage(const BodyArgs& a) noexcept : host_(a.host), bounds_(a.bounds) {}
    RectF bounds() const noexcept override { return bounds_; }

    void build(DrawList& dl, const UiContext& ctx) const override
    {
        const auto& p = ctx.palette;
        const bool external = afsValue(host_, "afs.processor") >= 0.5f;
        const bool gentle = afsValue(host_, "afs.slope") >= 0.5f;
        dl.text(kCaptionX, kModel.y + kModel.h / 2, Align::Left, TextStyleId::Label, p.text2, "PROCESSOR");
        Button::draw(dl, ctx, kModel, {"MODEL", external ? ButtonStyle::Plain : ButtonStyle::Primary});
        Button::draw(dl, ctx, kExternal, {"EXTERNAL", external ? ButtonStyle::Primary : ButtonStyle::Plain});
        dl.text(kCaptionX, kSteep.y + kSteep.h / 2, Align::Left, TextStyleId::Label, p.text2, "SLOPE");
        Button::draw(dl, ctx, kSteep, {"24 dB", gentle ? ButtonStyle::Plain : ButtonStyle::Primary, external});
        Button::draw(dl, ctx, kGentle, {"12 dB", gentle ? ButtonStyle::Primary : ButtonStyle::Plain, external});

        dl.text(kCaptionX, kMeasure.y + kMeasure.h / 2, Align::Left, TextStyleId::Label, p.text2, "LOOP");
        formatLatency();
        dl.text(kLatencyX, kMeasure.y + kMeasure.h / 2, Align::Left, TextStyleId::Value, external ? p.text1 : p.text3,
                std::string_view(text_, static_cast<std::size_t>(textLen_)));
        Button::draw(dl, ctx, kMeasure, {"MEASURE", ButtonStyle::Plain, ! external});
        dl.text(kCaptionX, 520, Align::Left, TextStyleId::Body, p.text3,
                "EXTERNAL sends on AFS SEND and returns from AFS RETURN; without them the model runs.");
    }

    bool handle(const hal::ControlEvent& e, UiContext&) override
    {
        if (host_ == nullptr || ! touch::isTouch(e) || e.value != touch::kDown)
            return false;
        const float x = touch::x(e), y = touch::y(e);
        if (contains(kModel, x, y) || contains(kExternal, x, y))
            return set("afs.processor", contains(kExternal, x, y) ? 1.0f : 0.0f);
        const bool external = afsValue(host_, "afs.processor") >= 0.5f;
        if (! external && (contains(kSteep, x, y) || contains(kGentle, x, y)))
            return set("afs.slope", contains(kGentle, x, y) ? 1.0f : 0.0f);
        if (external && contains(kMeasure, x, y)) // any new value is a measurement request
        {
            const auto* ping = afsColumn("afs.ping");
            const float next = afsValue(host_, "afs.ping") + 1.0f;
            return set("afs.ping", next > ping->maxValue ? 0.0f : next);
        }
        return false;
    }

    bool dirty(double) const override
    {
        const float v = afsValue(host_, "afs.latency");
        const bool d = v != shown_;
        shown_ = v;
        return d;
    }

private:
    bool set(std::string_view key, float v)
    {
        if (host_->values().spec(key) == nullptr)
            return false;
        host_->values().set(key, 0, v);
        return true;
    }
    void formatLatency() const
    {
        const long n = std::lround(afsValue(host_, "afs.latency"));
        if (n < 0)
            textLen_ = std::snprintf(text_, sizeof text_, "FAILED");
        else if (n == 0)
            textLen_ = std::snprintf(text_, sizeof text_, "--");
        else
            textLen_ =
                std::snprintf(text_, sizeof text_, "%ld smp  %.1f ms", n, static_cast<double>(n) * 1000.0 / 44100.0);
        if (textLen_ < 0)
            textLen_ = 0;
    }

    ScreenHost* host_ = nullptr;
    RectF bounds_ {};
    mutable char text_[48] {};
    mutable int textLen_ = 0;
    mutable float shown_ = -2.0f;
};

std::unique_ptr<Widget> makeAfsProcessorPage(const ScreenSpec&, const BodyArgs& a)
{
    return std::make_unique<AfsProcessorPage>(a);
}

constexpr StripSpec kAfsStrip {"ANALOG FILTER",
                               {"afs.drive", "afs.lpCutoff", "afs.resonance", "afs.hpCutoff", "afs.envAmount",
                                "afs.lfoAmount"}};
} // namespace

void registerAfs(ScreenRegistry& screens, BodyRegistry& bodies)
{
    bodies.add("AfsProcessorPage", &makeAfsProcessorPage);
    screens.add(ScreenSpec {.id = "mixer.afs",
                            .title = "ANALOG FILTER",
                            .parent = "mixer",
                            .body = BodyTemplate::Full,
                            .contextBar = ContextBarKind::Menu,
                            .rail = {},
                            .bodyComponent = "AfsProcessorPage",
                            .strip = kAfsStrip});
}
} // namespace gui::screens
