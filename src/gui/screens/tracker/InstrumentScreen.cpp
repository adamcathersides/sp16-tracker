// INSTRUMENT (fork: DESIGN-v2.md; an instrument with its phrases). Opened from the TRACKER with
// SHIFT + STEP 13. Left: the instruments 00–7F (name, sample state, phrases). Right: the chosen one — its sample and
// its phrases, which one its notes play. The chosen instrument is the TRACKER's current one (new notes get it).
//
// SELECT turn = instrument; SELECT push = the next step for it: an empty slot takes the selected track's sample
// (LOAD: BROWSE into the slot), an instrument without phrases gets one (NEW PHRASE), else its playing phrase opens (EDIT PHRASE).
// Rail: LOAD (BROWSE into the slot: new or replace) · PHRASE (new, else edit) · PLAYBACK · AMP ENV (freesp16's pages on this instrument, P1) · KNOBS (the knob page: SAMPLE › ENVELOPE › SLICES). SAMPLE:
// INSTRUMENT · PHRASE (OFF, 01 …) · START · END · LOOP (OFF, then the loop start) · PITCH (semitones; SHIFT: cents) —
// tracker-first M2: how the instrument's sample plays (START / END / LOOP: 1/128 of the sample per detent, SHIFT
// 1/4096; they need the sample loaded). ENVELOPE page (M2.2): INSTRUMENT · VOLUME · ENV (OFF = bypassed, P1;
// ON = its own) · ATTACK · HOLD · RELEASE. SLICES page (M2.3): INSTRUMENT · SLICES (OFF, else SLICED notes on freesp16's slice grid of the sample (SET SLICE moves points);
// C-4 plays slice 1, C#4 slice 2 …).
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
constexpr std::size_t kNumChars = 16; // a knob's / a percentage's text
constexpr int kInstruments = 16 * 4; // 01–64 on screen (STEP × BAR), as TRACKER
constexpr int kKnobInstrument = 0, kKnobPhrase = 1, kKnobStart = 2, kKnobEnd = 3, kKnobLoop = 4, kKnobPitch = 5;
constexpr int kKnobVolume = 1, kKnobEnv = 2, kKnobAttack = 3, kKnobHold = 4, kKnobRelease = 5; // ENVELOPE page
constexpr std::string_view kKnobKeys[kKnobs] = {"ins.instrument", "ins.phrase", "ins.start", "ins.end", "ins.loop", "ins.pitch"};
constexpr std::string_view kEnvKeys[kKnobs] = {"ins.instrument", "ins.volume", "ins.env", "ins.attack", "ins.hold", "ins.release"};
constexpr StripSpec kEnvStrip {"ENVELOPE", {kEnvKeys[0], kEnvKeys[1], kEnvKeys[2], kEnvKeys[3], kEnvKeys[4], kEnvKeys[5]}, 0};
constexpr std::string_view kSliceKey = "ins.slices";
constexpr StripSpec kSliceStrip {"SLICES", {kEnvKeys[0], kSliceKey, "", "", "", ""}, 0};
constexpr int kPages = 3;
constexpr std::string_view kPageNames[kPages] = {"SAMPLE", "ENVELOPE", "SLICES"};
// P1 one pool: PLAYBACK (waveform, region, loop, reverse, pitch, stretch → SET SLICE) and AMP ENV are freesp16's own
// pages, editing this instrument (app ModelParamSource / Shared::soundInstrument).
constexpr int kRailLoad = 0, kRailPhrase = 1, kRailPlayback = 2, kRailAmpEnv = 3, kRailKnobs = 4;
// trk.insParam fields (domain::InstrumentField).
constexpr int kFieldStart = 0, kFieldEnd = 1, kFieldLoopStart = 2, kFieldLoop = 3, kFieldTranspose = 5, // 4: REVERSE (rail)
              kFieldFine = 6, kFieldVolume = 7, kFieldEnvelope = 8, kFieldAttack = 9, kFieldHold = 10, kFieldRelease = 11,
              kFieldSlices = 12, kFieldOutputTrack = 13;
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
const ColumnSpec kSpecs[2][kKnobs] = {{makeColumn("INSTRUMENT", 0, 63), makeColumn("PHRASE", -1, 15),
                                      makeColumn("START", 0, 100), makeColumn("END", 0, 100), makeColumn("LOOP", -1, 100),
                                      makeColumn("PITCH", -48, 48)},
                                     {makeColumn("INSTRUMENT", 0, 63), makeColumn("VOLUME", 0, 127),
                                      makeColumn("ENV", 0, 1), makeColumn("ATTACK", 0, 127), makeColumn("HOLD", 0, 128),
                                      makeColumn("RELEASE", 0, 128)}};
const ColumnSpec kSliceSpec = makeColumn("SLICES", 0, 64);
const ColumnSpec kOutTrackSpec = makeColumn("OUT TRK", 1, 16); // M3: a PLUGIN instrument's OUTPUT TRACK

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
    bool plugin(int i) const // M3: a PLUGIN instrument (OUT TRK on knob 3, SELECT push: its parameters)
    {
        return used(i) && view().instrumentKind[static_cast<std::size_t>(i)] == TrackerView::InstrumentKind::Plugin;
    }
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
            std::snprintf(text, sizeof text, "%02d", i + 1);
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
        std::snprintf(text, sizeof text, "INSTRUMENT %02d", cursor_ + 1);
        dl.text(kInfoX, y, Align::Left, TextStyleId::Title, p.text1, text);
        y += 40;
        if (! used(cursor_))
        {
            dl.text(kInfoX, y, Align::Left, TextStyleId::Body, p.text2, "Empty.");
            dl.text(kInfoX, y + 30, Align::Left, TextStyleId::Caption, p.text2,
                    "Push SELECT (or LOAD): pick a sample to load here");
            std::snprintf(text, sizeof text, "(track %02d) becomes this instrument.", host_ != nullptr ? host_->state().selectedTrack : 1);
            dl.text(kInfoX, y + 50, Align::Left, TextStyleId::Caption, p.text2, text);
            dl.text(kInfoX, y + 80, Align::Left, TextStyleId::Caption, p.text3,
                    "Load a sample onto that track first with BROWSE (Ctrl+2 on a computer).");
            return;
        }
        if (plugin(cursor_))
        {
            const auto st = v.instrumentState[static_cast<std::size_t>(cursor_)];
            std::snprintf(text, sizeof text, "PLUGIN  %s%s", v.instrumentNames[static_cast<std::size_t>(cursor_)].data(),
                          st == 3 ? "   (not installed or did not start)" : st == 1 ? "   (loading)" : "");
            dl.text(kInfoX, y, Align::Left, TextStyleId::Body, st == 3 ? p.rec : p.text1, text);
            y += 30;
            std::snprintf(text, sizeof text, "OUTPUT TRACK %02d", play(cursor_).outputTrack + 1);
            dl.text(kInfoX, y, Align::Left, TextStyleId::Body, p.text1, text);
            y += 26;
            dl.text(kInfoX, y, Align::Left, TextStyleId::Caption, p.text2,
                    "Its sound goes through that track's mixer strip and FX, whichever track plays it.");
            y += 22;
            std::snprintf(text, sizeof text, "Any track plays it: a note with INS %02d (STEP picks it for the pads).", cursor_ + 1);
            dl.text(kInfoX, y, Align::Left, TextStyleId::Caption, p.text2, text);
            y += 30;
            if (phrases(cursor_) > 0)
                std::snprintf(text, sizeof text, "PHRASES %d  (%s): a note plays every column of the phrase as a chord.", phrases(cursor_),
                              playing(cursor_) >= 0 ? "one plays" : "off");
            else
                std::snprintf(text, sizeof text, "PHRASES none: the PHRASE rail makes one (chords, arpeggios).");
            dl.text(kInfoX, y, Align::Left, TextStyleId::Caption, p.text2, text);
            y += 30;
            dl.text(kInfoX, y, Align::Left, TextStyleId::Caption, p.text3,
                    "Push SELECT: its parameters.   OUT TRK knob: the output track.   LOAD: replace it.");
            return;
        }
        std::snprintf(text, sizeof text, "SAMPLE  %s", v.instrumentNames[static_cast<std::size_t>(cursor_)].data());
        dl.text(kInfoX, y, Align::Left, TextStyleId::Body, p.text1, text);
        y += 30;
        {
            const auto& pl = play(cursor_);
            char a[kNumChars], b[kNumChars], c[kNumChars];
            if (pl.frames > 0)
                std::snprintf(text, sizeof text, "PLAY  %s - %s   LOOP %s%s", percent(a, pl.start, pl.frames),
                              percent(b, pl.end, pl.frames), pl.loop ? percent(c, pl.loopStart, pl.frames) : "OFF",
                              pl.reverse ? "   REVERSE" : "");
            else
                std::snprintf(text, sizeof text, "PLAY  (sample not loaded)   LOOP %s%s", pl.loop ? "ON" : "OFF",
                              pl.reverse ? "   REVERSE" : "");
            dl.text(kInfoX, y, Align::Left, TextStyleId::Body, p.text2, text);
            y += 26;
            std::snprintf(text, sizeof text, "PITCH %+d st %+d ct   VOLUME %d", pl.transpose, pl.fine, pl.volume);
            dl.text(kInfoX, y, Align::Left, TextStyleId::Body, p.text2, text);
            y += 26;
            auto idx = [](char (&out)[kNumChars], int index) -> const char* {
                if (index >= 128)
                    std::snprintf(out, sizeof out, "INF");
                else
                    std::snprintf(out, sizeof out, "%d", index);
                return out;
            };
            if (pl.envelope)
                std::snprintf(text, sizeof text, "ENV  ATTACK %s  HOLD %s  RELEASE %s", idx(a, pl.attack), idx(b, pl.hold),
                              idx(c, pl.release));
            else
                std::snprintf(text, sizeof text, "ENV  OFF (bypassed: the sample plays at full level)");
            dl.text(kInfoX, y, Align::Left, TextStyleId::Body, p.text2, text);
            y += 26;
            if (pl.slices >= 2)
                std::snprintf(text, sizeof text, "SLICES %d  (C-4 plays slice 1, C#4 slice 2 ...)", pl.slices);
            else
                std::snprintf(text, sizeof text, "SLICES off  (notes play the sample, pitched)");
            dl.text(kInfoX, y, Align::Left, TextStyleId::Body, p.text2, text);
        }
        y += 40;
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
                                      : "Phrases are OFF: notes play the sample once. The PHRASE knob turns one on.");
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
        case kRailLoad: load(); return true;
        case kRailPhrase:
            if (! used(cursor_))
                return true;
            if (phrases(cursor_) == 0 || host_->state().shift) // 0.3.0: SHIFT = always a new phrase
                newPhrase();
            else
                editPhrase();
            return true;
        case kRailKnobs: // the next knob page: its own strip (null = the screen's)
            page_ = (page_ + 1) % kPages;
            host_->bindStrip(page_ == 1 ? &kEnvStrip : page_ == 2 ? &kSliceStrip : nullptr);
            return true;
        case kRailPlayback:
            if (used(cursor_) && ! plugin(cursor_))
                host_->open("track.playback");
            return true;
        case kRailAmpEnv:
            if (used(cursor_) && ! plugin(cursor_))
                host_->open("track.ampEnvelope");
            return true;
        default: return false;
        }
    }
    void railState(int index, const RailItemSpec&, RailItemState& s) const override
    {
        const bool u = used(cursor_) && ! plugin(cursor_); // sample-only: PLAYBACK / AMP ENV (a plug-in has its own page)
        const bool ph = used(cursor_);                      // phrases: sample and plug-in slots alike
        switch (index)
        {
        case kRailLoad: s.disabled = false; break;
        case kRailPhrase: // SHIFT: NEW (another phrase, up to 16)
            s.disabled = ! ph || (host_->state().shift && phrases(cursor_) >= TrackerView::kPhrasesPerInstrument);
            if (ph && host_->state().shift)
                s.value = "NEW";
            break;
        case kRailKnobs: s.value = kPageNames[page_]; break;
        case kRailPlayback:
        case kRailAmpEnv: s.disabled = ! u; break;
        default: break;
        }
    }

    // --- knobs ---
    const ColumnSpec* stripSpec(std::string_view key) const override
    {
        for (int k = 0; k < kKnobs; ++k)
        {
            if (key == kKnobKeys[k])
                return &kSpecs[0][k];
            if (key == kEnvKeys[k])
                return &kSpecs[1][k];
        }
        if (key == kSliceKey)
            return &kSliceSpec;
        return nullptr;
    }
    void stripColumn(int column, ParamColumnModel& c) const override
    {
        auto& text = text_[static_cast<std::size_t>(std::clamp(column, 0, kKnobs - 1))];
        int len = 0;
        if (column == kKnobInstrument)
            len = std::snprintf(text.data(), text.size(), "%02d", cursor_ + 1);
        else if (plugin(cursor_) && column != kKnobPhrase) // M3: OUT TRK on knob 3; the sample's knobs do not apply
        {
            if (column != kKnobStart || page_ != 0)
            {
                c.disabled = true;
                return;
            }
            c.spec = &kOutTrackSpec;
            c.value = static_cast<float>(play(cursor_).outputTrack + 1);
            len = std::snprintf(text.data(), text.size(), "%02d", play(cursor_).outputTrack + 1);
        }
        else if (plugin(cursor_) && page_ != 0)
        {
            c.disabled = true;
            return;
        }
        else if (page_ == 1 && ! plugin(cursor_))
            len = envColumn(column, c, text);
        else if (page_ == 2)
        {
            if (column != 1)
                return;
            const int n = play(cursor_).slices;
            c.disabled = ! used(cursor_);
            c.value = static_cast<float>(n);
            len = n >= 2 ? std::snprintf(text.data(), text.size(), "%d", n) : std::snprintf(text.data(), text.size(), "OFF");
        }
        else if (column == kKnobPhrase)
        {
            c.disabled = ! used(cursor_) || phrases(cursor_) == 0;
            len = playing(cursor_) >= 0 ? std::snprintf(text.data(), text.size(), "%02d", playing(cursor_) + 1)
                                        : std::snprintf(text.data(), text.size(), "OFF");
        }
        else if (column == kKnobStart || column == kKnobEnd || column == kKnobLoop)
        {
            const auto& pl = play(cursor_);
            c.disabled = ! used(cursor_) || pl.frames <= 0; // positions need the sample's length
            char buf[kNumChars];
            const std::int64_t at = column == kKnobStart ? pl.start : column == kKnobEnd ? pl.end : pl.loopStart;
            if (column == kKnobLoop && ! pl.loop)
                len = std::snprintf(text.data(), text.size(), "OFF");
            else
                len = std::snprintf(text.data(), text.size(), "%s", pl.frames > 0 ? percent(buf, at, pl.frames) : "--");
            c.value = pl.frames > 0 ? static_cast<float>(100.0 * static_cast<double>(at) / static_cast<double>(pl.frames)) : 0.0f;
        }
        else if (column == kKnobPitch)
        {
            const auto& pl = play(cursor_);
            c.disabled = ! used(cursor_);
            len = pl.fine != 0 ? std::snprintf(text.data(), text.size(), "%+d %+dc", pl.transpose, pl.fine)
                               : std::snprintf(text.data(), text.size(), "%+d", pl.transpose);
            c.value = static_cast<float>(pl.transpose);
        }
        else
            return;
        c.valueText = std::string_view(text.data(), static_cast<std::size_t>(std::clamp(len, 0, 15)));
    }
    long long stripSteps(int, const ColumnSpec&, bool) const override { return 0; }
    bool stripTurn(int column, const ColumnSpec&, int detents, bool fine) override
    {
        if (column == kKnobInstrument)
        {
            choose(cursor_ + detents);
            return true;
        }
        if (plugin(cursor_) && column != kKnobPhrase) // M3: OUT TRK
        {
            if (column != kKnobStart || page_ != 0)
                return false;
            host_->command({"trk.insParam", cursor_, kFieldOutputTrack,
                            std::clamp(play(cursor_).outputTrack + detents, 0, core::kTracks - 1)});
            return true;
        }
        if (plugin(cursor_) && page_ != 0)
            return false;
        if (page_ == 1)
            return envTurn(column, detents);
        if (page_ == 2)
        {
            if (column != 1 || ! used(cursor_))
                return false;
            const int n = play(cursor_).slices;
            const int next = n < 2 ? (detents > 0 ? 1 + detents : 0) : (n + detents < 2 ? 0 : std::min(n + detents, 64));
            host_->command({"trk.insParam", cursor_, kFieldSlices, next});
            return true;
        }
        if (column == kKnobPhrase && used(cursor_) && phrases(cursor_) > 0)
        {
            host_->command({"trk.phraseSelect", cursor_, std::clamp(playing(cursor_) + detents, -1, phrases(cursor_) - 1), 0});
            return true;
        }
        if (! used(cursor_))
            return false;
        const auto& pl = play(cursor_);
        if (column == kKnobPitch)
        {
            if (fine)
                host_->command({"trk.insParam", cursor_, kFieldFine, std::clamp(pl.fine + detents, -100, 100)});
            else
                host_->command({"trk.insParam", cursor_, kFieldTranspose, std::clamp(pl.transpose + detents, -48, 48)});
            return true;
        }
        if (pl.frames <= 0 || (column != kKnobStart && column != kKnobEnd && column != kKnobLoop))
            return false;
        const std::int64_t step = std::max<std::int64_t>(1, pl.frames / (fine ? 4096 : 128));
        auto to = [&](std::int64_t at) { return static_cast<int>(std::clamp<std::int64_t>(at + detents * step, 0, pl.frames)); };
        if (column == kKnobStart)
            host_->command({"trk.insParam", cursor_, kFieldStart, to(pl.start)});
        else if (column == kKnobEnd)
            host_->command({"trk.insParam", cursor_, kFieldEnd, to(pl.end)});
        else if (! pl.loop) // LOOP: OFF, then the loop start
        {
            if (detents > 0)
                host_->command({"trk.insParam", cursor_, kFieldLoop, 1});
        }
        else if (detents < 0 && pl.loopStart <= pl.start)
            host_->command({"trk.insParam", cursor_, kFieldLoop, 0});
        else
            host_->command({"trk.insParam", cursor_, kFieldLoopStart, to(pl.loopStart)});
        return true;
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
        if (plugin(cursor_)) // M3: its parameters (the plug-in's page)
        {
            host_->state().browseInstrument = cursor_;
            host_->open("track.pluginInstrument");
            return;
        }
        if (! used(cursor_))
            load();
        else if (phrases(cursor_) == 0)
            newPhrase();
        else
            editPhrase();
    }
    void load() // LOAD INSTRUMENT for the slot (an instrument there is replaced; UNDO brings it back)
    {
        choose(cursor_);
        host_->state().browseInstrument = cursor_;
        host_->open("track.browseInstrument");
    }
    void newPhrase()
    {
        if (! used(cursor_))
            return;
        if (phrases(cursor_) >= TrackerView::kPhrasesPerInstrument)
        {
            host_->showToast("16 PHRASES: THE MOST AN INSTRUMENT HOLDS");
            return;
        }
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
    const TrackerView::InstrumentPlay& play(int i) const { return view().instrumentPlay[static_cast<std::size_t>(i)]; }
    // ENVELOPE page (M2.2): VOLUME · ENV · ATTACK · HOLD · RELEASE (display indices as env.*; 128 = INFINITY).
    int envColumn(int column, ParamColumnModel& c, std::array<char, kNumChars>& text) const
    {
        const auto& pl = play(cursor_);
        c.disabled = ! used(cursor_);
        auto index = [&](int v) {
            return v >= 128 ? std::snprintf(text.data(), text.size(), "INF") : std::snprintf(text.data(), text.size(), "%d", v);
        };
        switch (column)
        {
            case kKnobVolume: c.value = static_cast<float>(pl.volume); return std::snprintf(text.data(), text.size(), "%d", pl.volume);
            case kKnobEnv: c.value = pl.envelope ? 1.0f : 0.0f; return std::snprintf(text.data(), text.size(), "%s", pl.envelope ? "ON" : "OFF");
            case kKnobAttack: c.inactive = ! pl.envelope; c.value = static_cast<float>(pl.attack); return index(pl.attack);
            case kKnobHold: c.inactive = ! pl.envelope; c.value = static_cast<float>(pl.hold); return index(pl.hold);
            case kKnobRelease: c.inactive = ! pl.envelope; c.value = static_cast<float>(pl.release); return index(pl.release);
            default: return 0;
        }
    }
    bool envTurn(int column, int detents)
    {
        if (! used(cursor_))
            return false;
        const auto& pl = play(cursor_);
        switch (column)
        {
            case kKnobVolume: host_->command({"trk.insParam", cursor_, kFieldVolume, std::clamp(pl.volume + detents, 0, 127)}); return true;
            case kKnobEnv: host_->command({"trk.insParam", cursor_, kFieldEnvelope, detents > 0 ? 1 : 0}); return true;
            case kKnobAttack: host_->command({"trk.insParam", cursor_, kFieldAttack, std::clamp(pl.attack + detents, 0, 127)}); return true;
            case kKnobHold: host_->command({"trk.insParam", cursor_, kFieldHold, std::clamp(pl.hold + detents, 0, 128)}); return true;
            case kKnobRelease: host_->command({"trk.insParam", cursor_, kFieldRelease, std::clamp(pl.release + detents, 0, 128)}); return true;
            default: return false;
        }
    }
    static const char* percent(char (&out)[kNumChars], std::int64_t at, std::int64_t frames)
    {
        std::snprintf(out, sizeof out, "%.1f%%", frames > 0 ? 100.0 * static_cast<double>(at) / static_cast<double>(frames) : 0.0);
        return out;
    }
    int setting(std::string_view key, int fallback) const
    {
        if (host_ == nullptr || host_->values().spec(key) == nullptr)
            return fallback;
        return static_cast<int>(std::lround(host_->values().get(key, 0)));
    }

    ScreenHost* host_;
    int cursor_ = 0;
    int page_ = 0; // knobs: 0 SAMPLE, 1 ENVELOPE, 2 SLICES (the KNOBS rail key)
    mutable std::array<std::array<char, kNumChars>, kKnobs> text_ {};
};

std::unique_ptr<Widget> makeInstrumentBody(const ScreenSpec&, const BodyArgs& a)
{
    return std::make_unique<InstrumentBody>(a);
}

constexpr RailItemSpec kInstrumentRail[] = {{RailItemSpec::Kind::Button, "LOAD"},
                                            {RailItemSpec::Kind::Button, "PHRASE"},
                                            {RailItemSpec::Kind::Button, "PLAYBACK"},
                                            {RailItemSpec::Kind::Button, "AMP ENV"},
                                            {RailItemSpec::Kind::Option, "KNOBS"}};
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
                            .strip = {"INSTRUMENT", {"ins.instrument", "ins.phrase", "ins.start", "ins.end", "ins.loop", "ins.pitch"}, 0}});
}
} // namespace gui::screens
