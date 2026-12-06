// INSTRUMENT (fork: DESIGN.md §3.1, §6a; Renoise's instrument with its phrases). Opened from the TRACKER with
// SHIFT + STEP 13. Left: the instruments 00–7F (name, sample state, phrases). Right: the chosen one — its sample and
// its phrases, which one its notes play. The chosen instrument is the TRACKER's current one (new notes get it).
//
// SELECT turn = instrument; SELECT push = the next step for it: an empty slot takes the selected track's sample
// (FROM TRACK), an instrument without phrases gets one (NEW PHRASE), else its playing phrase opens (EDIT PHRASE).
// Rail: FROM TRACK · NEW PHRASE · EDIT PHRASE · PHRASES (on / off). Knobs: INSTRUMENT · PHRASE (OFF, 01 …).
// Data: the "tracker" view (TrackerView.h: names, states, phrase counts, playing phrases); commands trk.*.
#include "gui/screens/tracker/TrackerView.h"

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
constexpr RectF kList {224, L::contentTop, 440, L::contentH};
constexpr float kHeadH = 28, kRowH = 24, kInfoX = 696;
constexpr int kKnobs = core::kKnobs;
constexpr std::size_t kTextChars = 40;
constexpr int kInstruments = TrackerView::kInstruments;
constexpr int kKnobInstrument = 0, kKnobPhrase = 1;
constexpr std::string_view kKnobKeys[kKnobs] = {"ins.instrument", "ins.phrase", "", "", "", ""};
constexpr int kRailFromTrack = 0, kRailNewPhrase = 1, kRailEditPhrase = 2, kRailPhrases = 3;
constexpr std::string_view kStates[4] = {"", "loading", "", "missing"};

ColumnSpec makeColumn(std::string_view label, float lo, float hi)
{
    ColumnSpec c;
    c.label = label;
    c.kind = ColumnSpec::Kind::Integer;
    c.minValue = lo;
    c.maxValue = hi;
    return c;
}
const ColumnSpec kSpecs[2] = {makeColumn("INSTRUMENT", 0, 127), makeColumn("PHRASE", -1, 15)};

class InstrumentBody final : public Widget, public StripOwner, public RailOwner
{
public:
    explicit InstrumentBody(const BodyArgs& a) noexcept : host_(a.host)
    {
        if (host_ != nullptr)
            cursor_ = std::clamp(setting("tracker.currentInstrument", 0), 0, kInstruments - 1);
    }

    RectF bounds() const noexcept override { return kArea; }

    const TrackerView& view() const
    {
        static const TrackerView kEmpty {};
        const auto* v = host_ != nullptr ? host_->viewAs<TrackerView>("tracker") : nullptr;
        return v != nullptr ? *v : kEmpty;
    }
    bool used(int i) const { return view().instrumentNames[static_cast<std::size_t>(i)][0] != 0; }
    int phrases(int i) const { return view().instrumentPhrases[static_cast<std::size_t>(i)]; }
    int playing(int i) const { return view().instrumentPlaying[static_cast<std::size_t>(i)]; }

    void build(DrawList& dl, const UiContext& ctx) const override
    {
        const auto& p = ctx.palette;
        const auto& v = view();
        dl.fill(kArea, p.surface1, tk::radiusM);
        // The list: every used slot and the first empty ones up to the cursor (+1), at least 16 rows.
        const int rows = std::min(kInstruments, std::max({16, v.instrumentCount + 1, cursor_ + 1}));
        const int shown = static_cast<int>((kList.h - kHeadH - 4) / kRowH);
        const int first = std::clamp(cursor_ - shown / 2, 0, std::max(0, rows - shown));
        dl.text(kList.x + 12, kList.y + kHeadH / 2, Align::Left, TextStyleId::Caption, p.text3, "INS  NAME                   PHRASES");
        dl.fill({kList.x + 4, kList.y + kHeadH - 1, kList.w - 8, 1}, p.border);
        char text[kTextChars * 2];
        for (int i = first; i < std::min(rows, first + shown); ++i)
        {
            const float y = kList.y + kHeadH + static_cast<float>(i - first) * kRowH, yc = y + kRowH / 2;
            if (i == cursor_)
                dl.fill({kList.x + 4, y, kList.w - 8, kRowH}, p.accentWeak, tk::radiusXs);
            std::snprintf(text, sizeof text, "%02X", static_cast<unsigned>(i));
            dl.text(kList.x + 12, yc, Align::Left, TextStyleId::Body, i == cursor_ ? p.accent : p.text2, text);
            if (! used(i))
            {
                dl.text(kList.x + 52, yc, Align::Left, TextStyleId::Body, p.text3, "-- empty --");
                continue;
            }
            const auto st = v.instrumentState[static_cast<std::size_t>(i)];
            std::snprintf(text, sizeof text, "%.18s%s%.*s", v.instrumentNames[static_cast<std::size_t>(i)].data(),
                          st == 1 || st == 3 ? "  " : "", static_cast<int>(kStates[st & 3].size()), kStates[st & 3].data());
            dl.text(kList.x + 52, yc, Align::Left, TextStyleId::Body, st == 3 ? p.warn : p.text1, text);
            if (phrases(i) > 0)
            {
                if (playing(i) >= 0)
                    std::snprintf(text, sizeof text, "%d  > %02d", phrases(i), playing(i) + 1);
                else
                    std::snprintf(text, sizeof text, "%d  off", phrases(i));
                dl.text(kList.x + kList.w - 16, yc, Align::Right, TextStyleId::Body, playing(i) >= 0 ? p.play : p.text3, text);
            }
        }

        // The chosen instrument.
        float y = kArea.y + 26;
        std::snprintf(text, sizeof text, "INSTRUMENT %02X", static_cast<unsigned>(cursor_));
        dl.text(kInfoX, y, Align::Left, TextStyleId::Title, p.text1, text);
        y += 40;
        if (! used(cursor_))
        {
            dl.text(kInfoX, y, Align::Left, TextStyleId::Body, p.text2, "Empty.");
            dl.text(kInfoX, y + 30, Align::Left, TextStyleId::Caption, p.text2,
                    "Push SELECT (or FROM TRACK): the sample of the selected track");
            std::snprintf(text, sizeof text, "(track %02d) becomes this instrument.", host_ != nullptr ? host_->state().selectedTrack : 1);
            dl.text(kInfoX, y + 50, Align::Left, TextStyleId::Caption, p.text2, text);
            dl.text(kInfoX, y + 80, Align::Left, TextStyleId::Caption, p.text3,
                    "Load a sample onto that track first with BROWSE (Ctrl+2 on a computer).");
            return;
        }
        std::snprintf(text, sizeof text, "SAMPLE  %s", v.instrumentNames[static_cast<std::size_t>(cursor_)].data());
        dl.text(kInfoX, y, Align::Left, TextStyleId::Body, p.text1, text);
        y += 44;
        dl.text(kInfoX, y, Align::Left, TextStyleId::BodyStrong, p.text1, "PHRASES");
        y += 30;
        const int n = phrases(cursor_);
        if (n == 0)
        {
            dl.text(kInfoX, y, Align::Left, TextStyleId::Body, p.text2, "None yet: notes play the sample once.");
            dl.text(kInfoX, y + 30, Align::Left, TextStyleId::Caption, p.text2,
                    "Push SELECT (or NEW PHRASE) to make one: a small looping line its notes play,");
            dl.text(kInfoX, y + 50, Align::Left, TextStyleId::Caption, p.text2, "transposed by the note that triggers it.");
            return;
        }
        for (int k = 0; k < n; ++k)
        {
            const bool plays = playing(cursor_) == k;
            std::snprintf(text, sizeof text, "%s %02d%s", plays ? ">" : " ", k + 1, plays ? "   plays" : "");
            dl.text(kInfoX, y, Align::Left, TextStyleId::Body, plays ? p.play : p.text2, text);
            y += 26;
        }
        dl.text(kInfoX, y + 10, Align::Left, TextStyleId::Caption, p.text3,
                playing(cursor_) >= 0 ? "Push SELECT to edit the playing phrase. PHRASE knob: which one plays (or OFF)."
                                      : "Phrases are OFF: notes play the sample once. PHRASE knob or PHRASES turns one on.");
    }

    bool handle(const hal::ControlEvent& e, UiContext&) override
    {
        if (host_ == nullptr)
            return false;
        if (e.control == sp16::Control::Selector && e.kind == Kind::Turn)
        {
            choose(cursor_ + e.value);
            return true;
        }
        if (e.control == sp16::Control::SelectorPush && e.kind == Kind::Press)
        {
            nextStep();
            return true;
        }
        if (touch::isTouch(e) && e.value == touch::kDown)
        {
            const float x = touch::x(e), y = touch::y(e);
            if (! contains(kList, x, y) || y < kList.y + kHeadH)
                return false;
            const int rows = std::min(kInstruments, std::max({16, view().instrumentCount + 1, cursor_ + 1}));
            const int shown = static_cast<int>((kList.h - kHeadH - 4) / kRowH);
            const int first = std::clamp(cursor_ - shown / 2, 0, std::max(0, rows - shown));
            choose(first + static_cast<int>((y - kList.y - kHeadH) / kRowH));
            return true;
        }
        return false;
    }

    // --- rail ---
    bool railActivate(int index, const RailItemSpec&, float, float) override
    {
        switch (index)
        {
        case kRailFromTrack: fromTrack(); return true;
        case kRailNewPhrase: newPhrase(); return true;
        case kRailEditPhrase: editPhrase(); return true;
        case kRailPhrases:
            if (used(cursor_) && phrases(cursor_) > 0)
                host_->command({"trk.phraseSelect", cursor_, playing(cursor_) >= 0 ? -1 : 0, 0});
            return true;
        default: return false;
        }
    }
    void railState(int index, const RailItemSpec&, RailItemState& s) const override
    {
        const bool u = used(cursor_);
        switch (index)
        {
        case kRailFromTrack: s.disabled = false; break;
        case kRailNewPhrase: s.disabled = ! u || phrases(cursor_) >= TrackerView::kPhrasesPerInstrument; break;
        case kRailEditPhrase: s.disabled = ! u || phrases(cursor_) == 0; break;
        case kRailPhrases:
            s.disabled = ! u || phrases(cursor_) == 0;
            s.on = u && playing(cursor_) >= 0;
            break;
        default: break;
        }
    }

    // --- knobs ---
    const ColumnSpec* stripSpec(std::string_view key) const override
    {
        if (key == kKnobKeys[kKnobInstrument])
            return &kSpecs[0];
        if (key == kKnobKeys[kKnobPhrase])
            return &kSpecs[1];
        return nullptr;
    }
    void stripColumn(int column, ParamColumnModel& c) const override
    {
        auto& text = text_[static_cast<std::size_t>(column & 1)];
        int len = 0;
        if (column == kKnobInstrument)
            len = std::snprintf(text.data(), text.size(), "%02X", static_cast<unsigned>(cursor_));
        else if (column == kKnobPhrase)
        {
            c.disabled = ! used(cursor_) || phrases(cursor_) == 0;
            len = playing(cursor_) >= 0 ? std::snprintf(text.data(), text.size(), "%02d", playing(cursor_) + 1)
                                        : std::snprintf(text.data(), text.size(), "OFF");
        }
        else
            return;
        c.valueText = std::string_view(text.data(), static_cast<std::size_t>(std::clamp(len, 0, 15)));
    }
    long long stripSteps(int, const ColumnSpec&, bool) const override { return 0; }
    bool stripTurn(int column, const ColumnSpec&, int detents, bool) override
    {
        if (column == kKnobInstrument)
        {
            choose(cursor_ + detents);
            return true;
        }
        if (column == kKnobPhrase && used(cursor_) && phrases(cursor_) > 0)
        {
            host_->command({"trk.phraseSelect", cursor_, std::clamp(playing(cursor_) + detents, -1, phrases(cursor_) - 1), 0});
            return true;
        }
        return false;
    }

private:
    void choose(int i)
    {
        cursor_ = std::clamp(i, 0, kInstruments - 1);
        if (host_ != nullptr && host_->values().spec("tracker.currentInstrument") != nullptr)
            host_->values().set("tracker.currentInstrument", 0, static_cast<float>(cursor_)); // the TRACKER's current
    }
    void nextStep()
    {
        if (! used(cursor_))
            fromTrack();
        else if (phrases(cursor_) == 0)
            newPhrase();
        else
            editPhrase();
    }
    void fromTrack()
    {
        const int track = std::clamp(host_->state().selectedTrack - 1, 0, core::kTracks - 1);
        if (! host_->command({"trk.instFromTrack", cursor_, track, 0}))
        {
            char text[kTextChars * 2];
            std::snprintf(text, sizeof text, "Track %02d has no sample: load one with BROWSE first", track + 1);
            host_->showToast(text);
            return;
        }
        choose(cursor_);
    }
    void newPhrase()
    {
        if (! used(cursor_))
            return;
        if (host_->command({"trk.phraseNew", cursor_, 0, 0}))
            host_->open("track.phrase");
    }
    void editPhrase()
    {
        if (! used(cursor_) || phrases(cursor_) == 0)
            return;
        host_->command({"trk.phraseFocus", cursor_, std::max(0, playing(cursor_)), 0});
        host_->open("track.phrase");
    }
    int setting(std::string_view key, int fallback) const
    {
        if (host_ == nullptr || host_->values().spec(key) == nullptr)
            return fallback;
        return static_cast<int>(std::lround(host_->values().get(key, 0)));
    }

    ScreenHost* host_;
    int cursor_ = 0;
    mutable std::array<std::array<char, 16>, 2> text_ {};
};

std::unique_ptr<Widget> makeInstrumentBody(const ScreenSpec&, const BodyArgs& a)
{
    return std::make_unique<InstrumentBody>(a);
}

constexpr RailItemSpec kInstrumentRail[] = {{RailItemSpec::Kind::Button, "FROM TRACK"},
                                            {RailItemSpec::Kind::Button, "NEW PHRASE"},
                                            {RailItemSpec::Kind::Button, "EDIT PHRASE"},
                                            {RailItemSpec::Kind::Toggle, "PHRASES"}};
} // namespace

void registerInstrument(ScreenRegistry& screens, BodyRegistry& bodies)
{
    bodies.add("Instrument", &makeInstrumentBody);
    screens.add(ScreenSpec {.id = "track.instrument",
                            .title = "INSTRUMENT",
                            .parent = "track.tracker",
                            .body = BodyTemplate::RailContent,
                            .contextBar = ContextBarKind::TrackContext,
                            .rail = kInstrumentRail,
                            .bodyComponent = "Instrument",
                            .strip = {"INSTRUMENT", {"ins.instrument", "ins.phrase", "", "", "", ""}, 0}});
}
} // namespace gui::screens
