// Fork (tracker): the PHRASE screen — empty states, the lines of a phrase, EDIT entry (pads → trk.phraseLine, SHIFT +
// pad = OFF), the PHRASE knob (trk.phraseSelect, below 01 = OFF), opening from the TRACKER (SHIFT + STEP 13).
#include "snapshot/Screens.h"

#include "deck/boards/sp16/Controls.h"
#include "gui/core/Layout.h"
#include "gui/core/Touch.h"
#include "gui/screens/tracker/PhraseView.h"
#include "gui/screens/tracker/TrackerView.h"

#include <algorithm>
#include <cmath>
#include <cstdio>
#include <string>
#include <vector>

namespace
{
std::vector<std::string> texts(const gui::DrawList& dl)
{
    std::vector<std::string> out;
    for (const auto& c : dl.commands())
        if (c.op == gui::DrawCmd::Op::Text)
            out.emplace_back(dl.textOf(c));
    return out;
}
bool has(const std::vector<std::string>& t, std::string_view s) { return std::find(t.begin(), t.end(), s) != t.end(); }
bool sent(const snapshot::ShellFixture& fx, std::string_view prefix)
{
    return std::any_of(fx.sent.begin(), fx.sent.end(), [&](const std::string& s) { return s.rfind(prefix, 0) == 0; });
}
void press(snapshot::ShellFixture& fx, hal::Control c, int value = 0, bool shift = false)
{
    hal::ControlEvent e;
    if (shift)
    {
        e.kind = hal::ControlEvent::Kind::Press;
        e.control = sp16::Control::Shift;
        fx.shell->dispatch(e, fx.now);
    }
    e.kind = hal::ControlEvent::Kind::Press;
    e.control = c;
    e.value = static_cast<std::int16_t>(value);
    fx.shell->dispatch(e, fx.now);
    e.kind = hal::ControlEvent::Kind::Release;
    e.value = 0;
    fx.shell->dispatch(e, fx.now);
    if (shift)
    {
        e.kind = hal::ControlEvent::Kind::Release;
        e.control = sp16::Control::Shift;
        fx.shell->dispatch(e, fx.now);
    }
}
const gui::screens::PhraseView& arpView()
{
    static gui::screens::PhraseView v;
    v = {};
    v.note.fill(gui::screens::PhraseView::kNoNote);
    v.velocity.fill(127);
    v.instrument = 2;
    v.phrase = 0;
    v.phraseCount = 2;
    v.playing = 0;
    std::snprintf(v.name.data(), v.name.size(), "Bass");
    v.lines = 8;
    v.lpb = 4;
    v.note[0] = 60;
    v.note[2] = 64;
    v.note[4] = 67;
    v.note[6] = gui::screens::PhraseView::kNoteOff;
    return v;
}
} // namespace

TEST_CASE("snapshot.phrase: without an instrument or a phrase the screen says how to get one", "[snapshot][phrase]")
{
    snapshot::ShellFixture fx;
    REQUIRE(fx.shell->open("track.phrase"));
    CHECK(has(texts(fx.settle()), "No instrument chosen"));
    CHECK(sent(fx, "trk.phraseFocus 0 -1")); // P1 one pool: instrument 01 is current from the start

    static gui::screens::PhraseView none;
    none = {};
    none.instrument = 2;
    fx.views["tracker.phrase"] = &none;
    CHECK(has(texts(fx.settle()), "No phrase yet"));
    press(fx, sp16::Control::SelectorPush); // creates one
    CHECK(sent(fx, "trk.phraseNew 2"));
}

TEST_CASE("snapshot.phrase: lines, EDIT entry, OFF, the PHRASE knob; frame artifact", "[snapshot][phrase]")
{
    snapshot::ShellFixture fx;
    fx.views["tracker.phrase"] = &arpView();
    REQUIRE(fx.shell->open("track.phrase"));
    auto t = texts(fx.settle());
    CHECK(has(t, "INS 03  Bass"));
    CHECK(has(t, "C-4"));
    CHECK(has(t, "E-4"));
    CHECK(has(t, "OFF"));
    CHECK(has(t, "LINES 8   LPB 4   LOOP OFF   BASE C-4") == false); // loop is on in the view
    CHECK(has(t, "LINES 8   LPB 4   LOOP ON   BASE C-4"));

    press(fx, sp16::pad(1), 90); // EDIT off: heard only
    CHECK(sent(fx, "trk.audition"));
    CHECK_FALSE(sent(fx, "trk.phraseLine"));
    press(fx, sp16::Control::Rec);
    press(fx, sp16::pad(8), 90); // G-4 on line 0
    CHECK(sent(fx, "trk.phraseLine 2 0 " + std::to_string((67 + 2) | 90 << 8)));
    press(fx, sp16::pad(1), 0, true); // SHIFT + pad: OFF on line 1
    CHECK(sent(fx, "trk.phraseLine 2 " + std::to_string(0 | 1 << 8) + " 0"));

    hal::ControlEvent turn;
    turn.kind = hal::ControlEvent::Kind::Turn;
    turn.control = sp16::Control::Knob2;
    turn.value = -1; // PHRASE 01 → OFF
    fx.shell->dispatch(turn, fx.now);
    CHECK(sent(fx, "trk.phraseSelect 2 -1"));

    snapshot::writePpm(snapshot::render(fx.settle()), std::string(APP_ARTIFACT_DIR) + "/phrase.ppm");
}

TEST_CASE("snapshot.phrase: TRACKER's controls (0.3.0) — NOTE knob keeps the line, push OFF / clear, Delete, fields, lines",
          "[snapshot][phrase]")
{
    snapshot::ShellFixture fx;
    fx.views["tracker.phrase"] = &arpView();
    REQUIRE(fx.shell->open("track.phrase"));
    fx.settle();
    press(fx, sp16::Control::Rec); // EDIT
    hal::ControlEvent turn;
    turn.kind = hal::ControlEvent::Kind::Turn;
    turn.control = sp16::Control::Knob3;
    turn.value = 2; // NOTE C-4 → D-4 on line 0, twice: the cursor stays on line 0
    fx.shell->dispatch(turn, fx.now);
    fx.shell->dispatch(turn, fx.now);
    CHECK(std::count(fx.sent.begin(), fx.sent.end(), "trk.phraseLine 2 0 " + std::to_string(62 + 2)) == 2);
    press(fx, sp16::Control::SelectorPush); // a note there: cleared, the cursor stays
    CHECK(sent(fx, "trk.phraseLine 2 0 1"));
    fx.sent.clear();
    hal::ControlEvent sel;
    sel.kind = hal::ControlEvent::Kind::Turn;
    sel.control = sp16::Control::Selector;
    sel.value = 1; // line 1: empty → OFF
    fx.shell->dispatch(sel, fx.now);
    press(fx, sp16::Control::SelectorPush);
    CHECK(sent(fx, "trk.phraseLine 2 " + std::to_string(0 | 1 << 8) + " 0"));
    // Now on line 2 (E-4): Delete clears it.
    press(fx, sp16::Control::ExtClear);
    CHECK(sent(fx, "trk.phraseLine 2 " + std::to_string(0 | 2 << 8) + " 1"));
    // SHIFT + NOTE: insert / delete a line at the cursor.
    turn.value = 1;
    hal::ControlEvent sh;
    sh.kind = hal::ControlEvent::Kind::Press;
    sh.control = sp16::Control::Shift;
    fx.shell->dispatch(sh, fx.now);
    fx.shell->dispatch(turn, fx.now);
    sh.kind = hal::ControlEvent::Kind::Release;
    fx.shell->dispatch(sh, fx.now);
    CHECK(sent(fx, "trk.phraseShift 2 " + std::to_string(0 | 2 << 8) + " 1"));
    press(fx, sp16::Control::ExtDeleteRow);
    CHECK(sent(fx, "trk.phraseShift 2 " + std::to_string(0 | 2 << 8) + " 0"));
    // SHIFT + push: the VEL field; NOTE knob then edits line 4's (G-4) velocity, 4 per detent.
    sel.value = 2;
    fx.shell->dispatch(sel, fx.now);
    press(fx, sp16::Control::SelectorPush, 0, true);
    turn.value = -1;
    fx.shell->dispatch(turn, fx.now);
    CHECK(sent(fx, "trk.phraseLine 2 " + std::to_string(0 | 4 << 8) + " " + std::to_string((67 + 2) | 123 << 8)));
}

TEST_CASE("snapshot.phrase: SHIFT + STEP 13 in the TRACKER opens INSTRUMENT", "[snapshot][phrase]")
{
    snapshot::ShellFixture fx;
    REQUIRE(fx.shell->open("track.tracker"));
    fx.settle();
    press(fx, sp16::step(13), 0, true);
    CHECK(fx.shell->current().id == "track.instrument");
}

namespace
{
const gui::screens::TrackerView& instrumentsView()
{
    static gui::screens::TrackerView v;
    v = {};
    v.instrumentCount = 2;
    std::snprintf(v.instrumentNames[0].data(), v.instrumentNames[0].size(), "Bass");
    v.instrumentState[0] = 2;
    v.instrumentPhrases[0] = 2;
    v.instrumentPlaying[0] = 1;
    std::snprintf(v.instrumentNames[1].data(), v.instrumentNames[1].size(), "Stab");
    v.instrumentState[1] = 2;
    v.instrumentPlaying[1] = -1;
    for (int i = 2; i < gui::screens::TrackerView::kInstruments; ++i)
        v.instrumentPlaying[static_cast<std::size_t>(i)] = -1;
    return v;
}
} // namespace

TEST_CASE("snapshot.instrument: SELECT push walks empty slot → LOAD INSTRUMENT, no phrase → NEW PHRASE, else EDIT PHRASE",
          "[snapshot][phrase]")
{
    snapshot::ShellFixture fx;
    fx.views["tracker"] = &instrumentsView();
    REQUIRE(fx.shell->open("track.instrument"));
    auto t = texts(fx.settle());
    CHECK(has(t, "INSTRUMENT 01"));
    CHECK(has(t, "> 02   plays"));
    CHECK(has(t, "2  > 02")); // the list: 2 phrases, 02 plays

    press(fx, sp16::Control::SelectorPush); // Bass has phrases: EDIT PHRASE (its playing one)
    CHECK(sent(fx, "trk.phraseFocus 0 1"));
    CHECK(fx.shell->current().id == "track.phrase");

    REQUIRE(fx.shell->open("track.instrument"));
    hal::ControlEvent turn;
    turn.kind = hal::ControlEvent::Kind::Turn;
    turn.control = sp16::Control::Selector;
    turn.value = 1; // Stab: no phrases
    fx.shell->dispatch(turn, fx.now);
    CHECK(fx.values.get("tracker.currentInstrument", 0) == 1.0f);
    CHECK(has(texts(fx.settle()), "None yet: notes play the sample once."));
    press(fx, sp16::Control::SelectorPush);
    CHECK(sent(fx, "trk.phraseNew 1"));

    turn.value = 1; // 02: empty
    fx.shell->dispatch(turn, fx.now);
    CHECK(has(texts(fx.settle()), "Empty."));
    snapshot::writePpm(snapshot::render(fx.settle()), std::string(APP_ARTIFACT_DIR) + "/instrument.ppm");
    press(fx, sp16::Control::SelectorPush); // empty: LOAD INSTRUMENT into slot 03
    CHECK(fx.shell->current().id == "track.browseInstrument");
    CHECK(fx.shell->state().browseInstrument == 2);
}

TEST_CASE("snapshot.instrument: the PHRASE knob picks the playing phrase or OFF", "[snapshot][phrase]")
{
    snapshot::ShellFixture fx;
    fx.views["tracker"] = &instrumentsView();
    REQUIRE(fx.shell->open("track.instrument"));
    fx.settle();
    hal::ControlEvent turn;
    turn.kind = hal::ControlEvent::Kind::Turn;
    turn.control = sp16::Control::Knob2;
    turn.value = -5;
    fx.shell->dispatch(turn, fx.now);
    CHECK(sent(fx, "trk.phraseSelect 0 -1"));
}

TEST_CASE("snapshot.instrument: START / END / LOOP / PITCH knobs edit how the sample plays (tracker-first M2)",
          "[snapshot][phrase]")
{
    snapshot::ShellFixture fx;
    auto& v = const_cast<gui::screens::TrackerView&>(instrumentsView());
    auto& pl = v.instrumentPlay[0];
    pl.frames = 12800;
    pl.start = 0;
    pl.end = 12800;
    pl.loopStart = 0;
    fx.views["tracker"] = &v;
    REQUIRE(fx.shell->open("track.instrument"));
    auto t = texts(fx.settle());
    CHECK(has(t, "PLAY  0.0% - 100.0%   LOOP OFF"));
    CHECK(has(t, "PITCH +0 st +0 ct   VOLUME 127"));
    auto turn = [&](hal::Control knob, int detents, bool shift = false) {
        hal::ControlEvent e;
        if (shift)
        {
            e.kind = hal::ControlEvent::Kind::Press;
            e.control = sp16::Control::Shift;
            fx.shell->dispatch(e, fx.now);
        }
        e.kind = hal::ControlEvent::Kind::Turn;
        e.control = knob;
        e.value = static_cast<std::int16_t>(detents);
        fx.shell->dispatch(e, fx.now);
        if (shift)
        {
            e.kind = hal::ControlEvent::Kind::Release;
            e.control = sp16::Control::Shift;
            e.value = 0;
            fx.shell->dispatch(e, fx.now);
        }
    };
    turn(sp16::Control::Knob3, 2); // START: 2/128 of the sample
    CHECK(sent(fx, "trk.insParam 0 0 200"));
    turn(sp16::Control::Knob4, -1); // END
    CHECK(sent(fx, "trk.insParam 0 1 12700"));
    turn(sp16::Control::Knob5, 1); // LOOP: OFF → on
    CHECK(sent(fx, "trk.insParam 0 3 1"));
    turn(sp16::Control::Knob6, 3); // PITCH: semitones
    CHECK(sent(fx, "trk.insParam 0 5 3"));
    turn(sp16::Control::Knob6, -20, true); // SHIFT: cents
    CHECK(sent(fx, "trk.insParam 0 6 -20"));

    pl.start = 3200;
    pl.loop = true;
    pl.loopStart = 6400;
    pl.reverse = true;
    pl.transpose = -5;
    t = texts(fx.settle());
    CHECK(has(t, "PLAY  25.0% - 100.0%   LOOP 50.0%   REVERSE"));
    snapshot::writePpm(snapshot::render(fx.settle()), std::string(APP_ARTIFACT_DIR) + "/instrument-play.ppm");
    pl = {};
}

TEST_CASE("snapshot.instrument: the ENVELOPE page — VOLUME, ENV, ATTACK / HOLD / RELEASE (tracker-first M2.2)",
          "[snapshot][phrase]")
{
    snapshot::ShellFixture fx;
    auto& v = const_cast<gui::screens::TrackerView&>(instrumentsView());
    fx.views["tracker"] = &v;
    REQUIRE(fx.shell->open("track.instrument"));
    auto t = texts(fx.settle());
    CHECK(has(t, "ENV  OFF (bypassed: the sample plays at full level)"));
    CHECK(has(t, "START")); // the SAMPLE page's knobs
    { // tap KNOBS (rail 5) → ENVELOPE
        const auto r = gui::layout::railItemOf(4, 5); // 5 items: the compact rail
        const auto lx = static_cast<std::int16_t>(std::lround((r.x + r.w / 2) / gui::touch::kToCanvas));
        const auto ly = static_cast<std::int16_t>(std::lround((r.y + r.h / 2) / gui::touch::kToCanvas));
        for (const auto phase : {gui::touch::kDown, gui::touch::kUp})
        {
            hal::ControlEvent e {hal::ControlEvent::Kind::Touch, sp16::Control::Screen, phase, 0, 0, lx, ly};
            fx.shell->dispatch(e, fx.now);
        }
    }
    t = texts(fx.settle());
    CHECK(has(t, "VOLUME"));
    CHECK(has(t, "OFF"));
    CHECK(has(t, "ATTACK"));
    auto turn = [&](hal::Control knob, int detents) {
        hal::ControlEvent e;
        e.kind = hal::ControlEvent::Kind::Turn;
        e.control = knob;
        e.value = static_cast<std::int16_t>(detents);
        fx.shell->dispatch(e, fx.now);
    };
    turn(sp16::Control::Knob2, -27);
    CHECK(sent(fx, "trk.insParam 0 7 100")); // VOLUME
    turn(sp16::Control::Knob3, 1);
    CHECK(sent(fx, "trk.insParam 0 8 1")); // ENV on
    turn(sp16::Control::Knob4, 20);
    CHECK(sent(fx, "trk.insParam 0 9 20")); // ATTACK
    turn(sp16::Control::Knob6, 30);
    CHECK(sent(fx, "trk.insParam 0 11 30")); // RELEASE

    auto& pl = v.instrumentPlay[0];
    pl.envelope = true;
    pl.attack = 20;
    pl.release = 30;
    t = texts(fx.settle());
    CHECK(has(t, "ENV  ATTACK 20  HOLD INF  RELEASE 30"));
    CHECK(has(t, "INF"));
    snapshot::writePpm(snapshot::render(fx.settle()), std::string(APP_ARTIFACT_DIR) + "/instrument-env.ppm");
    pl = {};
}

TEST_CASE("snapshot.instrument: KNOBS steps SAMPLE › ENVELOPE › SLICES; SLICES knob (tracker-first M2.3)", "[snapshot][phrase]")
{
    snapshot::ShellFixture fx;
    auto& v = const_cast<gui::screens::TrackerView&>(instrumentsView());
    fx.views["tracker"] = &v;
    REQUIRE(fx.shell->open("track.instrument"));
    auto tapKnobs = [&]() {
        const auto r = gui::layout::railItemOf(4, 5); // 5 items: the compact rail
        const auto lx = static_cast<std::int16_t>(std::lround((r.x + r.w / 2) / gui::touch::kToCanvas));
        const auto ly = static_cast<std::int16_t>(std::lround((r.y + r.h / 2) / gui::touch::kToCanvas));
        for (const auto phase : {gui::touch::kDown, gui::touch::kUp})
        {
            hal::ControlEvent e {hal::ControlEvent::Kind::Touch, sp16::Control::Screen, phase, 0, 0, lx, ly};
            fx.shell->dispatch(e, fx.now);
        }
        return texts(fx.settle());
    };
    auto t = texts(fx.settle());
    CHECK(has(t, "SAMPLE")); // the KNOBS option's value
    CHECK(has(t, "SLICES off  (notes play the sample, pitched)"));
    t = tapKnobs();
    CHECK(has(t, "ATTACK"));
    t = tapKnobs();
    CHECK(has(t, "SLICES"));
    CHECK_FALSE(has(t, "ATTACK"));
    hal::ControlEvent turn {hal::ControlEvent::Kind::Turn, sp16::Control::Knob2, 1};
    fx.shell->dispatch(turn, fx.now);
    CHECK(sent(fx, "trk.insParam 0 12 2")); // OFF → 2 slices
    v.instrumentPlay[0].slices = 16;
    t = texts(fx.settle());
    CHECK(has(t, "16"));
    CHECK(has(t, "SLICES 16  (C-4 plays slice 1, C#4 slice 2 ...)"));
    turn.value = -20;
    fx.shell->dispatch(turn, fx.now);
    CHECK(sent(fx, "trk.insParam 0 12 0")); // below 2: OFF
    t = tapKnobs();
    CHECK(has(t, "START")); // back to SAMPLE
    v.instrumentPlay[0] = {};
}

TEST_CASE("snapshot.phrase: a new phrase — PHRASE knob past the last (NEW, then once more), SHIFT + PHRASE rail (0.3.0)",
          "[snapshot][phrase]")
{
    snapshot::ShellFixture fx;
    static gui::screens::PhraseView v;
    v = arpView();
    v.playing = 1; // the last of its 2 phrases
    v.phrase = 1;
    fx.views["tracker.phrase"] = &v;
    REQUIRE(fx.shell->open("track.phrase"));
    fx.settle();
    hal::ControlEvent turn;
    turn.kind = hal::ControlEvent::Kind::Turn;
    turn.control = sp16::Control::Knob2;
    turn.value = 1;
    fx.shell->dispatch(turn, fx.now); // past the last: NEW, nothing made yet
    CHECK_FALSE(sent(fx, "trk.phraseNew"));
    CHECK(has(texts(fx.settle()), "NEW"));
    fx.shell->dispatch(turn, fx.now); // once more: the new phrase
    CHECK(sent(fx, "trk.phraseNew 2"));
    fx.sent.clear();
    turn.value = -1; // back: no NEW pending, the phrase before
    fx.shell->dispatch(turn, fx.now);
    CHECK(sent(fx, "trk.phraseSelect 2 0"));

    // INSTRUMENT: SHIFT + the PHRASE rail makes another phrase for an instrument that has some (a tap edits one).
    namespace L = gui::layout;
    fx.views["tracker"] = &instrumentsView(); // Bass: 2 phrases
    REQUIRE(fx.shell->open("track.instrument"));
    fx.settle();
    fx.sent.clear();
    hal::ControlEvent sh;
    sh.kind = hal::ControlEvent::Kind::Press;
    sh.control = sp16::Control::Shift;
    fx.shell->dispatch(sh, fx.now);
    const auto r = L::railItemOf(1, 5);
    for (const auto phase : {gui::touch::kDown, gui::touch::kUp})
        fx.shell->dispatch({hal::ControlEvent::Kind::Touch, sp16::Control::Screen, phase, 0, 0,
                            static_cast<std::int16_t>(std::lround((r.x + 20) / gui::touch::kToCanvas)),
                            static_cast<std::int16_t>(std::lround((r.y + 20) / gui::touch::kToCanvas))},
                           fx.now);
    sh.kind = hal::ControlEvent::Kind::Release;
    fx.shell->dispatch(sh, fx.now);
    CHECK(sent(fx, "trk.phraseNew 0"));
}

// ---- 0.10.0 chord phrases: 1-4 note columns ----
namespace
{
const gui::screens::PhraseView& chordView(int columns, bool chordsPlay)
{
    static gui::screens::PhraseView v;
    v = arpView();
    v.columns = columns;
    v.chordsPlay = chordsPlay;
    for (auto& c : v.extraNote)
        c.fill(gui::screens::PhraseView::kNoNote);
    for (auto& c : v.extraVelocity)
        c.fill(127);
    v.extraNote[0][0] = 64; // column 2: E-4 over the C-4
    v.extraNote[1][0] = 67; // column 3: G-4
    v.extraNote[2][0] = 71; // column 4: B-4
    v.extraVelocity[0][0] = 100;
    return v;
}
void tapKnobTab(snapshot::ShellFixture& fx)
{
    namespace L = gui::layout;
    const auto lx = static_cast<std::int16_t>(std::lround(40 / gui::touch::kToCanvas));
    const auto ly = static_cast<std::int16_t>(std::lround((L::stripY + 12) / gui::touch::kToCanvas));
    for (const auto phase : {gui::touch::kDown, gui::touch::kUp})
    {
        hal::ControlEvent e {hal::ControlEvent::Kind::Touch, sp16::Control::Screen, phase, 0, 0, lx, ly};
        fx.shell->dispatch(e, fx.now);
    }
}
} // namespace

TEST_CASE("snapshot.phrase: 1, 2 and 4 columns are drawn side by side; COLS is visible (knob 6)", "[snapshot][phrase][chord]")
{
    for (const int cols : {1, 2, 4})
    {
        snapshot::ShellFixture fx;
        fx.views["tracker.phrase"] = &chordView(cols, true);
        REQUIRE(fx.shell->open("track.phrase"));
        const auto t = texts(fx.settle());
        CHECK(has(t, "COLS"));
        CHECK(has(t, std::to_string(cols))); // knob 6's value
        const auto n = [&](std::string_view s) { return std::count(t.begin(), t.end(), s); };
        CHECK(n("VEL") == cols);          // one header per column
        CHECK(has(t, "CHORDS PLAY ON MIDI / PLUGIN SLOTS") == false);
        CHECK(has(t, "B-4") == (cols == 4));          // column 4's note only when shown
        CHECK(has(t, "COLS " + std::to_string(cols)));
        snapshot::writePpm(snapshot::render(fx.settle()), std::string(APP_ARTIFACT_DIR) + "/phrase-cols" + std::to_string(cols) + ".ppm");
    }
}

TEST_CASE("snapshot.phrase: columns 2-4 on a sample slot are dimmed with the hint", "[snapshot][phrase][chord]")
{
    snapshot::ShellFixture fx;
    fx.views["tracker.phrase"] = &chordView(3, false);
    REQUIRE(fx.shell->open("track.phrase"));
    CHECK(has(texts(fx.settle()), "CHORDS PLAY ON MIDI / PLUGIN SLOTS"));
    snapshot::writePpm(snapshot::render(fx.settle()), std::string(APP_ARTIFACT_DIR) + "/phrase-cols3-sample.ppm");
    fx.views["tracker.phrase"] = &chordView(1, false);
    CHECK(has(texts(fx.settle()), "CHORDS PLAY ON MIDI / PLUGIN SLOTS") == false); // one column: nothing to say
}

TEST_CASE("snapshot.phrase: knob 6 sets COLS; BASE moved to the second knob page", "[snapshot][phrase][chord]")
{
    snapshot::ShellFixture fx;
    fx.views["tracker.phrase"] = &chordView(2, true);
    REQUIRE(fx.shell->open("track.phrase"));
    fx.settle();
    hal::ControlEvent turn;
    turn.kind = hal::ControlEvent::Kind::Turn;
    turn.control = sp16::Control::Knob6;
    turn.value = 1;
    fx.shell->dispatch(turn, fx.now);
    CHECK(sent(fx, "trk.phraseColumns 2 0 3"));
    turn.value = 9;
    fx.sent.clear();
    fx.shell->dispatch(turn, fx.now); // clamped at 4
    CHECK(sent(fx, "trk.phraseColumns 2 0 4"));
    tapKnobTab(fx);
    const auto t = texts(fx.settle());
    CHECK(has(t, "BASE"));
    fx.sent.clear();
    turn.value = 1;
    fx.shell->dispatch(turn, fx.now); // knob 6 on page 2 does nothing; BASE is knob 1
    CHECK_FALSE(sent(fx, "trk.phraseColumns"));
    turn.control = sp16::Control::Knob1;
    fx.shell->dispatch(turn, fx.now);
    CHECK(sent(fx, "trk.phraseProps 2 0 " + std::to_string(3 << 8 | 61)));
}

TEST_CASE("snapshot.phrase: SHIFT + SELECT turn moves field by field across columns; a pad writes the cursor's column",
          "[snapshot][phrase][chord]")
{
    snapshot::ShellFixture fx;
    fx.views["tracker.phrase"] = &chordView(4, true);
    REQUIRE(fx.shell->open("track.phrase"));
    fx.settle();
    press(fx, sp16::Control::Rec); // EDIT
    auto shiftTurn = [&](int by) {
        hal::ControlEvent sh;
        sh.kind = hal::ControlEvent::Kind::Press;
        sh.control = sp16::Control::Shift;
        fx.shell->dispatch(sh, fx.now);
        hal::ControlEvent t;
        t.kind = hal::ControlEvent::Kind::Turn;
        t.control = sp16::Control::Selector;
        t.value = static_cast<std::int16_t>(by);
        fx.shell->dispatch(t, fx.now);
        sh.kind = hal::ControlEvent::Kind::Release;
        fx.shell->dispatch(sh, fx.now);
    };
    // NOTE c0, VEL c0, NOTE c1, VEL c1, NOTE c2: four steps right = column 3 (index 2), NOTE field.
    shiftTurn(4);
    press(fx, sp16::pad(8), 90); // G-4 into column index 2
    CHECK(sent(fx, "trk.phraseLine 2 0 " + std::to_string((67 + 2) | 90 << 8 | 2 << 16)));
    fx.sent.clear();
    press(fx, sp16::Control::ExtClear); // Delete clears that column only (the cursor moved to line 1)
    CHECK(sent(fx, "trk.phraseLine 2 " + std::to_string(0 | 1 << 8) + " " + std::to_string(1 | 2 << 16)));
    shiftTurn(-4);
    fx.sent.clear();
    press(fx, sp16::Control::ExtClear);
    CHECK(std::count(fx.sent.begin(), fx.sent.end(), "trk.phraseLine 2 " + std::to_string(0 | 1 << 8) + " 1") == 1); // column 0: no column bits
}

TEST_CASE("snapshot.phrase: the keyboard's field keys cross columns; insert / backspace shift all columns",
          "[snapshot][phrase][chord]")
{
    snapshot::ShellFixture fx;
    fx.views["tracker.phrase"] = &chordView(2, true);
    REQUIRE(fx.shell->open("track.phrase"));
    fx.settle();
    press(fx, sp16::Control::Rec);
    press(fx, sp16::Control::ExtFieldRight); // VEL c0
    press(fx, sp16::Control::ExtFieldRight); // NOTE c1
    press(fx, sp16::Control::ExtNoteOff);
    CHECK(sent(fx, "trk.phraseLine 2 0 " + std::to_string(0 | 1 << 16))); // OFF in column index 1
    press(fx, sp16::Control::ExtFieldRight);
    press(fx, sp16::Control::ExtFieldRight); // wraps back to NOTE c0 (2 columns)
    fx.sent.clear();
    press(fx, sp16::Control::ExtInsertRow);
    CHECK(sent(fx, "trk.phraseShift 2 " + std::to_string(0 | 1 << 8) + " 1")); // one command: the domain edit shifts every column
}
