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
// A MIDI slot (0.10.0, design §6.5): knobs PORT · CHANNEL · PROGRAM · BANK (MSB) · TRANSPOSE · OUT TRK, page 2 (KNOBS
// rail or the strip's tab) AUDIO IN · VOICES · SEND EARLY · BANK LSB; rail MEASURE (the round trip into SEND EARLY;
// stopped only) · PHRASE · LOAD · KNOBS; info lines PORT / CH / PROGRAM, RETURN (its LINE IN → track, a clash, a
// shared return, INPUT MONITOR ALSO ON) and LATENCY. Phrases work as on a sample slot.
// Data: the "tracker" view (TrackerView.h: names, states, phrase counts, playing phrases); commands trk.*.
#include "gui/screens/tracker/TrackerView.h"

#include "core/Names.h"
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
// 0.10.0: a MIDI slot's two knob pages (their own strips; the columns are identified by their spec).
constexpr int kKnobPort = 0, kKnobChannel = 1, kKnobProgram = 2, kKnobBank = 3, kKnobTranspose = 4, kKnobOutTrack = 5;
constexpr int kKnobAudioIn = 0, kKnobVoices = 1, kKnobSendEarly = 2, kKnobBankLsb = 3;
constexpr std::string_view kMidiKeys[kKnobs] = {"ins.midiPort", "ins.midiChannel", "ins.midiProgram",
                                                "ins.midiBank", "ins.midiTranspose", "ins.midiOutTrack"};
constexpr std::string_view kMidiAudioKeys[4] = {"ins.midiAudioIn", "ins.midiVoices", "ins.midiSendEarly", "ins.midiBankLsb"};
constexpr StripSpec kMidiStrip {"MIDI 1/2", {kMidiKeys[0], kMidiKeys[1], kMidiKeys[2], kMidiKeys[3], kMidiKeys[4], kMidiKeys[5]}, 0};
constexpr StripSpec kMidiAudioStrip {"MIDI 2/2", {kMidiAudioKeys[0], kMidiAudioKeys[1], kMidiAudioKeys[2], kMidiAudioKeys[3], "", ""}, 0};
const ColumnSpec kMidiSpecs[kKnobs] = {makeColumn("PORT", 0, 2),        makeColumn("CHANNEL", 1, 16),
                                       makeColumn("PROGRAM", -1, 127),  makeColumn("BANK", -1, 127),
                                       makeColumn("TRANSPOSE", -48, 48), makeColumn("OUT TRK", 1, 16)};
const ColumnSpec kMidiAudioSpecs[4] = {makeColumn("AUDIO IN", 0, 3), makeColumn("VOICES", 0, 1),
                                       makeColumn("SEND EARLY", 0, 100), makeColumn("BANK LSB", -1, 127)};
constexpr std::string_view kPortNames[4] = {"DIN", "USB", "BOTH", "USB HOST"};
constexpr int kPortHost = 3; // A7b: PORT's positions 3… = the host devices (TrackerView::midiHostPorts), by name
// A7b: where PORT stands in DIN · USB · BOTH · host devices (· the slot's own device when it is unplugged: last).
int portPosition(const TrackerView& v, const TrackerView::MidiPlay& m) noexcept
{
    if (m.port < kPortHost)
        return std::clamp(m.port, 0, 2);
    return kPortHost + (m.hostIndex >= 0 ? m.hostIndex : v.midiHostCount);
}
int portLast(const TrackerView& v, const TrackerView::MidiPlay& m) noexcept
{
    const bool own = m.port == kPortHost && m.hostIndex < 0; // unplugged (or not listed): kept as the last choice
    return kPortHost + v.midiHostCount - (own ? 0 : 1);
}
constexpr std::string_view kAudioInNames[4] = {"OFF", "STEREO", "L", "R"};
constexpr std::string_view kAudioInLong[4] = {"OFF", "LINE IN STEREO", "LINE IN L", "LINE IN R"};
// trk.insParam's MIDI fields (domain::InstrumentField 14…22).
using MidiField = TrackerView::MidiField; // the app asserts these are domain::InstrumentField's
constexpr int kFieldMidiPort = MidiField::kPort, kFieldMidiChannel = MidiField::kChannel,
              kFieldMidiProgram = MidiField::kProgram, kFieldMidiBankMsb = MidiField::kBankMsb,
              kFieldMidiBankLsb = MidiField::kBankLsb, kFieldMidiTranspose = MidiField::kTranspose,
              kFieldMidiVoices = MidiField::kVoices, kFieldMidiAudioIn = MidiField::kAudioIn,
              kFieldMidiSendEarly = MidiField::kSendEarly, kFieldMidiHostPort = MidiField::kHostPort;
static_assert(MidiField::kOutputTrack == kFieldOutputTrack);
constexpr int kMidiRailMeasure = 0, kMidiRailPhrase = 1, kMidiRailLoad = 2; // a MIDI slot's rail (3 hidden, 4 KNOBS)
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
    bool midi(int i) const // 0.10.0: a MIDI instrument (its own knobs, rail and info)
    {
        return used(i) && view().instrumentKind[static_cast<std::size_t>(i)] == TrackerView::InstrumentKind::Midi;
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
        if (midi(cursor_))
        {
            drawnSig_ = midiSig();
            y = midiInfo(dl, ctx, y);
        }
        else
        {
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
        }
        dl.text(kInfoX, y, Align::Left, TextStyleId::BodyStrong, p.text1, "PHRASES");
        y += 30;
        const int n = phrases(cursor_);
        if (n == 0)
        {
            dl.text(kInfoX, y, Align::Left, TextStyleId::Body, p.text2,
                    midi(cursor_) ? "None yet: each note sends one note." : "None yet: notes play the sample once.");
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
        if (midi(cursor_)) // no PHRASE knob here (knob 2 is CHANNEL): the PHRASE screen picks the playing one
            dl.text(kInfoX, y + 10, Align::Left, TextStyleId::Caption, p.text3,
                    playing(cursor_) >= 0 ? "Push SELECT to edit it; the PHRASE screen picks which one plays (or OFF)."
                                          : "Phrases are OFF: each note sends one note. The PHRASE screen turns one on.");
        else
            dl.text(kInfoX, y + 10, Align::Left, TextStyleId::Caption, p.text3,
                    playing(cursor_) >= 0 ? "Push SELECT to edit the playing phrase. PHRASE knob: which one plays (or OFF)."
                                          : "Phrases are OFF: notes play the sample once. The PHRASE knob turns one on.");
    }

    bool dirty(double) const override { return midi(cursor_) && midiSig() != drawnSig_; } // MEASURE, RETURN news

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
        if (midi(cursor_)) // 0.10.0: MEASURE · PHRASE · LOAD · (none) · KNOBS
        {
            switch (index)
            {
            case kMidiRailMeasure: measure(); return true;
            case kMidiRailPhrase: phraseRail(); return true;
            case kMidiRailLoad: load(); return true;
            case kRailKnobs: nextPage(); return true;
            default: return true; // the hidden item
            }
        }
        switch (index)
        {
        case kRailLoad: load(); return true;
        case kRailPhrase:
            if (! used(cursor_))
                return true;
            phraseRail();
            return true;
        case kRailKnobs: // the next knob page: its own strip (null = the screen's)
            nextPage();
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
        if (index == 0)
            syncStrip(); // before the shell fills the strip: the knob page of what the cursor shows
        if (midi(cursor_))
        {
            switch (index)
            {
            case kMidiRailMeasure:
                s.label = play(cursor_).midi.latencyHits == TrackerView::MidiPlay::kMeasuring ? "MEASURING\xE2\x80\xA6"
                                                                                               : "MEASURE";
                break;
            case kMidiRailPhrase:
                s.label = "PHRASE";
                s.disabled = host_->state().shift && phrases(cursor_) >= TrackerView::kPhrasesPerInstrument;
                if (host_->state().shift) // SHIFT: always a new phrase — the label says so
                    s.label = "NEW PHRASE";
                break;
            case kMidiRailLoad: s.label = "LOAD"; break;
            case kRailKnobs: s.value = midiPage_ == 0 ? "MIDI" : "AUDIO"; break;
            default: s.hidden = true; break;
            }
            return;
        }
        const bool u = used(cursor_) && ! plugin(cursor_); // sample-only: PLAYBACK / AMP ENV (a plug-in has its own page)
        const bool ph = used(cursor_);                      // phrases: sample and plug-in slots alike (MIDI: above)
        switch (index)
        {
        case kRailLoad: s.disabled = false; break;
        case kRailPhrase: // SHIFT: NEW (another phrase, up to 16)
            s.disabled = ! ph || (host_->state().shift && phrases(cursor_) >= TrackerView::kPhrasesPerInstrument);
            if (ph && host_->state().shift)
                s.label = "NEW PHRASE"; // a Button shows no value: the label says it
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
        for (int k = 0; k < kKnobs; ++k)
            if (key == kMidiKeys[k])
                return &kMidiSpecs[k];
        for (int k = 0; k < 4; ++k)
            if (key == kMidiAudioKeys[k])
                return &kMidiAudioSpecs[k];
        return nullptr;
    }
    bool stripTabTap() override // the tab: the next knob page, as the KNOBS rail
    {
        nextPage();
        return true;
    }
    void stripColumn(int column, ParamColumnModel& c) const override
    {
        auto& text = text_[static_cast<std::size_t>(std::clamp(column, 0, kKnobs - 1))];
        int len = 0;
        if (midi(cursor_))
        {
            if (! midiColumn(c, text, len))
                return;
        }
        else if (isMidiSpec(c.spec)) // a MIDI page still bound for a moment (the slot changed): nothing to show
        {
            c.disabled = true;
            return;
        }
        else if (column == kKnobInstrument)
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
    bool stripTurn(int column, const ColumnSpec& spec, int detents, bool fine) override
    {
        if (isMidiSpec(&spec))
            return midiTurn(spec, detents, fine);
        if (midi(cursor_))
            return false;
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
    // ---- 0.10.0: a MIDI slot ----
    static bool isMidiSpec(const ColumnSpec* spec) noexcept
    {
        for (const auto& m : kMidiSpecs)
            if (spec == &m)
                return true;
        for (const auto& m : kMidiAudioSpecs)
            if (spec == &m)
                return true;
        return false;
    }
    // The strip the cursor's slot shows: a MIDI slot's two pages, else the sample pages (null = the screen's).
    const StripSpec* wantedStrip() const noexcept
    {
        if (midi(cursor_))
            return midiPage_ == 0 ? &kMidiStrip : &kMidiAudioStrip;
        return page_ == 1 ? &kEnvStrip : page_ == 2 ? &kSliceStrip : nullptr;
    }
    void syncStrip() const
    {
        if (host_ == nullptr)
            return;
        const auto* want = wantedStrip();
        if (want == boundStrip_)
            return;
        boundStrip_ = want;
        host_->bindStrip(want);
    }
    void nextPage()
    {
        if (midi(cursor_))
            midiPage_ = (midiPage_ + 1) % 2;
        else
            page_ = (page_ + 1) % kPages;
        syncStrip();
    }
    void phraseRail()
    {
        if (phrases(cursor_) == 0 || host_->state().shift) // 0.3.0: SHIFT = always a new phrase
            newPhrase();
        else
            editPhrase();
    }
    // MEASURE (design §6.4): the round trip of the slot's synth into SEND EARLY. Refused here with the reason when the
    // song plays or AUDIO IN is OFF (the engine refuses too); the app cancels it when the slot or the page changes.
    void measure()
    {
        const auto& m = play(cursor_).midi;
        if (view().playing)
        {
            host_->showToast("MEASURE: STOP THE SONG FIRST");
            return;
        }
        if (m.audioIn == 0)
        {
            host_->showToast("MEASURE: TURN AUDIO IN ON (IT LISTENS ON LINE IN)");
            return;
        }
        if (m.latencyHits == TrackerView::MidiPlay::kMeasuring)
        {
            host_->command({"trk.measure", -1, 0, 0}); // MEASURING…: a press stops it
            return;
        }
        host_->command({"trk.measure", cursor_, 0, 0});
    }
    std::uint64_t midiSig() const noexcept
    {
        const auto& v = view();
        const auto& m = play(cursor_).midi;
        std::uint64_t h = 1469598103934665603ull;
        for (const int x : {m.port, m.channel, m.program, m.bankMsb, m.bankLsb, m.transpose, m.mono ? 1 : 0, m.audioIn,
                            m.sendEarly, m.returnState, m.returnTrack, m.returnOwner, m.latencyHits, m.latencyTenths,
                            play(cursor_).outputTrack, v.playing ? 1 : 0, v.inputMonitored ? 1 : 0, phrases(cursor_),
                            playing(cursor_)})
            h = (h ^ static_cast<std::uint64_t>(static_cast<std::uint32_t>(x))) * 1099511628211ull;
        for (const int x : {m.hostIndex, m.hostConnected ? 1 : 0, v.midiHostCount})
            h = (h ^ static_cast<std::uint64_t>(static_cast<std::uint32_t>(x))) * 1099511628211ull;
        const auto mix = [&](const auto& name) {
            for (const char ch : name)
                h = (h ^ static_cast<std::uint8_t>(ch)) * 1099511628211ull;
        };
        for (const auto& name : v.midiPortNames) // the whole names: a port renamed redraws the PORT line
            mix(name);
        for (const auto& name : v.midiHostPorts) // A7b: a device plugged / unplugged
            mix(name);
        mix(m.hostName);
        return h;
    }
    static int optional(std::array<char, kNumChars>& text, int v)
    {
        return v < 0 ? std::snprintf(text.data(), text.size(), "--") : std::snprintf(text.data(), text.size(), "%d", v);
    }
    bool midiColumn(ParamColumnModel& c, std::array<char, kNumChars>& text, int& len) const
    {
        const auto& m = play(cursor_).midi;
        if (c.spec == &kMidiSpecs[kKnobPort])
        {
            c.value = static_cast<float>(std::min(m.port, 2)); // a list (stepped): the value only for the spec
            c.stepped = true;
            if (m.port >= kPortHost) // A7b: the device's name, cut to the knob's width (the info line has more)
            {
                const auto shown = core::utf8Prefix(m.hostName[0] != 0 ? m.hostName.data() : "--", 10); // on a character
                len = std::snprintf(text.data(), text.size(), "%.*s", static_cast<int>(shown.size()), shown.data());
            }
            else
            {
                const auto name = kPortNames[std::clamp(m.port, 0, 2)];
                len = std::snprintf(text.data(), text.size(), "%.*s", static_cast<int>(name.size()), name.data());
            }
        }
        else if (c.spec == &kMidiSpecs[kKnobChannel])
        {
            c.value = static_cast<float>(m.channel);
            len = std::snprintf(text.data(), text.size(), "%02d", m.channel);
        }
        else if (c.spec == &kMidiSpecs[kKnobProgram])
        {
            c.value = static_cast<float>(m.program);
            len = optional(text, m.program);
        }
        else if (c.spec == &kMidiSpecs[kKnobBank])
        {
            c.value = static_cast<float>(m.bankMsb);
            len = optional(text, m.bankMsb);
        }
        else if (c.spec == &kMidiSpecs[kKnobTranspose])
        {
            c.value = static_cast<float>(m.transpose);
            len = std::snprintf(text.data(), text.size(), "%+d", m.transpose);
        }
        else if (c.spec == &kMidiSpecs[kKnobOutTrack])
        {
            c.value = static_cast<float>(play(cursor_).outputTrack + 1);
            len = std::snprintf(text.data(), text.size(), "%02d", play(cursor_).outputTrack + 1);
        }
        else if (c.spec == &kMidiAudioSpecs[kKnobAudioIn])
        {
            const auto name = kAudioInNames[std::clamp(m.audioIn, 0, 3)];
            c.value = static_cast<float>(m.audioIn);
            len = std::snprintf(text.data(), text.size(), "%.*s", static_cast<int>(name.size()), name.data());
        }
        else if (c.spec == &kMidiAudioSpecs[kKnobVoices])
        {
            c.value = m.mono ? 1.0f : 0.0f;
            len = std::snprintf(text.data(), text.size(), "%s", m.mono ? "MONO" : "POLY");
        }
        else if (c.spec == &kMidiAudioSpecs[kKnobSendEarly])
        {
            c.value = static_cast<float>(m.sendEarly) / 10.0f;
            len = std::snprintf(text.data(), text.size(), "%.1f ms", static_cast<double>(m.sendEarly) / 10.0);
        }
        else if (c.spec == &kMidiAudioSpecs[kKnobBankLsb])
        {
            c.value = static_cast<float>(m.bankLsb);
            len = optional(text, m.bankLsb);
        }
        else
            return false;
        return true;
    }
    bool midiTurn(const ColumnSpec& spec, int detents, bool fine)
    {
        if (! midi(cursor_))
            return false;
        const auto& m = play(cursor_).midi;
        const auto send = [&](int field, int value) { host_->command({"trk.insParam", cursor_, field, value}); };
        if (&spec == &kMidiSpecs[kKnobPort]) // DIN · USB · BOTH · the host devices (A7b)
        {
            const auto& v = view();
            const int at = portPosition(v, m);
            const int to = std::clamp(at + detents, 0, std::max(portLast(v, m), 2));
            if (to == at)
                return true;
            if (to < kPortHost)
                send(kFieldMidiPort, to);
            else if (to - kPortHost < v.midiHostCount)
                send(kFieldMidiHostPort, to - kPortHost);
        }
        else if (&spec == &kMidiSpecs[kKnobChannel])
            send(kFieldMidiChannel, std::clamp(m.channel + detents, 1, 16));
        else if (&spec == &kMidiSpecs[kKnobProgram])
            send(kFieldMidiProgram, std::clamp(m.program + detents, -1, 127));
        else if (&spec == &kMidiSpecs[kKnobBank])
            send(kFieldMidiBankMsb, std::clamp(m.bankMsb + detents, -1, 127));
        else if (&spec == &kMidiSpecs[kKnobTranspose])
            send(kFieldMidiTranspose, std::clamp(m.transpose + detents, -48, 48));
        else if (&spec == &kMidiSpecs[kKnobOutTrack])
            send(kFieldOutputTrack, std::clamp(play(cursor_).outputTrack + detents, 0, core::kTracks - 1));
        else if (&spec == &kMidiAudioSpecs[kKnobAudioIn])
            send(kFieldMidiAudioIn, std::clamp(m.audioIn + detents, 0, 3));
        else if (&spec == &kMidiAudioSpecs[kKnobVoices])
            send(kFieldMidiVoices, detents > 0 ? 1 : 0);
        else if (&spec == &kMidiAudioSpecs[kKnobSendEarly]) // 1 ms a detent, SHIFT 0.1 ms
            send(kFieldMidiSendEarly, std::clamp(m.sendEarly + detents * (fine ? 1 : 10), 0, 1000));
        else if (&spec == &kMidiAudioSpecs[kKnobBankLsb])
            send(kFieldMidiBankLsb, std::clamp(m.bankLsb + detents, -1, 127));
        else
            return false;
        return true;
    }
    // The MIDI slot's info lines; returns the y below them.
    float midiInfo(DrawList& dl, const UiContext& ctx, float y) const
    {
        const auto& p = ctx.palette;
        const auto& v = view();
        const auto& pl = play(cursor_);
        const auto& m = pl.midi;
        char text[256];
        char a[kNumChars], b[kNumChars], c[kNumChars];
        std::snprintf(text, sizeof text, "MIDI  %s", v.instrumentNames[static_cast<std::size_t>(cursor_)].data());
        dl.text(kInfoX, y, Align::Left, TextStyleId::Body, p.text1, text);
        y += 30;
        // PORT (the port's name: the desktop's ports by name, the unit's DIN / USB-B; A7b: a USB host device), CH,
        // PROGRAM, BANK.
        const int port = std::clamp(m.port, 0, kPortHost);
        const auto name = [&](int k) { return v.midiPortNames[static_cast<std::size_t>(k)][0] != 0 ? v.midiPortNames[static_cast<std::size_t>(k)].data() : "NOT CONNECTED"; };
        char ports[80];
        if (port == kPortHost)
        {
            // 20 bytes (on a character) keep "PORT USB HOST (…)  ·  CH 01" inside the panel; NOT CONNECTED goes on the
            // line below it (with the hint).
            const auto shown = core::utf8Prefix(m.hostName[0] != 0 ? m.hostName.data() : "--", 20);
            std::snprintf(ports, sizeof ports, "%.*s", static_cast<int>(shown.size()), shown.data());
        }
        else if (port == 2)
            std::snprintf(ports, sizeof ports, "%s + %s", name(0), name(1));
        else
            std::snprintf(ports, sizeof ports, "%s", name(port));
        auto opt = [](char (&out)[kNumChars], int x) -> const char* {
            if (x < 0)
                std::snprintf(out, sizeof out, "--");
            else
                std::snprintf(out, sizeof out, "%d", x);
            return out;
        };
        std::snprintf(text, sizeof text, "PORT %.*s (%s)  \xC2\xB7  CH %02d", static_cast<int>(kPortNames[port].size()),
                      kPortNames[port].data(), ports, m.channel);
        dl.text(kInfoX, y, Align::Left, TextStyleId::Body, p.text2, text);
        y += 26;
        // Nothing behind it (DIN / USB unmapped, a desktop; a host device unplugged): pick another with PORT. (Not SYNC
        // SOURCE SELECT: a port picked there also changes the sync source.)
        const bool missing = port == kPortHost ? ! m.hostConnected
                                               : (port != 1 && v.midiPortNames[0][0] == 0) ||
                                                     (port != 0 && v.midiPortNames[1][0] == 0);
        if (missing)
        {
            dl.text(kInfoX, y, Align::Left, TextStyleId::Caption, p.warn,
                    port == kPortHost ? "NOT CONNECTED \xE2\x80\x94 pick a connected port with the PORT knob (knob 1)."
                                      : "Pick a connected port with the PORT knob (knob 1).");
            y += 22;
        }
        std::snprintf(text, sizeof text, "PROGRAM %s  \xC2\xB7  BANK %s / %s", opt(a, m.program), opt(b, m.bankMsb),
                      opt(c, m.bankLsb));
        dl.text(kInfoX, y, Align::Left, TextStyleId::Body, p.text2, text);
        y += 26;
        std::snprintf(text, sizeof text, "TRANSPOSE %+d  \xC2\xB7  %s  \xC2\xB7  OUTPUT TRACK %02d", m.transpose,
                      m.mono ? "MONO" : "POLY", pl.outputTrack + 1);
        dl.text(kInfoX, y, Align::Left, TextStyleId::Body, p.text2, text);
        y += 26;
        // RETURN: its LINE IN side → the track it plays on (design §6.2a).
        using M = TrackerView::MidiPlay;
        const auto in = kAudioInLong[std::clamp(m.audioIn, 0, 3)];
        std::uint32_t colour = p.text2;
        if (m.returnState == M::kReturnClash)
        {
            std::snprintf(text, sizeof text, "CLASH: LINE IN ON TRACK %02d", m.returnTrack + 1);
            colour = p.warn;
        }
        else if (m.returnState == M::kReturnOwn)
            std::snprintf(text, sizeof text, "RETURN  %.*s \xE2\x86\x92 TRACK %02d", static_cast<int>(in.size()), in.data(),
                          m.returnTrack + 1);
        else if (m.returnState == M::kReturnShared)
            std::snprintf(text, sizeof text, "RETURN  %.*s \xE2\x86\x92 TRACK %02d  (shared: slot %02d's FX)",
                          static_cast<int>(in.size()), in.data(), m.returnTrack + 1, m.returnOwner + 1);
        else
            std::snprintf(text, sizeof text, "RETURN  OFF (AUDIO IN OFF: no audio back)");
        dl.text(kInfoX, y, Align::Left, TextStyleId::Body, colour, text);
        y += 26;
        if (m.returnState == M::kReturnClash)
        {
            dl.text(kInfoX, y, Align::Left, TextStyleId::Caption, p.text2,
                    "No audio back: pick the other LINE IN side, or that OUT TRK.");
            y += 22;
        }
        if (v.inputMonitored && (m.returnState == M::kReturnOwn || m.returnState == M::kReturnShared))
        {
            dl.text(kInfoX, y, Align::Left, TextStyleId::Body, p.warn, "INPUT MONITOR ALSO ON \xE2\x80\x94 you hear it twice");
            y += 26;
        }
        // LATENCY: MEASURE's last result, and SEND EARLY.
        char lat[64];
        bool bad = false;
        const bool tooLong = m.latencyHits >= 3 && m.latencyTenths > 1000;
        if (m.latencyHits == M::kNotMeasured)
            std::snprintf(lat, sizeof lat, "LATENCY not measured");
        else if (m.latencyHits == M::kMeasuring)
            std::snprintf(lat, sizeof lat, "LATENCY MEASURING\xE2\x80\xA6");
        else if (m.latencyHits == M::kNoResult)
            bad = std::snprintf(lat, sizeof lat, "LATENCY NO RESULT") > 0;
        else if (m.latencyHits == -1)
            bad = std::snprintf(lat, sizeof lat, "LATENCY REFUSED (stop the song; AUDIO IN on; a port)") > 0;
        else if (m.latencyHits < 0)
            std::snprintf(lat, sizeof lat, "LATENCY CANCELLED");
        else if (m.latencyHits == 0)
            bad = std::snprintf(lat, sizeof lat, "LATENCY NO SOUND (0/5)") > 0;
        else if (m.latencyHits < 3)
            bad = std::snprintf(lat, sizeof lat, "LATENCY UNSTEADY (%d/5)", m.latencyHits) > 0;
        else if (tooLong)
            bad = std::snprintf(lat, sizeof lat, "LATENCY TOO LONG: %.1f ms (%d/5)", m.latencyTenths / 10.0, m.latencyHits) > 0;
        else
            std::snprintf(lat, sizeof lat, "LATENCY %.1f ms (%d/5)", m.latencyTenths / 10.0, m.latencyHits);
        dl.text(kInfoX, y, Align::Left, TextStyleId::Body, bad ? p.warn : p.text2, lat);
        y += 26;
        std::snprintf(text, sizeof text, "SEND EARLY %.1f ms%s", m.sendEarly / 10.0,
                      tooLong && m.sendEarly >= 1000 ? " (the most)" : "");
        dl.text(kInfoX, y, Align::Left, TextStyleId::Body, p.text2, text);
        y += 26;
        dl.text(kInfoX, y, Align::Left, TextStyleId::Caption, p.text3,
                "MEASURE (song stopped): C-4 five times, heard on LINE IN; sets SEND EARLY.");
        return y + 30;
    }

    void choose(int i)
    {
        cursor_ = std::clamp(i, 0, kInstruments - 1);
        if (host_ != nullptr && host_->values().spec("tracker.currentInstrument") != nullptr)
            host_->values().set("tracker.currentInstrument", 0, static_cast<float>(cursor_)); // the TRACKER's current
        syncStrip();
    }
    void nextStep()
    {
        if (plugin(cursor_)) // M3: its parameters (the plug-in's page)
        {
            host_->state().browseInstrument = cursor_;
            host_->open("track.pluginInstrument");
            return;
        }
        if (midi(cursor_)) // 0.10.0: SELECT push = the PHRASE rail's step (a new phrase, else edit the playing one)
        {
            phraseRail();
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
    int midiPage_ = 0; // a MIDI slot's knobs: 0 MIDI, 1 AUDIO (0.10.0)
    mutable const StripSpec* boundStrip_ = nullptr; // the strip bound now (null = the screen's)
    mutable std::uint64_t drawnSig_ = 0;           // the MIDI info drawn last (dirty() when it changed)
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
