// TRACKER (fork: freesp16-tracker): the screen opens over a demo "tracker" view, shows notes / velocities / locks as
// tracker rows, and the VIEW knob steps through the densities. Each density's frame is written to the
// artifacts folder (tracker-<view>.ppm) for a visual check; the assertions read the frame's texts.
#include "snapshot/Screens.h"

#include "deck/boards/sp16/Controls.h"
#include "gui/core/Layout.h"
#include "gui/core/Touch.h"
#include "gui/widgets/ChannelStrip.h"
#include "gui/screens/tracker/ArrangerView.h"
#include "gui/screens/tracker/TrackerView.h"
#include "gui/theme/Theme.h"

#include <algorithm>
#include <cmath>
#include <cstdio>
#include <string>
#include <vector>

namespace
{
using gui::screens::TrackerCellKind;

const gui::screens::TrackerView& demoView()
{
    static gui::screens::TrackerView v;
    v = {};
    v.patternLength = 32;
    for (int t = 0; t < core::kTracks; ++t)
    {
        auto& tv = v.tracks[static_cast<std::size_t>(t)];
        tv.noteMin = t < 8 ? 36 : 0;
        tv.noteMax = t < 8 ? 84 : 119;
    }
    v.tracks[3].muted = true;
    auto put = [&](int t, int r, int note, int vel) {
        auto& c = v.cells[static_cast<std::size_t>(t)][static_cast<std::size_t>(r)];
        c.kind = TrackerCellKind::Full;
        c.note = static_cast<std::int16_t>(note);
        c.velocity = static_cast<std::uint8_t>(vel);
    };
    for (int r = 0; r < 32; r += 4)
        put(0, r, 60, 127); // kick on the beats
    for (int r = 4; r < 32; r += 8)
        put(1, r, 62, 100);
    for (int r = 0; r < 32; r += 2)
        put(2, r, 66, r % 4 == 0 ? 90 : 50);
    const int bass[] = {36, 36, 39, 41, 43, 41, 39, 34};
    for (int i = 0; i < 8; ++i)
        put(8, i * 4 + 2, bass[i], 110);
    put(12, 0, 72, 80);
    put(12, 8, 76, 80);
    put(12, 16, 79, 80);
    auto& locked = v.cells[2][6];
    locked.locks = 2;
    locked.fxSlot = 5; // PAN
    locked.fxValue = -20;
    return v;
}

std::vector<std::string> texts(const gui::DrawList& dl)
{
    std::vector<std::string> out;
    for (const auto& c : dl.commands())
        if (c.op == gui::DrawCmd::Op::Text)
            out.emplace_back(dl.textOf(c));
    return out;
}

bool has(const std::vector<std::string>& t, std::string_view s)
{
    return std::find(t.begin(), t.end(), s) != t.end();
}

void turnView(snapshot::ShellFixture& fx, int detents)
{
    hal::ControlEvent e;
    e.kind = hal::ControlEvent::Kind::Turn;
    e.control = sp16::Control::Knob6;
    e.value = static_cast<std::int16_t>(detents);
    fx.shell->dispatch(e, fx.now);
}
} // namespace

TEST_CASE("snapshot.tracker: the TRACKER screen shows the pattern as tracker rows in every VIEW", "[snapshot][tracker]")
{
    snapshot::ShellFixture fx;
    fx.views["tracker"] = &demoView();
    REQUIRE(fx.shell->open("track.tracker"));

    auto t = texts(fx.settle());
    CHECK(has(t, "TRACKER"));
    CHECK(has(t, "C-4"));  // the kick's note
    CHECK(has(t, "7F"));   // its velocity, hex
    CHECK(has(t, "00"));   // row 0
    CHECK(has(t, "01")); // the cursor's track, FULL header
    CHECK(has(t, "AUTO\xC2\xB7STEP")); // the VIEW knob (step mode in the demo view)
    snapshot::writePpm(snapshot::render(fx.dl), std::string(APP_ARTIFACT_DIR) + "/tracker-auto.ppm");

    // VIEW: FULL, WIDE, MEDIUM, COMPACT, RAIN (the knob clamps at RAIN).
    const char* names[] = {"full", "wide", "medium", "compact", "rain"};
    const char* labels[] = {"FULL", "WIDE", "MEDIUM", "COMPACT", "RAIN"};
    for (int d = 0; d < 5; ++d)
    {
        turnView(fx, 1);
        t = texts(fx.settle());
        CHECK(has(t, std::string(labels[d]) + "\xC2\xB7STEP"));
        CHECK(has(t, "C-4")); // the cursor's track stays FULL in every view
        snapshot::writePpm(snapshot::render(fx.dl), std::string(APP_ARTIFACT_DIR) + "/tracker-" + names[d] + ".ppm");
    }
    turnView(fx, 3);
    t = texts(fx.settle());
    CHECK(has(t, "RAIN\xC2\xB7STEP"));
}

TEST_CASE("snapshot.tracker: FULL shows a step's first lock slot and that more follow (step-mode leftovers; the FX "
          "column shows the cell's command first, 0.2.0)",
          "[snapshot][tracker]")
{
    snapshot::ShellFixture fx;
    fx.views["tracker"] = &demoView();
    REQUIRE(fx.shell->open("track.tracker"));
    // Cursor to track 3 (TRK knob +2): the hat with its locked row 6 is the FULL column.
    hal::ControlEvent e;
    e.kind = hal::ControlEvent::Kind::Turn;
    e.control = sp16::Control::Knob2;
    e.value = 2;
    fx.shell->dispatch(e, fx.now);
    const auto t = texts(fx.settle());
    CHECK(has(t, "L05+"));
    CHECK(has(t, "03"));
}

TEST_CASE("snapshot.tracker: an empty view draws an empty 16-row pattern", "[snapshot][tracker]")
{
    snapshot::ShellFixture fx;
    REQUIRE(fx.shell->open("track.tracker"));
    const auto t = texts(fx.settle());
    CHECK(has(t, "---"));
    CHECK(has(t, "15")); // the whole 16-row pattern fits
    CHECK(std::count(t.begin(), t.end(), std::string("16")) == 1); // … and ends at row 15 (the one "16": track 16's header)
}

TEST_CASE("snapshot.tracker: knob 1 moves the rows, knob 2 the track, SHIFT + SELECT field by field across the tracks "
          "(0.2.1, Developer 2026-12-12)",
          "[snapshot][tracker]")
{
    snapshot::ShellFixture fx;
    fx.views["tracker"] = &demoView();
    REQUIRE(fx.shell->open("track.tracker"));
    fx.settle();
    auto send = [&](hal::ControlEvent::Kind k, hal::Control c, int v = 0) {
        hal::ControlEvent e;
        e.kind = k;
        e.control = c;
        e.value = static_cast<std::int16_t>(v);
        fx.shell->dispatch(e, fx.now);
    };
    auto texts1 = [&] { return texts(fx.settle()); };
    send(hal::ControlEvent::Kind::Turn, sp16::Control::Knob1, 5); // ROW 05
    auto t = texts1();
    CHECK(has(t, "ROW"));
    CHECK(has(t, "05"));
    send(hal::ControlEvent::Kind::Turn, sp16::Control::Knob2, 2); // TRACK 03
    t = texts1();
    CHECK(has(t, "03"));
    auto shiftTurn = [&](int detents) {
        send(hal::ControlEvent::Kind::Press, sp16::Control::Shift);
        send(hal::ControlEvent::Kind::Turn, sp16::Control::Selector, detents);
        send(hal::ControlEvent::Kind::Release, sp16::Control::Shift);
        return texts1();
    };
    // Track 03's NOTE + 6 fields: VEL, VOL, FX, then track 04's NOTE, VEL, VOL.
    t = shiftTurn(6);
    CHECK(fx.shell->state().selectedTrack == 4);
    CHECK(has(t, "VOL"));
    t = shiftTurn(-3); // back over track 04's VEL, NOTE to track 03's FX
    CHECK(fx.shell->state().selectedTrack == 3);
    CHECK(has(t, "FX CMD"));
    t = shiftTurn(-100); // stops at track 01's NOTE
    CHECK(fx.shell->state().selectedTrack == 1);
    CHECK(has(t, "NOTE"));
    t = shiftTurn(1000); // and at track 16's FX
    CHECK(fx.shell->state().selectedTrack == 16);
    CHECK(has(t, "FX VALUE"));
}

TEST_CASE("snapshot.tracker: a pad writes the note and sounds it until released", "[snapshot][tracker]")
{
    snapshot::ShellFixture fx;
    fx.views["tracker"] = &demoView();
    REQUIRE(fx.shell->open("track.tracker"));
    fx.settle();
    hal::ControlEvent e;
    e.kind = hal::ControlEvent::Kind::Press;
    e.control = sp16::Control::Rec; // EDIT on
    fx.shell->dispatch(e, fx.now);
    e.control = sp16::pad(5); // E of OCTAVE 4: MIDI 64
    e.value = 100;
    fx.shell->dispatch(e, fx.now);
    e.kind = hal::ControlEvent::Kind::Release;
    e.value = 0;
    fx.shell->dispatch(e, fx.now);
    const auto& s = fx.sent;
    REQUIRE(s.size() >= 3);
    constexpr int ins = (0 + 2) << 8; // P1 one pool: instrument 01 is current from the start, INSTR = (0 + 2) << 8 in b
    CHECK(std::find(s.begin(), s.end(), "trk.note 0 " + std::to_string(ins) + " " + std::to_string(64 | 100 << 8)) != s.end());
    const auto on = std::find(s.begin(), s.end(), "trk.audition 0 " + std::to_string(64 | ins) + " " + std::to_string(100 | 1 << 16));
    const auto off = std::find(s.begin(), s.end(), "trk.audition 0 64 0"); // a release names the note only
    CHECK(on != s.end());
    CHECK(off != s.end());
    CHECK(on < off);
}

TEST_CASE("snapshot.tracker: VIEW, OCTAVE and EDIT STEP are kept in the settings", "[snapshot][tracker]")
{
    snapshot::ShellFixture fx;
    fx.views["tracker"] = &demoView();
    REQUIRE(fx.shell->open("track.tracker"));
    fx.settle();
    auto turn = [&](hal::Control c, int v) {
        hal::ControlEvent e;
        e.kind = hal::ControlEvent::Kind::Turn;
        e.control = c;
        e.value = static_cast<std::int16_t>(v);
        fx.shell->dispatch(e, fx.now);
    };
    turn(sp16::Control::Knob6, 2); // VIEW: WIDE
    turn(sp16::Control::Knob5, -1); // OCTAVE 3
    hal::ControlEvent sh;
    sh.kind = hal::ControlEvent::Kind::Press;
    sh.control = sp16::Control::Shift;
    fx.shell->dispatch(sh, fx.now);
    turn(sp16::Control::Knob5, 3); // EDIT STEP 4
    sh.kind = hal::ControlEvent::Kind::Release;
    fx.shell->dispatch(sh, fx.now);
    CHECK(fx.values.get("tracker.view", 0) == 2.0f);
    CHECK(fx.values.get("tracker.octave", 0) == 3.0f);
    CHECK(fx.values.get("tracker.editStep", 0) == 4.0f);

    // Leave and come back: the screen starts from them.
    REQUIRE(fx.shell->open("mixer"));
    fx.settle();
    REQUIRE(fx.shell->open("track.tracker"));
    const auto t = texts(fx.settle());
    CHECK(has(t, "WIDE\xC2\xB7STEP"));
    CHECK(has(t, "3\xC2\xB7" "4"));
}

namespace
{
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
void turnTrack(snapshot::ShellFixture& fx, int detents) // the TRK knob: the cursor's track
{
    hal::ControlEvent e;
    e.kind = hal::ControlEvent::Kind::Turn;
    e.control = sp16::Control::Knob2;
    e.value = static_cast<std::int16_t>(detents);
    fx.shell->dispatch(e, fx.now);
}

bool sentStartsWith(const snapshot::ShellFixture& fx, std::string_view prefix)
{
    return std::any_of(fx.sent.begin(), fx.sent.end(), [&](const std::string& s) { return s.rfind(prefix, 0) == 0; });
}
} // namespace

TEST_CASE("snapshot.tracker: EDIT off, pads only sound; REC turns EDIT on (red border, EDIT label)", "[snapshot][tracker]")
{
    snapshot::ShellFixture fx;
    fx.views["tracker"] = &demoView();
    REQUIRE(fx.shell->open("track.tracker"));
    fx.settle();
    press(fx, sp16::pad(1), 90);
    CHECK(sentStartsWith(fx, "trk.audition 0 " + std::to_string(60 | 2 << 8) + " " + std::to_string(90 | 1 << 16))); // P1 one pool: instrument 01 is current from the start, INSTR = (0 + 2) << 8 in b
    CHECK_FALSE(sentStartsWith(fx, "trk.note"));
    CHECK_FALSE(has(texts(fx.settle()), "EDIT"));

    press(fx, sp16::Control::Rec);
    CHECK(has(texts(fx.settle()), "EDIT"));
    press(fx, sp16::pad(1), 90);
    CHECK(sentStartsWith(fx, "trk.note 0 " + std::to_string(0 | 2 << 8) + " "));

    // SELECT push clears, only in EDIT (Developer 2026-12-11: no SHIFT).
    fx.sent.clear();
    press(fx, sp16::Control::Rec); // EDIT off
    press(fx, sp16::Control::SelectorPush);
    CHECK_FALSE(sentStartsWith(fx, "trk.clear"));
    press(fx, sp16::Control::Rec); // EDIT on
    press(fx, sp16::Control::SelectorPush, 0, true); // SHIFT + push: the NOTE / VEL column, nothing written
    CHECK_FALSE(sentStartsWith(fx, "trk.clear"));
    CHECK_FALSE(sentStartsWith(fx, "trk.off"));
    press(fx, sp16::Control::SelectorPush);
    CHECK((sentStartsWith(fx, "trk.clear 0 ") || sentStartsWith(fx, "trk.off 0 "))); // a cell with something: clear; an empty one: OFF (Developer 2026-12-08)
}

TEST_CASE("snapshot.tracker: while playing, FOLLOW writes at the playing row; FOLLOW off edits at the cursor", "[snapshot][tracker]")
{
    snapshot::ShellFixture fx;
    static gui::screens::TrackerView v;
    v = demoView();
    v.playStep = 10; // row 9 plays
    v.playFraction = 0.2f;
    fx.views["tracker"] = &v;
    REQUIRE(fx.shell->open("track.tracker"));
    fx.settle();
    press(fx, sp16::Control::Rec); // EDIT on (FOLLOW is on by default)
    press(fx, sp16::pad(1), 100);
    CHECK(sentStartsWith(fx, "trk.noteAt 0 " + std::to_string(9 | 2 << 8) + " ")); // live recording: with its timing (INSTR 01)
    v.playFraction = 0.8f; // late in row 9: lands on row 10
    press(fx, sp16::pad(1), 100);
    CHECK(sentStartsWith(fx, "trk.noteAt 0 " + std::to_string(10 | 2 << 8) + " "));

    // FOLLOW off: the cursor leaves the playhead and stays where it is moved.
    press(fx, sp16::Control::Rec, 0, true);
    CHECK(fx.values.get("tracker.follow", 0) == 0.0f);
    hal::ControlEvent turn;
    turn.kind = hal::ControlEvent::Kind::Turn;
    turn.control = sp16::Control::Selector;
    turn.value = 20; // row 9 (where FOLLOW left it) + 20 = 29
    fx.shell->dispatch(turn, fx.now);
    v.playStep = 3;
    fx.sent.clear();
    press(fx, sp16::pad(1), 100);
    CHECK(sentStartsWith(fx, "trk.note 0 " + std::to_string(29 | 2 << 8) + " "));
}

TEST_CASE("snapshot.tracker: SHIFT + BAR marks, copies, cuts and pastes a block", "[snapshot][tracker]")
{
    snapshot::ShellFixture fx;
    static gui::screens::TrackerView v;
    v = demoView();
    v.clipTracks = 2; // as if the domain held a clip (the fixture has no domain)
    v.clipRows = 4;
    fx.views["tracker"] = &v;
    REQUIRE(fx.shell->open("track.tracker"));
    fx.settle();
    press(fx, sp16::Control::Bar1, 0, true); // mark at track 1, row 0
    hal::ControlEvent turn;
    turn.kind = hal::ControlEvent::Kind::Turn;
    turn.control = sp16::Control::Selector;
    turn.value = 3; // row 3
    fx.shell->dispatch(turn, fx.now);
    turnTrack(fx, 1); // track 2
    press(fx, sp16::Control::Bar2, 0, true); // copy
    CHECK(sentStartsWith(fx, "trk.copy " + std::to_string(0 | 1 << 8) + " " + std::to_string(0 | 3 << 8)));

    press(fx, sp16::Control::Bar4, 0, true); // paste without EDIT: refused
    CHECK_FALSE(sentStartsWith(fx, "trk.paste"));
    press(fx, sp16::Control::Rec);
    press(fx, sp16::Control::Bar4, 0, true);
    CHECK(sentStartsWith(fx, "trk.paste 1 3"));

    press(fx, sp16::Control::Bar3, 0, true); // cut: no mark now, the cursor's cell
    CHECK(sentStartsWith(fx, "trk.cut " + std::to_string(1 | 1 << 8) + " " + std::to_string(3 | 3 << 8)));

    // Delete on a computer keyboard: clear.
    press(fx, sp16::Control::ExtClear);
    CHECK(sentStartsWith(fx, "trk.clear 1 3"));
}

TEST_CASE("snapshot.tracker: frame of EDIT + FOLLOW off while playing, with a marked block (artifact)", "[snapshot][tracker]")
{
    snapshot::ShellFixture fx;
    static gui::screens::TrackerView v;
    v = demoView();
    v.playStep = 6;
    fx.views["tracker"] = &v;
    REQUIRE(fx.shell->open("track.tracker"));
    fx.settle();
    press(fx, sp16::Control::Rec);
    press(fx, sp16::Control::Rec, 0, true); // FOLLOW off
    hal::ControlEvent turn;
    turn.kind = hal::ControlEvent::Kind::Turn;
    turn.control = sp16::Control::Selector;
    turn.value = 8;
    fx.shell->dispatch(turn, fx.now);
    press(fx, sp16::Control::Bar1, 0, true); // mark row 13
    turn.value = 3;
    fx.shell->dispatch(turn, fx.now);
    turnTrack(fx, 2); // track 3
    const auto& dl = fx.settle();
    CHECK(has(texts(dl), "EDIT"));
    snapshot::writePpm(snapshot::render(dl), std::string(APP_ARTIFACT_DIR) + "/tracker-edit.ppm");
}

TEST_CASE("snapshot.tracker: live recording sends the micro timing; REC lamp state; SHIFT + STEP 15 / 16", "[snapshot][tracker]")
{
    snapshot::ShellFixture fx;
    static gui::screens::TrackerView v;
    v = demoView();
    v.playStep = 5; // row 4
    v.playFraction = 0.25f; // a quarter into the row: +6/24
    fx.views["tracker"] = &v;
    REQUIRE(fx.shell->open("track.tracker"));
    fx.settle();
    CHECK(fx.shell->state().screenRec == 0);
    press(fx, sp16::Control::Rec);
    CHECK(fx.shell->state().screenRec == 1);
    press(fx, sp16::pad(1), 100);
    CHECK(sentStartsWith(fx, "trk.noteAt 0 " + std::to_string(4 | 2 << 8) + " " + std::to_string(60 | 100 << 8 | (6 + 64) << 16)));
    v.playFraction = 0.75f; // early for row 5: −6/24
    press(fx, sp16::pad(1), 100);
    CHECK(sentStartsWith(fx, "trk.noteAt 0 " + std::to_string(5 | 2 << 8) + " " + std::to_string(60 | 100 << 8 | (-6 + 64) << 16)));

    v.playStep = 0; // stopped: plain entry at the cursor
    fx.sent.clear();
    press(fx, sp16::step(15), 0, true);
    CHECK(sentStartsWith(fx, "trk.insertRow 0 "));
    press(fx, sp16::step(16), 0, true);
    CHECK(sentStartsWith(fx, "trk.deleteRow 0 "));
    CHECK(fx.shell->state().selectedTrack == 1); // SHIFT + STEP 15 / 16 do not pick a track
    press(fx, sp16::Control::Rec);
    CHECK(fx.shell->state().screenRec == 0);
}

TEST_CASE("snapshot.tracker: INS column, the current instrument on new notes; SHIFT + STEP 14 is free", "[snapshot][tracker]")
{
    snapshot::ShellFixture fx;
    static gui::screens::TrackerView v;
    v = demoView();
    v.cells[0][0].instrument = 5;
    v.instrumentCount = 6;
    std::snprintf(v.instrumentNames[5].data(), v.instrumentNames[5].size(), "Kick");
    fx.views["tracker"] = &v;
    REQUIRE(fx.shell->open("track.tracker"));
    auto t = texts(fx.settle());
    CHECK(has(t, "06")); // row 0 track 1: instrument 5 shows as INS 06 (01–64)
    CHECK(has(t, "01\xC2\xB7" "01")); // TRK·INS: track 01, instrument 01 (P1 one pool: always one)

    // SHIFT + knob 2: instrument 01 → … 06
    hal::ControlEvent sh;
    sh.kind = hal::ControlEvent::Kind::Press;
    sh.control = sp16::Control::Shift;
    fx.shell->dispatch(sh, fx.now);
    hal::ControlEvent turn;
    turn.kind = hal::ControlEvent::Kind::Turn;
    turn.control = sp16::Control::Knob2;
    turn.value = 5; // 0 + 5 = 5
    fx.shell->dispatch(turn, fx.now);
    sh.kind = hal::ControlEvent::Kind::Release;
    fx.shell->dispatch(sh, fx.now);
    CHECK(fx.values.get("tracker.currentInstrument", 0) == 5.0f);
    t = texts(fx.settle());
    CHECK(has(t, "01\xC2\xB7" "06"));

    press(fx, sp16::Control::Rec); // EDIT
    press(fx, sp16::pad(1), 100);
    CHECK(sentStartsWith(fx, "trk.note 0 " + std::to_string(0 | (5 + 2) << 8) + " "));
    // The pad sounds the current instrument too (trk.audition: b = note | (instrument + 2) << 8).
    const int note = static_cast<int>(fx.values.get("tracker.octave", 0)) * 12 + 12;
    CHECK(sentStartsWith(fx, "trk.audition 0 " + std::to_string(note | (5 + 2) << 8) + " " + std::to_string(100 | 1 << 16)));

    press(fx, sp16::step(14), 0, true); // SHIFT + STEP 14: free since P1 one pool (FROM TRACK is gone)
    CHECK_FALSE(sentStartsWith(fx, "trk.instFromTrack"));
}

TEST_CASE("snapshot.tracker: in tracker mode the tracker is HOME — HOME toggles TRACKER <-> JAM, BACK chains end on it, "
          "freesp16's HOME is gone (DESIGN-v2 §2b)",
          "[snapshot][tracker]")
{
    snapshot::ShellFixture fx;
    REQUIRE(fx.shell->open("mixer"));
    fx.settle();
    press(fx, sp16::Control::Home);
    CHECK(fx.shell->current().id == "track.tracker");
    press(fx, sp16::Control::Home);
    CHECK(fx.shell->current().id == "track.jam");
    auto t = texts(fx.settle());
    CHECK(has(t, "TRACKER")); // the breadcrumb starts at the tracker, and the first menu button says so
    CHECK_FALSE(has(t, "TRACKS"));
    press(fx, sp16::Control::Back); // BACK from JAM: the tracker
    CHECK(fx.shell->current().id == "track.tracker");
    press(fx, sp16::Control::Back); // BACK on the tracker: it is the root
    CHECK(fx.shell->current().id == "track.tracker");
    REQUIRE(fx.shell->open("mixer"));
    press(fx, sp16::Control::Back); // a top screen's BACK: the tracker, not freesp16's HOME
    CHECK(fx.shell->current().id == "track.tracker");
    REQUIRE(fx.shell->open("home")); // asking for HOME: the tracker
    CHECK(fx.shell->current().id == "track.tracker");
    REQUIRE(fx.shell->open("mixer"));
    fx.settle();
    const auto m = gui::layout::menuButton(0); // TRACKER on the context bar
    const auto lx = static_cast<std::int16_t>(std::lround((m.x + m.w / 2) / gui::touch::kToCanvas));
    const auto ly = static_cast<std::int16_t>(std::lround((m.y + m.h / 2) / gui::touch::kToCanvas));
    for (const auto phase : {gui::touch::kDown, gui::touch::kUp})
    {
        hal::ControlEvent e {hal::ControlEvent::Kind::Touch, sp16::Control::Screen, phase, 0, 0, lx, ly};
        fx.shell->dispatch(e, fx.now);
    }
    CHECK(fx.shell->current().id == "track.tracker");
}

TEST_CASE("snapshot.tracker: STEP picks an instrument slot of the BAR page; the lamps' state", "[snapshot][tracker]")
{
    snapshot::ShellFixture fx;
    static gui::screens::TrackerView v;
    v = demoView();
    std::snprintf(v.instrumentNames[0].data(), v.instrumentNames[0].size(), "Kick");
    std::snprintf(v.instrumentNames[18].data(), v.instrumentNames[18].size(), "Bass");
    v.instrumentCount = 19;
    fx.views["tracker"] = &v;
    REQUIRE(fx.shell->open("track.tracker"));
    fx.settle();
    auto& st = fx.shell->state();
    CHECK(st.screenStepPage == 0);
    CHECK(st.screenStepSelected == 0); // P1 one pool: always a slot, 01 to start
    CHECK(has(texts(fx.settle()), "INS 01  \xC2\xB7  SMP  \xC2\xB7  Kick"));
    CHECK(st.screenStepLoaded == ((std::uint64_t {1} << 0) | (std::uint64_t {1} << 18)));
    CHECK(fx.values.get("tracker.currentInstrument", 0) == 0.0f);
    press(fx, sp16::Control::Bar2); // page 2: instruments 17–32
    CHECK(fx.values.get("tracker.slotPage", 0) == 1.0f);
    CHECK(fx.values.get("tracker.currentInstrument", 0) == 0.0f); // a page alone keeps the instrument
    press(fx, sp16::step(3)); // instrument 19 (index 18)
    CHECK(fx.values.get("tracker.currentInstrument", 0) == 18.0f);
    fx.settle();
    CHECK(st.screenStepPage == 1);
    CHECK(st.screenStepSelected == 18);
    auto t = texts(fx.settle());
    CHECK(has(t, "01\xC2\xB7" "19")); // TRK·INS: track 01, instrument 19
    // The footer names it: number, kind, name.
    CHECK(has(t, "INS 19  \xC2\xB7  SMP  \xC2\xB7  Bass"));
    press(fx, sp16::step(4)); // an empty slot: a hint to load one
    CHECK(has(texts(fx.settle()), "INS 20  \xC2\xB7  EMPTY  \xC2\xB7  BROWSE loads a sample, plugin or MIDI here"));
    press(fx, sp16::step(3));

    // The pads play it and EDIT writes it.
    press(fx, sp16::Control::Rec);
    press(fx, sp16::pad(1), 100);
    CHECK(sentStartsWith(fx, "trk.note 0 " + std::to_string(0 | (18 + 2) << 8) + " "));
    // STEP no longer moves the cursor's track.
    CHECK(has(texts(fx.settle()), "01"));

    // The selected slot's STEP again: holding an instrument → its INSTRUMENT MENU (DESIGN-v2 §2b).
    press(fx, sp16::step(3));
    CHECK(fx.shell->current().id == "instrument.menu");
    // An empty one → LOAD INSTRUMENT into it; its list title names the slot.
    REQUIRE(fx.shell->open("track.tracker"));
    fx.settle();
    press(fx, sp16::step(4)); // select 20 (empty)
    CHECK(fx.shell->current().id == "track.tracker");
    press(fx, sp16::step(4)); // again: load into it
    CHECK(fx.shell->current().id == "track.browseInstrument");
    CHECK(fx.shell->state().browseInstrument == 19);
    CHECK(has(texts(fx.settle()), "LOAD INTO INSTRUMENT 20"));
    press(fx, sp16::Control::Back); // BACK (no folders open): TRACKER
    CHECK(fx.shell->current().id == "track.tracker");
}

TEST_CASE("snapshot.tracker: a PLUGIN instrument (M3) — PLUG in the footer, OUT TRK on its INSTRUMENT page, SELECT opens its "
          "parameters; LOAD INSTRUMENT offers PLUGIN",
          "[snapshot][tracker]")
{
    snapshot::ShellFixture fx;
    static gui::screens::TrackerView v;
    v = demoView();
    std::snprintf(v.instrumentNames[6].data(), v.instrumentNames[6].size(), "Synth");
    v.instrumentKind[6] = gui::screens::TrackerView::InstrumentKind::Plugin;
    v.instrumentState[6] = 2;
    v.instrumentPlay[6].outputTrack = 4;
    v.instrumentCount = 7;
    fx.views["tracker"] = &v;
    REQUIRE(fx.shell->open("track.tracker"));
    fx.settle();
    press(fx, sp16::step(7)); // instrument 07
    auto t = texts(fx.settle());
    CHECK(has(t, "INS 07  \xC2\xB7  PLUG  \xC2\xB7  Synth"));
    CHECK(fx.shell->state().screenStepPlugins == (std::uint64_t {1} << 6));

    press(fx, sp16::step(7)); // again: its INSTRUMENT MENU; the PLUGIN card opens its INSTRUMENT page
    REQUIRE(fx.shell->current().id == "instrument.menu");
    REQUIRE(fx.shell->open("track.instrument"));
    t = texts(fx.settle());
    CHECK(has(t, "PLUGIN  Synth"));
    CHECK(has(t, "OUTPUT TRACK 05"));
    CHECK(has(t, "OUT TRK"));
    hal::ControlEvent turn;
    turn.kind = hal::ControlEvent::Kind::Turn;
    turn.control = sp16::Control::Knob3;
    turn.value = 2;
    fx.shell->dispatch(turn, fx.now);
    CHECK(sentStartsWith(fx, "trk.insParam 6 13 6")); // OUTPUT TRACK 05 → 07
    snapshot::writePpm(snapshot::render(fx.settle()), std::string(APP_ARTIFACT_DIR) + "/instrument-plugin.ppm");

    press(fx, sp16::Control::SelectorPush); // its parameters
    CHECK(fx.shell->current().id == "track.pluginInstrument");
    CHECK(sentStartsWith(fx, "plugin.target 6"));

    // LOAD INSTRUMENT's rail has PLUGIN.
    REQUIRE(fx.shell->open("track.tracker"));
    fx.settle();
    press(fx, sp16::step(8)); // 08: empty
    press(fx, sp16::step(8)); // LOAD INSTRUMENT
    REQUIRE(fx.shell->current().id == "track.browseInstrument");
    CHECK(has(texts(fx.settle()), "PLUGIN"));
}

TEST_CASE("snapshot.tracker: the INSTRUMENT page of a PLUGIN slot has the PHRASE rail; it makes a new phrase (B5)",
          "[snapshot][tracker][chord]")
{
    namespace L = gui::layout;
    snapshot::ShellFixture fx;
    static gui::screens::TrackerView v;
    v = demoView();
    std::snprintf(v.instrumentNames[6].data(), v.instrumentNames[6].size(), "Synth");
    v.instrumentKind[6] = gui::screens::TrackerView::InstrumentKind::Plugin;
    v.instrumentState[6] = 2;
    v.instrumentPhrases[6] = 0;
    v.instrumentCount = 7;
    fx.views["tracker"] = &v;
    REQUIRE(fx.shell->open("track.tracker"));
    fx.settle();
    press(fx, sp16::step(7));
    REQUIRE(fx.shell->open("track.instrument"));
    auto t = texts(fx.settle());
    CHECK(has(t, "PHRASE"));
    CHECK(has(t, "PHRASES none: the PHRASE rail makes one (chords, arpeggios)."));
    const auto r = L::railItemOf(1, 5);
    for (const auto phase : {gui::touch::kDown, gui::touch::kUp})
    {
        hal::ControlEvent e {hal::ControlEvent::Kind::Touch, sp16::Control::Screen, phase, 0, 0,
                             static_cast<std::int16_t>(std::lround((r.x + 20) / gui::touch::kToCanvas)),
                             static_cast<std::int16_t>(std::lround((r.y + 20) / gui::touch::kToCanvas))};
        fx.shell->dispatch(e, fx.now);
    }
    fx.settle();
    CHECK(sentStartsWith(fx, "trk.phraseNew 6"));
}

TEST_CASE("snapshot.tracker: the POOL panel (P2) — the INSTRUMENT chip opens it on any screen; select, LOAD, DUP, CLEAR",
          "[snapshot][tracker][pool]")
{
    snapshot::ShellFixture fx;
    static gui::screens::TrackerView v;
    v = demoView();
    std::snprintf(v.instrumentNames[0].data(), v.instrumentNames[0].size(), "Kick");
    std::snprintf(v.instrumentNames[2].data(), v.instrumentNames[2].size(), "Amen Break");
    std::snprintf(v.instrumentNames[6].data(), v.instrumentNames[6].size(), "Synth");
    v.instrumentKind[6] = gui::screens::TrackerView::InstrumentKind::Plugin;
    v.instrumentState[0] = v.instrumentState[2] = v.instrumentState[6] = 2;
    v.instrumentCount = 7;
    fx.views["tracker"] = &v;
    auto tap = [&](float x, float y) {
        const auto lx = static_cast<std::int16_t>(std::lround(x / gui::touch::kToCanvas));
        const auto ly = static_cast<std::int16_t>(std::lround(y / gui::touch::kToCanvas));
        for (const auto phase : {gui::touch::kDown, gui::touch::kUp})
        {
            hal::ControlEvent e {hal::ControlEvent::Kind::Touch, sp16::Control::Screen, phase, 0, 0, lx, ly};
            fx.shell->dispatch(e, fx.now);
        }
    };
    // The app fills the chip every frame in tracker mode; here by hand: slot 03.
    auto& st = fx.shell->state();
    st.pool = 2;
    st.poolName.set("Amen Break");
    fx.values.set("tracker.currentInstrument", 0, 2.0f);
    REQUIRE(fx.shell->open("mixer")); // any screen
    auto t = texts(fx.settle());
    CHECK(has(t, "INS"));
    CHECK(has(t, "03"));
    CHECK_FALSE(has(t, "SCENE"));
    const auto c = gui::layout::slotC;
    tap(c.x + c.w / 2, c.y + c.h / 2);
    t = texts(fx.settle());
    CHECK(has(t, "POOL  \xC2\xB7  3 / 64 USED"));
    CHECK(has(t, "Kick"));
    CHECK(has(t, "Amen Break"));
    CHECK(has(t, "PLUG"));
    CHECK(has(t, "LOAD"));
    snapshot::writePpm(snapshot::render(fx.settle()), std::string(APP_ARTIFACT_DIR) + "/pool-panel.ppm");

    // SELECT: turn to 07 (the plug-in), push: the selected slot, the panel closes.
    hal::ControlEvent turn {hal::ControlEvent::Kind::Turn, sp16::Control::Selector, 4};
    fx.shell->dispatch(turn, fx.now);
    press(fx, sp16::Control::SelectorPush);
    CHECK(fx.values.get("tracker.currentInstrument", 0) == 6.0f);
    CHECK_FALSE(has(texts(fx.settle()), "LOAD"));

    // DUP / CLEAR act on the focused slot; CLEAR asks once.
    REQUIRE(fx.shell->open("pool"));
    t = texts(fx.settle());
    const auto b = gui::RectF {gui::layout::canvasW - 464 - 8, gui::layout::bodyY + 8, 464, gui::layout::bodyH - 16};
    const float bw = (b.w - 24 - 24) / 4, by = b.y + b.h - 72 + 8 + 26;
    auto buttonX = [&](int k) { return b.x + 12 + (bw + 8) * static_cast<float>(k) + bw / 2; };
    fx.sent.clear();
    tap(buttonX(2), by); // DUP
    CHECK(sentStartsWith(fx, "trk.instDuplicate 6 64"));
    tap(buttonX(3), by); // CLEAR: asks
    CHECK_FALSE(sentStartsWith(fx, "trk.instClear"));
    CHECK(has(texts(fx.settle()), "SURE?"));
    tap(buttonX(3), by); // again: clears
    CHECK(sentStartsWith(fx, "trk.instClear 6"));
    // LOAD: BROWSE into the focused slot (LOAD INSTRUMENT).
    tap(buttonX(0), by);
    CHECK(fx.shell->current().id == "track.browseInstrument");
    CHECK(fx.shell->state().browseInstrument == 6);
}

TEST_CASE("snapshot.live: the pads as tiles with their kit instruments; hold a pad + STEP assigns; STEP queues patterns; "
          "KEYS / SLICES (P3); the mode chip / SELECT push switch ARRANGEMENT <-> LIVE (Developer 2026-12-11)",
          "[snapshot][tracker][jam]")
{
    snapshot::ShellFixture fx;
    static gui::screens::TrackerView v;
    v = demoView();
    std::snprintf(v.instrumentNames[0].data(), v.instrumentNames[0].size(), "Kick");
    std::snprintf(v.instrumentNames[1].data(), v.instrumentNames[1].size(), "Snare");
    std::snprintf(v.instrumentNames[20].data(), v.instrumentNames[20].size(), "Amen Break");
    v.kit[2] = 20; // pad 3 plays instrument 21
    v.instrumentCount = 21;
    fx.views["tracker"] = &v;
    REQUIRE(fx.shell->open("track.jam"));
    auto t = texts(fx.settle());
    CHECK(has(t, "KIT  \xC2\xB7  pad n plays its instrument on track n"));
    CHECK(has(t, "01  Kick"));
    CHECK(has(t, "02  Snare"));
    CHECK(has(t, "21  Amen Break"));
    CHECK(has(t, "04  EMPTY"));
    CHECK(fx.shell->state().screenStepSelected == -1); // the STEP lamps show patterns: none loops live (the SONG)
    CHECK(has(t, "LIVE"));                             // the page's title (was JAM)
    CHECK(has(t, "ARRANGEMENT  \xE2\x86\x92  LIVE")); // the mode chip
    snapshot::writePpm(snapshot::render(fx.settle()), std::string(APP_ARTIFACT_DIR) + "/jam.ppm");

    // Hold pad 5 + STEP 2: pad 5 plays slot 02; the footer says what holding does.
    hal::ControlEvent pad {hal::ControlEvent::Kind::Press, sp16::pad(5), 100};
    fx.shell->dispatch(pad, fx.now);
    CHECK(has(texts(fx.settle()), "PAD 5 held  \xC2\xB7  press a STEP key: that slot of BAR 1 plays on it"));
    press(fx, sp16::step(2));
    CHECK(sentStartsWith(fx, "trk.kitAssign 4 1"));
    pad.kind = hal::ControlEvent::Kind::Release;
    fx.shell->dispatch(pad, fx.now);
    // STEP alone queues a pattern of the BAR bank (P3c); the playing one's STEP again: back to the song.
    fx.sent.clear();
    press(fx, sp16::Control::Bar2);
    press(fx, sp16::step(5)); // PAT 20 (STEP 1 of BAR 1 = PAT 00, as on ARRANGER)
    CHECK(sentStartsWith(fx, "trk.queue 20 "));
    CHECK_FALSE(sentStartsWith(fx, "trk.kitAssign"));
    v.livePlaying = 20; // as the engine reports once it plays
    v.liveQueued = -2;
    fx.settle();
    CHECK(fx.shell->state().screenStepSelected == 20); // its STEP lamp lit
    v.liveQueued = 22;
    t = texts(fx.settle());
    CHECK(fx.shell->state().screenStepQueued == 22); // the queued one blinks
    CHECK(has(t, "PAT 20  \xE2\x86\x92  22 next  \xC2\xB7  STEP = queue PAT 16-31  \xC2\xB7  PUSH = mode  \xC2\xB7  hold a pad + STEP = its sound"));
    fx.sent.clear();
    press(fx, sp16::step(5)); // the playing one again
    CHECK(sentStartsWith(fx, "trk.queue -1 "));
    // The mode: ARRANGEMENT → LIVE loops the pattern the arrangement plays (SELECT push or the chip); LIVE → back.
    static gui::screens::ArrangerView a;
    a = {};
    a.songPattern = 7;
    fx.views["arranger"] = &a;
    fx.sent.clear();
    press(fx, sp16::Control::SelectorPush);
    CHECK(sentStartsWith(fx, "trk.queue 7 "));
    a.live = 7;
    t = texts(fx.settle());
    CHECK(has(t, "LIVE  \xC2\xB7  PAT 07  \xE2\x86\x92  ARRANGEMENT"));
    fx.sent.clear();
    {
        const auto lx = static_cast<std::int16_t>(std::lround((16 + 1248 - 150) / gui::touch::kToCanvas));
        const auto ly = static_cast<std::int16_t>(std::lround((gui::layout::contentTop + 18) / gui::touch::kToCanvas));
        for (const auto phase : {gui::touch::kDown, gui::touch::kUp})
            fx.shell->dispatch({hal::ControlEvent::Kind::Touch, sp16::Control::Screen, phase, 0, 0, lx, ly}, fx.now);
    }
    CHECK(sentStartsWith(fx, "trk.queue -1 ")); // a tap on the chip: back to ARRANGEMENT
    fx.values.set("tracker.currentInstrument", 0, 20.0f); // chosen on TRACKER / POOL
    // KEYS / SLICES (the SCALE / SLICE pad modes): the selected instrument.
    fx.shell->state().padMode = 4;
    t = texts(fx.settle());
    CHECK(has(t, "KEYS  \xC2\xB7  INS 21 Amen Break  \xC2\xB7  TRACK 05")); // pad 5 selected track 5
    fx.shell->state().padMode = 3;
    v.instrumentPlay[20].area = 1;
    t = texts(fx.settle());
    CHECK(has(t, "SLICE 17"));
}

TEST_CASE("snapshot.instrument_menu: the TRACK MENU on the selected pool instrument (DESIGN-v2 §2b)",
          "[snapshot][tracker]")
{
    snapshot::ShellFixture fx;
    auto& st = fx.shell->state();
    st.pool = 2;
    st.poolName.set("Amen Break");
    REQUIRE(fx.shell->open("instrument.menu"));
    auto t = texts(fx.settle());
    CHECK(has(t, "Amen Break"));
    CHECK(has(t, "03"));
    CHECK(has(t, "SMP"));
    CHECK(has(t, "PLAYBACK"));
    CHECK(has(t, "AMP ENVELOPE"));
    CHECK(has(t, "FX1 : NONE")); // the instrument's own FX (DESIGN-v2 §2b)
    CHECK(has(t, "FX2 : NONE"));
    CHECK(has(t, "LFO"));
    CHECK_FALSE(has(t, "LFO \xC2\xB7 COMING"));
    CHECK(st.fxInstrument == 2); // the FX pages opened from here edit instrument 03's FX
    CHECK(has(t, "BROWSE"));
    CHECK(has(t, "SAMPLING/EDIT"));
    CHECK(has(t, "PHRASES"));
    CHECK(has(t, "LIVE SAMPLING"));
    CHECK_FALSE(has(t, "MIXER")); // the track is the mixer channel
    CHECK_FALSE(has(t, "MOTION RECORD"));
    snapshot::writePpm(snapshot::render(fx.settle()), std::string(APP_ARTIFACT_DIR) + "/instrument-menu.ppm");
    // The cards open the instrument's pages: PLAYBACK (a second push opens the focused card).
    hal::ControlEvent turn {hal::ControlEvent::Kind::Turn, sp16::Control::Selector, 2};
    fx.shell->dispatch(turn, fx.now); // BROWSE → SAMPLING/EDIT → PLAYBACK (the rotary visits the header first)
    press(fx, sp16::Control::SelectorPush);
    CHECK(fx.shell->current().id == "track.playback");
    CHECK(has(texts(fx.settle()), "INSTRUMENT MENU")); // the breadcrumb: the way it came (P4)
    press(fx, sp16::Control::Back); // BACK: the INSTRUMENT MENU that opened it, not the old TRACK MENU
    CHECK(fx.shell->current().id == "instrument.menu");
    REQUIRE(fx.shell->open("channel.menu")); // a CHANNEL menu: the track's FX again
    fx.settle();
    CHECK(st.fxInstrument == -1);
    // A plug-in instrument: the PLUGIN card, LOAD into its slot.
    REQUIRE(fx.shell->open("instrument.menu"));
    st.poolPlugin = true;
    st.poolName.set("Synth");
    t = texts(fx.settle());
    CHECK(has(t, "PLUG"));
    CHECK(has(t, "PLUGIN"));
    CHECK(has(t, "LOAD"));
}

TEST_CASE("snapshot.tracker: OFF — SELECT push writes the note stop on an empty cell, else clears; the NOTE "
          "knob goes below the lowest note to OFF, then CUT; SHIFT + NOTE inserts / deletes (Developer 2026-12-08)",
          "[snapshot][tracker]")
{
    snapshot::ShellFixture fx;
    static gui::screens::TrackerView v;
    v = demoView();
    v.songMode = true;
    v.cells[0][0] = {};
    v.cells[0][1] = {};
    v.cells[0][1].kind = gui::screens::TrackerCellKind::Full;
    v.cells[0][1].note = 60;
    v.cells[0][1].velocity = 100;
    fx.views["tracker"] = &v;
    REQUIRE(fx.shell->open("track.tracker"));
    auto t = texts(fx.settle());
    CHECK(has(t, "PUSH = OFF / CLEAR  \xC2\xB7  OCT 4  \xC2\xB7  STEP 1"));
    press(fx, sp16::Control::SelectorPush); // EDIT off: a hint, nothing written
    CHECK_FALSE(sentStartsWith(fx, "trk.off"));
    CHECK_FALSE(sentStartsWith(fx, "trk.clear"));
    press(fx, sp16::Control::Rec); // EDIT
    fx.sent.clear();
    press(fx, sp16::Control::SelectorPush);
    CHECK(sentStartsWith(fx, "trk.off 0 0 0")); // the empty row 0: OFF; the cursor moves EDIT STEP on
    fx.sent.clear();
    press(fx, sp16::Control::SelectorPush);
    CHECK(sentStartsWith(fx, "trk.clear 0 1")); // row 1 holds a note: cleared, no OFF
    CHECK_FALSE(sentStartsWith(fx, "trk.off"));
    press(fx, sp16::Control::PadModeMute); // MUTE no longer writes OFF
    CHECK_FALSE(sentStartsWith(fx, "trk.off"));
    press(fx, sp16::Control::PadModeMute); // (unmute again)

    // The NOTE knob below the track's lowest note: OFF, then CUT.
    v.cells[0][1].note = v.tracks[0].noteMin;
    fx.sent.clear();
    hal::ControlEvent knob {hal::ControlEvent::Kind::Turn, sp16::Control::Knob3, -1};
    fx.shell->dispatch(knob, fx.now);
    CHECK(sentStartsWith(fx, "trk.off 0 1 0"));
    v.cells[0][1] = {};
    v.cells[0][1].note = -2; // the OFF it wrote
    fx.sent.clear();
    fx.shell->dispatch(knob, fx.now);
    CHECK(sentStartsWith(fx, "trk.off 0 1 1")); // CUT

    // SHIFT + NOTE: right inserts a cell at the cursor on its track, left deletes one (one command per detent).
    hal::ControlEvent shiftOn {hal::ControlEvent::Kind::Press, sp16::Control::Shift, 0};
    hal::ControlEvent shiftOff {hal::ControlEvent::Kind::Release, sp16::Control::Shift, 0};
    fx.shell->dispatch(shiftOn, fx.now);
    fx.sent.clear();
    fx.shell->dispatch({hal::ControlEvent::Kind::Turn, sp16::Control::Knob3, 2}, fx.now);
    CHECK(std::count_if(fx.sent.begin(), fx.sent.end(), [](const std::string& s) { return s.rfind("trk.insertRow 0 1", 0) == 0; }) == 2);
    fx.sent.clear();
    fx.shell->dispatch({hal::ControlEvent::Kind::Turn, sp16::Control::Knob3, -1}, fx.now);
    CHECK(sentStartsWith(fx, "trk.deleteRow 0 1"));
    CHECK_FALSE(sentStartsWith(fx, "trk.off"));
    fx.shell->dispatch(shiftOff, fx.now);
}

TEST_CASE("snapshot.tracker: SHIFT + VIEW knob — the toast names the pattern selected, as the knob does "
          "(Developer 2026-12-12: toast said PATTERN 02 while the knob said 01)",
          "[snapshot][tracker]")
{
    snapshot::ShellFixture fx;
    static gui::screens::TrackerView v;
    v = demoView();
    v.songMode = true;
    v.songPattern = 0;
    fx.views["tracker"] = &v;
    fx.onCommand = [](const gui::UiCommand& c) { // the app: trk.pattern changes the view before the screen reads it
        if (c.id == "trk.pattern")
            v.songPattern = c.a;
    };
    REQUIRE(fx.shell->open("track.tracker"));
    fx.settle();
    fx.shell->dispatch({hal::ControlEvent::Kind::Press, sp16::Control::Shift, 0}, fx.now);
    fx.shell->dispatch({hal::ControlEvent::Kind::Turn, sp16::Control::Knob6, 1}, fx.now);
    fx.shell->dispatch({hal::ControlEvent::Kind::Release, sp16::Control::Shift, 0}, fx.now);
    CHECK(sentStartsWith(fx, "trk.pattern 1 "));
    auto t = texts(fx.settle());
    CHECK(has(t, "PATTERN 01"));
    CHECK_FALSE(has(t, "PATTERN 02"));
}

TEST_CASE("snapshot.tracker: MUTE — a tap mutes / unmutes the cursor's track, held + pad n track n (Developer 2026-12-08)",
          "[snapshot][tracker]")
{
    snapshot::ShellFixture fx;
    static gui::screens::TrackerView v;
    v = demoView();
    v.songMode = true;
    fx.views["tracker"] = &v;
    REQUIRE(fx.shell->open("track.tracker"));
    fx.settle();
    auto muted = [&](int track) { return fx.values.get("track.mute", fx.shell->state().trackScope(track)) >= 0.5f; };
    REQUIRE(fx.values.spec("track.mute") != nullptr);
    turnTrack(fx, 1); // the cursor on track 2
    press(fx, sp16::Control::PadModeMute);
    CHECK(muted(2));
    CHECK_FALSE(muted(1));
    press(fx, sp16::Control::PadModeMute);
    CHECK_FALSE(muted(2));
    // Held: pad 5 mutes track 5 and does not sound; the release is no tap.
    fx.sent.clear();
    hal::ControlEvent m {hal::ControlEvent::Kind::Press, sp16::Control::PadModeMute, 0};
    fx.shell->dispatch(m, fx.now);
    press(fx, sp16::pad(5), 100);
    m.kind = hal::ControlEvent::Kind::Release;
    fx.shell->dispatch(m, fx.now);
    CHECK(muted(5));
    CHECK_FALSE(muted(2));
    CHECK_FALSE(sentStartsWith(fx, "trk.audition"));
    // A muted track's header says so.
    v.tracks[4].muted = true;
    CHECK(has(texts(fx.settle()), "05 MUTE"));
}

TEST_CASE("snapshot.channel: in tracker mode the MIXER opens a track's CHANNEL menu — its own FX1 / FX2 and MIXER "
          "(DESIGN-v2 §2b)",
          "[snapshot][tracker]")
{
    snapshot::ShellFixture fx;
    auto& st = fx.shell->state();
    st.fxInstrument = 4; // left over from an INSTRUMENT MENU visit
    REQUIRE(fx.shell->open("mixer"));
    fx.settle();
    press(fx, sp16::Control::SelectorPush); // SELECT push: the selected channel's CHANNEL menu
    REQUIRE(fx.shell->current().id == "channel.menu");
    auto t = texts(fx.settle());
    CHECK(has(t, "FX1 : NONE"));
    CHECK(has(t, "FX2 : NONE"));
    CHECK(has(t, "MIXER"));
    CHECK_FALSE(has(t, "PLAYBACK")); // no sounds on a channel
    CHECK_FALSE(has(t, "BROWSE"));
    CHECK(st.fxInstrument == -1); // its FX pages edit the track's FX
    snapshot::writePpm(snapshot::render(fx.settle()), std::string(APP_ARTIFACT_DIR) + "/channel-menu.ppm");
    press(fx, sp16::Control::Back);
    CHECK(fx.shell->current().id == "mixer");
    // The chip: the first tap selects the channel, a second opens its CHANNEL menu.
    const auto chip = gui::ChannelStrip::chipRect(5);
    auto tap = [&] {
        const auto lx = static_cast<std::int16_t>(std::lround((chip.x + chip.w / 2) / gui::touch::kToCanvas));
        const auto ly = static_cast<std::int16_t>(std::lround((chip.y + chip.h / 2) / gui::touch::kToCanvas));
        for (const auto phase : {gui::touch::kDown, gui::touch::kUp})
        {
            hal::ControlEvent e {hal::ControlEvent::Kind::Touch, sp16::Control::Screen, phase, 0, 0, lx, ly};
            fx.shell->dispatch(e, fx.now);
        }
    };
    tap();
    CHECK(st.selectedTrack == 5);
    CHECK(fx.shell->current().id == "mixer");
    tap();
    CHECK(fx.shell->current().id == "channel.menu");
}

TEST_CASE("snapshot.tracker: track names in the headers; a tap on the selected track's header opens its CHANNEL menu; "
          "no BACK on the tracker (Developer 2026-12-08)",
          "[snapshot][tracker]")
{
    snapshot::ShellFixture fx;
    static gui::screens::TrackerView v;
    v = demoView();
    v.songMode = true;
    fx.views["tracker"] = &v;
    fx.shell->state().tracks[0].ownName = "KICKS";
    REQUIRE(fx.shell->open("track.tracker"));
    CHECK(has(texts(fx.settle()), "01 KICKS"));
    auto tap = [&](float x, float y) {
        const auto lx = static_cast<std::int16_t>(std::lround(x / gui::touch::kToCanvas));
        const auto ly = static_cast<std::int16_t>(std::lround(y / gui::touch::kToCanvas));
        for (const auto phase : {gui::touch::kDown, gui::touch::kUp})
        {
            hal::ControlEvent e {hal::ControlEvent::Kind::Touch, sp16::Control::Screen, phase, 0, 0, lx, ly};
            fx.shell->dispatch(e, fx.now);
        }
        fx.settle();
    };
    // Slot A on the tracker (the top screen) is PROJECT, not a BACK that goes nowhere.
    namespace L = gui::layout;
    tap(L::slotA.x + L::slotA.w / 2, L::slotA.y + L::slotA.h / 2);
    CHECK(fx.shell->current().id == "project");
    press(fx, sp16::Control::Back);
    fx.settle();
    REQUIRE(fx.shell->current().id == "track.tracker");
    // The header of the selected track (track 1): its CHANNEL menu.
    tap(16 + 40 + 4 + 10, L::contentTop + 10);
    CHECK(fx.shell->current().id == "channel.menu");
}

TEST_CASE("snapshot.arranger: the song's order list — positions and their patterns, the playing one; NEW / CLONE / "
          "REPEAT / DELETE; SELECT push edits on TRACKER; the knobs; reached from the context bar and the menu "
          "(DESIGN-v2 §2c)",
          "[snapshot][tracker][arranger]")
{
    snapshot::ShellFixture fx;
    static gui::screens::ArrangerView a;
    a = {};
    a.count = 3;
    a.implicit = false;
    a.pattern[0] = 0, a.pattern[1] = 3, a.pattern[2] = 0;
    a.rows[0] = 64, a.rows[1] = 32, a.rows[2] = 64;
    a.hasNotes[0] = 1, a.hasNotes[1] = 1;
    a.playingPos = 1;
    a.playRow = 7;
    a.editedPattern = 3;
    fx.views["arranger"] = &a;
    static gui::screens::TrackerView v;
    v = demoView();
    v.songMode = true;
    fx.views["tracker"] = &v;
    auto tap = [&](float x, float y) {
        const auto lx = static_cast<std::int16_t>(std::lround(x / gui::touch::kToCanvas));
        const auto ly = static_cast<std::int16_t>(std::lround(y / gui::touch::kToCanvas));
        for (const auto phase : {gui::touch::kDown, gui::touch::kUp})
        {
            hal::ControlEvent e {hal::ControlEvent::Kind::Touch, sp16::Control::Screen, phase, 0, 0, lx, ly};
            fx.shell->dispatch(e, fx.now);
        }
        fx.settle();
    };
    namespace L = gui::layout;
    // From TRACKER: a tap on the context bar's readout (POS · PAT · ROW) opens it.
    REQUIRE(fx.shell->open("track.tracker"));
    fx.settle();
    tap(L::slotD.x + L::slotD.w / 2, L::slotD.y + L::slotD.h / 2);
    REQUIRE(fx.shell->current().id == "track.arranger");
    auto t = texts(fx.settle());
    CHECK(has(t, "03"));            // the list: the pattern's number, no "PAT" (Developer 2026-12-12)
    CHECK(has(t, "07 / 32"));      // the playing position counts its rows
    CHECK(has(t, "EDIT"));         // the pattern TRACKER edits
    CHECK(has(t, "ARRANGER"));     // its menu button
    CHECK(has(t, "POSITION 01  \xC2\xB7  PATTERN 03")); // the cursor starts on the playing position

    // The rail: NEW / CLONE / REPEAT after the cursor, DELETE the cursor's position.
    fx.sent.clear();
    tap(L::railItemOf(0, 6).x + 20, L::railItemOf(0, 6).y + 20);
    CHECK(sentStartsWith(fx, "arr.op 0 1"));
    fx.sent.clear();
    tap(L::railItemOf(3, 6).x + 20, L::railItemOf(3, 6).y + 20);
    CHECK(sentStartsWith(fx, "arr.op 3 "));
    // The knobs: PATTERN, ROWS (a beat per detent; LPB 4), LPB, MOVE.
    fx.sent.clear();
    fx.shell->dispatch({hal::ControlEvent::Kind::Turn, sp16::Control::Selector, -1}, fx.now); // the cursor to 00
    fx.shell->dispatch({hal::ControlEvent::Kind::Turn, sp16::Control::Knob2, 2}, fx.now);
    CHECK(sentStartsWith(fx, "arr.pattern 0 2"));
    fx.shell->dispatch({hal::ControlEvent::Kind::Turn, sp16::Control::Knob3, -1}, fx.now);
    CHECK(sentStartsWith(fx, "arr.rows 0 60"));
    fx.shell->dispatch({hal::ControlEvent::Kind::Turn, sp16::Control::Knob4, 4}, fx.now);
    CHECK(sentStartsWith(fx, "arr.lpb 8"));
    fx.shell->dispatch({hal::ControlEvent::Kind::Turn, sp16::Control::Knob5, 1}, fx.now);
    CHECK(sentStartsWith(fx, "arr.op 5 0"));
    // SELECT push: that position's pattern on TRACKER.
    fx.sent.clear();
    press(fx, sp16::Control::SelectorPush);
    CHECK(sentStartsWith(fx, "trk.pattern "));
    CHECK(fx.shell->current().id == "track.tracker");
}

TEST_CASE("snapshot.arranger: pattern NAME (keyboard) and COLOUR (knob 6) on the list, the info and TRACKER's footer; "
          "MODE switches ARRANGEMENT <-> LIVE (Developer 2026-12-11)",
          "[snapshot][tracker][arranger]")
{
    snapshot::ShellFixture fx;
    static gui::screens::ArrangerView a;
    a = {};
    a.count = 2;
    a.implicit = false;
    a.pattern[0] = 0, a.pattern[1] = 3;
    a.rows[0] = 64, a.rows[1] = 32;
    a.hasNotes[0] = 1, a.hasNotes[1] = 1;
    a.colour[1] = 0x3A7FD0; // a colour from the picker (0xRRGGBB, Developer 2026-12-12)
    std::snprintf(a.name[1].data(), a.name[1].size(), "Chorus");
    fx.views["arranger"] = &a;
    static gui::screens::TrackerView v;
    v = demoView();
    v.songMode = true;
    fx.views["tracker"] = &v;
    REQUIRE(fx.shell->open("track.arranger"));
    auto t = texts(fx.settle());
    CHECK(has(t, "Chorus"));
    CHECK(has(t, "MODE  ARRANGEMENT"));
    CHECK(has(t, "ARRANGEMENT")); // the MODE rail's value
    CHECK(has(t, "NAME"));
    CHECK(has(t, "COLOUR"));
    snapshot::writePpm(snapshot::render(fx.settle()), std::string(APP_ARTIFACT_DIR) + "/arranger-named.ppm");

    // COLOUR (knob 6) on the cursor's pattern: position 00 plays PAT 00 (no colour) → track colour 01, as 0xRRGGBB.
    fx.sent.clear();
    fx.shell->dispatch({hal::ControlEvent::Kind::Turn, sp16::Control::Knob6, 1}, fx.now);
    CHECK(sentStartsWith(fx, "arr.colour 0 " + std::to_string(gui::theme::trackColour(1) & 0x00FFFFFFu) + " 0"));
    // NAME (the info panel's button): the keyboard dialog; OK names the cursor's pattern.
    fx.shell->dispatch({hal::ControlEvent::Kind::Turn, sp16::Control::Selector, 1}, fx.now); // position 01 (PAT 03)
    namespace L = gui::layout;
    auto tap = [&](float x, float y) {
        const auto lx = static_cast<std::int16_t>(std::lround(x / gui::touch::kToCanvas));
        const auto ly = static_cast<std::int16_t>(std::lround(y / gui::touch::kToCanvas));
        for (const auto phase : {gui::touch::kDown, gui::touch::kUp})
            fx.shell->dispatch({hal::ControlEvent::Kind::Touch, sp16::Control::Screen, phase, 0, 0, lx, ly}, fx.now);
        fx.settle();
    };
    tap(776 + 150 + 40, L::contentTop + 38 + 18); // the info panel's NAME button (0.3.0: the rail has LOOP)
    t = texts(fx.settle());
    CHECK(has(t, "PATTERN NAME"));
    CHECK(has(t, "PATTERN 03"));
    // MODE (rail 6): LIVE looping the cursor's pattern; then back.
    press(fx, sp16::Control::Back); // BACK cancels the dialog
    CHECK_FALSE(has(texts(fx.settle()), "PATTERN NAME"));
    REQUIRE(fx.shell->current().id == "track.arranger");
    fx.sent.clear();
    tap(L::railItemOf(5, 6).x + 20, L::railItemOf(5, 6).y + 20);
    CHECK(sentStartsWith(fx, "trk.queue 3 "));
    a.live = 3;
    a.queued = -2;
    t = texts(fx.settle());
    CHECK(has(t, "MODE  LIVE  \xC2\xB7  PAT 03 loops"));
    fx.sent.clear();
    tap(L::railItemOf(5, 6).x + 20, L::railItemOf(5, 6).y + 20);
    CHECK(sentStartsWith(fx, "trk.queue -1 "));

    // TRACKER's footer: the pattern edited with its name.
    v.songPattern = 3;
    v.songPatternColour = 0x3A7FD0;
    std::snprintf(v.songPatternName.data(), v.songPatternName.size(), "Chorus");
    REQUIRE(fx.shell->open("track.tracker"));
    CHECK(has(texts(fx.settle()), "PAT 03  Chorus"));
}

TEST_CASE("snapshot.arranger: LOOP on the rail (SHIFT extends), the loop bracket and line, the readout's LOOP tag; "
          "SHIFT + SELECT push / SHIFT + tap JUMP; START while stopped (0.3.0)",
          "[snapshot][tracker][arranger]")
{
    snapshot::ShellFixture fx;
    static gui::screens::ArrangerView a;
    a = {};
    a.count = 5;
    a.implicit = false;
    for (int i = 0; i < 5; ++i)
    {
        a.pattern[static_cast<std::size_t>(i)] = static_cast<std::int16_t>(i);
        a.rows[static_cast<std::size_t>(i)] = 64;
        a.hasNotes[static_cast<std::size_t>(i)] = 1;
    }
    fx.views["arranger"] = &a;
    REQUIRE(fx.shell->open("track.arranger"));
    auto t = texts(fx.settle());
    CHECK(has(t, "LOOP"));      // the rail item …
    CHECK(has(t, "OFF"));       // … its value
    CHECK(has(t, "LOOP  OFF")); // the info line
    namespace L = gui::layout;
    auto tap = [&](float x, float y) {
        const auto lx = static_cast<std::int16_t>(std::lround(x / gui::touch::kToCanvas));
        const auto ly = static_cast<std::int16_t>(std::lround(y / gui::touch::kToCanvas));
        for (const auto phase : {gui::touch::kDown, gui::touch::kUp})
            fx.shell->dispatch({hal::ControlEvent::Kind::Touch, sp16::Control::Screen, phase, 0, 0, lx, ly}, fx.now);
        fx.settle();
    };
    hal::ControlEvent shiftOn {hal::ControlEvent::Kind::Press, sp16::Control::Shift, 0};
    hal::ControlEvent shiftOff {hal::ControlEvent::Kind::Release, sp16::Control::Shift, 0};
    const auto loopRail = L::railItemOf(4, 6);
    // LOOP at the cursor (position 01); SHIFT + LOOP at 03 extends it.
    fx.shell->dispatch({hal::ControlEvent::Kind::Turn, sp16::Control::Selector, 1}, fx.now);
    fx.sent.clear();
    tap(loopRail.x + 20, loopRail.y + 20);
    CHECK(sentStartsWith(fx, "arr.loop 1 0"));
    a.loopStart = a.loopEnd = 1;
    fx.shell->dispatch({hal::ControlEvent::Kind::Turn, sp16::Control::Selector, 2}, fx.now);
    fx.shell->dispatch(shiftOn, fx.now);
    fx.sent.clear();
    tap(loopRail.x + 20, loopRail.y + 20);
    fx.shell->dispatch(shiftOff, fx.now);
    CHECK(sentStartsWith(fx, "arr.loop 3 1"));
    a.loopEnd = 3;
    t = texts(fx.settle());
    CHECK(has(t, "01\xE2\x80\x93" "03"));                                     // the rail value
    CHECK(has(t, "LOOP  01\xE2\x80\x93" "03  (these positions repeat)")); // the info line
    snapshot::writePpm(snapshot::render(fx.settle()), std::string(APP_ARTIFACT_DIR) + "/arranger-loop.ppm");

    // SHIFT + SELECT push: JUMP to the cursor's position (not an edit on TRACKER).
    fx.shell->dispatch(shiftOn, fx.now);
    fx.sent.clear();
    press(fx, sp16::Control::SelectorPush);
    CHECK(sentStartsWith(fx, "arr.jump 3 "));
    CHECK(fx.shell->current().id == "track.arranger");
    // SHIFT + a tap on a row: JUMP there.
    fx.sent.clear();
    tap(300, L::contentTop + 28 + 26 * 2 + 13); // position 02
    fx.shell->dispatch(shiftOff, fx.now);
    CHECK(sentStartsWith(fx, "arr.jump 2 "));
    a.cuePos = 2; // stopped: PLAY starts there
    CHECK(has(texts(fx.settle()), "START"));
    // LIVE mode: no JUMP.
    a.live = 2;
    fx.shell->dispatch(shiftOn, fx.now);
    fx.sent.clear();
    press(fx, sp16::Control::SelectorPush);
    fx.shell->dispatch(shiftOff, fx.now);
    CHECK_FALSE(sentStartsWith(fx, "arr.jump"));
}

TEST_CASE("snapshot.context bar: the readout shows LOOP 02–05 in place of its POS · PAT · ROW caption (ARRANGER LOOP, 0.3.0)", "[snapshot][tracker][arranger]")
{
    snapshot::ShellFixture fx;
    static gui::screens::TrackerView v;
    v = demoView();
    v.songMode = true;
    fx.views["tracker"] = &v;
    REQUIRE(fx.shell->open("track.tracker"));
    fx.shell->state().positionCaption = "POS \xC2\xB7 PAT \xC2\xB7 ROW";
    fx.shell->state().positionTag.set("LOOP 02\xE2\x80\x93" "05");
    fx.shell->state().position.set("03\xC2\xB7" "07\xC2\xB7" "12");
    const auto t = texts(fx.settle());
    CHECK(has(t, "LOOP 02\xE2\x80\x93" "05"));
    CHECK_FALSE(has(t, "POS \xC2\xB7 PAT \xC2\xB7 ROW"));
    snapshot::writePpm(snapshot::render(fx.settle()), std::string(APP_ARTIFACT_DIR) + "/context-loop-tag.ppm");
}

TEST_CASE("snapshot.arranger: the COLOUR button opens the colour picker — any colour, RECENT colours, OK / NONE / "
          "CANCEL (Developer 2026-12-12)",
          "[snapshot][tracker][arranger]")
{
    snapshot::ShellFixture fx;
    static gui::screens::ArrangerView a;
    a = {};
    a.count = 2;
    a.implicit = false;
    a.pattern[0] = 0, a.pattern[1] = 3;
    a.rows[0] = 64, a.rows[1] = 32;
    a.hasNotes[0] = 1, a.hasNotes[1] = 1;
    a.colour[1] = 0x3A7FD0;
    std::snprintf(a.name[1].data(), a.name[1].size(), "Chorus");
    a.recent = {0xFF8000, 0x20C060, 0xC02080};
    a.recentCount = 3;
    fx.views["arranger"] = &a;
    namespace L = gui::layout;
    auto tap = [&](float x, float y) {
        const auto lx = static_cast<std::int16_t>(std::lround(x / gui::touch::kToCanvas));
        const auto ly = static_cast<std::int16_t>(std::lround(y / gui::touch::kToCanvas));
        for (const auto phase : {gui::touch::kDown, gui::touch::kUp})
            fx.shell->dispatch({hal::ControlEvent::Kind::Touch, sp16::Control::Screen, phase, 0, 0, lx, ly}, fx.now);
        fx.settle();
    };
    const float buttonX = 776 + 70, buttonY = L::contentTop + 56; // the info panel's COLOUR button
    REQUIRE(fx.shell->open("track.arranger"));
    fx.shell->dispatch({hal::ControlEvent::Kind::Turn, sp16::Control::Selector, 1}, fx.now); // position 01 (PAT 03)
    fx.settle();
    tap(buttonX, buttonY);
    REQUIRE(fx.shell->current().id == "track.patternColour");
    auto t = texts(fx.settle());
    CHECK(has(t, "PATTERN COLOUR"));
    CHECK(has(t, "PATTERN 03"));
    CHECK(has(t, "#3A7FD0")); // starts on the pattern's colour
    CHECK(has(t, "WAS"));
    CHECK(has(t, "RECENT"));
    CHECK(has(t, "HUE"));
    snapshot::writePpm(snapshot::render(fx.settle()), std::string(APP_ARTIFACT_DIR) + "/pattern-colour.ppm");

    // The knobs: HUE 5° per detent (SHIFT: 1°).
    fx.shell->dispatch({hal::ControlEvent::Kind::Turn, sp16::Control::Knob1, 2}, fx.now);
    CHECK_FALSE(has(texts(fx.settle()), "#3A7FD0"));
    // SELECT turn: the recent colours, newest first; push = OK (from the picker: c = 1), back to ARRANGER.
    fx.shell->dispatch({hal::ControlEvent::Kind::Turn, sp16::Control::Selector, 1}, fx.now);
    CHECK(has(texts(fx.settle()), "#FF8000"));
    fx.sent.clear();
    press(fx, sp16::Control::SelectorPush);
    CHECK(sentStartsWith(fx, "arr.colour 3 " + std::to_string(0xFF8000) + " 1"));
    CHECK(fx.shell->current().id == "track.arranger");

    // Back on ARRANGER the cursor stays on the pattern coloured (position 01); a tap on a RECENT swatch, then OK.
    CHECK(has(texts(fx.settle()), "POSITION 01  \xC2\xB7  PATTERN 03"));
    tap(buttonX, buttonY);
    REQUIRE(fx.shell->current().id == "track.patternColour");
    tap(340 + 68 + 28, L::contentTop + 360 + 28); // RECENT 2
    CHECK(has(texts(fx.settle()), "#20C060"));
    fx.sent.clear();
    tap(L::railItemOf(0, 3).x + 20, L::railItemOf(0, 3).y + 20); // OK
    CHECK(sentStartsWith(fx, "arr.colour 3 " + std::to_string(0x20C060) + " 1"));
    // NONE clears it; CANCEL (and BACK) send nothing.
    tap(buttonX, buttonY);
    fx.sent.clear();
    tap(L::railItemOf(1, 3).x + 20, L::railItemOf(1, 3).y + 20);
    CHECK(sentStartsWith(fx, "arr.colour 3 -1 0"));
    CHECK(fx.shell->current().id == "track.arranger");
    tap(buttonX, buttonY);
    fx.sent.clear();
    tap(L::railItemOf(2, 3).x + 20, L::railItemOf(2, 3).y + 20);
    CHECK(fx.sent.empty());
    CHECK(fx.shell->current().id == "track.arranger");
}

TEST_CASE("snapshot.tracker: the track box names the cursor's track in its colour (no sample badges); a tap opens its "
          "CHANNEL menu (Developer 2026-12-09)",
          "[snapshot][tracker]")
{
    snapshot::ShellFixture fx;
    static gui::screens::TrackerView v;
    v = demoView();
    v.songMode = true;
    fx.views["tracker"] = &v;
    fx.shell->state().tracks[0].ownName = "KICKS";
    REQUIRE(fx.shell->open("track.tracker"));
    auto t = texts(fx.settle());
    CHECK(has(t, "KICKS"));
    CHECK_FALSE(has(t, "SMPL"));
    CHECK_FALSE(has(t, "No sample"));
    turnTrack(fx, 1); // track 2: no name of its own
    t = texts(fx.settle());
    CHECK(has(t, "TRACK 02"));
    fx.shell->state().tracks[1].muted = true;
    CHECK(has(texts(fx.settle()), "MUTED"));
    namespace L = gui::layout;
    const auto lx = static_cast<std::int16_t>(std::lround((L::slotE.x + L::slotE.w / 2) / gui::touch::kToCanvas));
    const auto ly = static_cast<std::int16_t>(std::lround((L::slotE.y + L::slotE.h / 2) / gui::touch::kToCanvas));
    for (const auto phase : {gui::touch::kDown, gui::touch::kUp})
    {
        hal::ControlEvent e {hal::ControlEvent::Kind::Touch, sp16::Control::Screen, phase, 0, 0, lx, ly};
        fx.shell->dispatch(e, fx.now);
    }
    fx.settle();
    CHECK(fx.shell->current().id == "channel.menu");
}

TEST_CASE("snapshot.tracker: a tap on the strip's tab swaps to the PATTERN knob page — PATTERN · ROWS · LPB · COLOUR "
          "(Developer 2026-12-12: rows and LPB on the pattern screen)",
          "[snapshot][tracker]")
{
    snapshot::ShellFixture fx;
    static gui::screens::TrackerView v;
    v = demoView();
    v.songMode = true;
    v.songPattern = 3;
    v.lpb = 4;
    fx.views["tracker"] = &v;
    REQUIRE(fx.shell->open("track.tracker"));
    auto t = texts(fx.settle());
    CHECK(has(t, "TRACKER  1/2"));
    CHECK(has(t, "NOTE"));
    auto tapTab = [&] {
        namespace L = gui::layout;
        const auto lx = static_cast<std::int16_t>(std::lround(40 / gui::touch::kToCanvas));
        const auto ly = static_cast<std::int16_t>(std::lround((L::stripY + 12) / gui::touch::kToCanvas));
        for (const auto phase : {gui::touch::kDown, gui::touch::kUp})
        {
            hal::ControlEvent e {hal::ControlEvent::Kind::Touch, sp16::Control::Screen, phase, 0, 0, lx, ly};
            fx.shell->dispatch(e, fx.now);
        }
        return texts(fx.settle());
    };
    t = tapTab();
    CHECK(has(t, "PATTERN  2/2"));
    CHECK(has(t, "ROWS"));
    CHECK(has(t, "LPB"));
    CHECK(has(t, "32")); // the pattern's rows
    CHECK(has(t, "NONE")); // no colour
    // Knob 2 = ROWS: a beat (LPB rows) per detent; SHIFT: one row. Knob 3 = LPB.
    fx.shell->dispatch({hal::ControlEvent::Kind::Turn, sp16::Control::Knob2, 1}, fx.now);
    CHECK(sentStartsWith(fx, "arr.rows 3 36 "));
    fx.shell->dispatch({hal::ControlEvent::Kind::Press, sp16::Control::Shift, 0}, fx.now);
    fx.shell->dispatch({hal::ControlEvent::Kind::Turn, sp16::Control::Knob2, -1}, fx.now);
    fx.shell->dispatch({hal::ControlEvent::Kind::Release, sp16::Control::Shift, 0}, fx.now);
    CHECK(sentStartsWith(fx, "arr.rows 3 31 "));
    fx.shell->dispatch({hal::ControlEvent::Kind::Turn, sp16::Control::Knob3, 2}, fx.now);
    CHECK(sentStartsWith(fx, "arr.lpb 6 "));
    fx.shell->dispatch({hal::ControlEvent::Kind::Turn, sp16::Control::Knob1, 1}, fx.now);
    CHECK(sentStartsWith(fx, "trk.pattern 4 "));
    // Again: back to the notes page.
    t = tapTab();
    CHECK(has(t, "TRACKER  1/2"));
    CHECK(has(t, "NOTE"));
}

TEST_CASE("snapshot.tracker: an instrument's ENTRY VEL replaces the pad's velocity — in the note written and the one heard "
          "(Developer 2026-12-12: 'quite often I just want the velocity to be 127')",
          "[snapshot][tracker]")
{
    snapshot::ShellFixture fx;
    static gui::screens::TrackerView v;
    v = demoView();
    v.songMode = true;
    v.instrumentPlay[0].entryVelocity = 127;
    fx.views["tracker"] = &v;
    REQUIRE(fx.shell->open("track.tracker"));
    fx.settle();
    fx.shell->dispatch({hal::ControlEvent::Kind::Press, sp16::Control::Rec, 0}, fx.now); // EDIT on
    fx.shell->dispatch({hal::ControlEvent::Kind::Press, sp16::pad(5), 40}, fx.now); // a soft hit
    constexpr int ins = (0 + 2) << 8;
    const auto& s = fx.sent;
    CHECK(std::find(s.begin(), s.end(), "trk.note 0 " + std::to_string(ins) + " " + std::to_string(64 | 127 << 8)) != s.end());
    CHECK(std::find(s.begin(), s.end(), "trk.audition 0 " + std::to_string(64 | ins) + " " + std::to_string(127 | 1 << 16)) != s.end());
    // PADS (0): the pad's velocity again.
    v.instrumentPlay[0].entryVelocity = 0;
    fx.shell->dispatch({hal::ControlEvent::Kind::Press, sp16::pad(6), 40}, fx.now);
    CHECK(std::find(s.begin(), s.end(), "trk.audition 0 " + std::to_string(65 | ins) + " " + std::to_string(40 | 1 << 16)) != s.end());
}

TEST_CASE("snapshot.tracker: SHIFT + SELECT push moves the field NOTE → VEL → VOL → FX; knob 4 writes VOL on any "
          "cell, knob 3 / 4 the FX command (Wxx = SEND AMOUNT) and its value; push clears the field "
          "(Developer 2026-12-12)",
          "[snapshot][tracker]")
{
    snapshot::ShellFixture fx;
    static gui::screens::TrackerView v;
    v = demoView();
    v.songMode = true;
    v.cells[0][1].level = 0x40; // a VOL alone on row 1
    v.cells[0][1].fxCommand = 'W';
    v.cells[0][1].fxParam = 0x80;
    fx.views["tracker"] = &v;
    REQUIRE(fx.shell->open("track.tracker"));
    auto t = texts(fx.settle());
    CHECK(has(t, "40")); // the VOL shown on a row without a note
    CHECK(has(t, "W80"));
    auto push = [&](bool shift) {
        if (shift)
            fx.shell->dispatch({hal::ControlEvent::Kind::Press, sp16::Control::Shift, 0}, fx.now);
        fx.shell->dispatch({hal::ControlEvent::Kind::Press, sp16::Control::SelectorPush, 0}, fx.now);
        if (shift)
            fx.shell->dispatch({hal::ControlEvent::Kind::Release, sp16::Control::Shift, 0}, fx.now);
        return texts(fx.settle());
    };
    fx.shell->dispatch({hal::ControlEvent::Kind::Press, sp16::Control::Rec, 0}, fx.now); // EDIT on
    push(true);           // VEL
    t = push(true);       // VOL
    CHECK(has(t, "VOL"));
    fx.shell->dispatch({hal::ControlEvent::Kind::Turn, sp16::Control::Knob4, -1}, fx.now); // row 0 has no VOL: from 80
    CHECK(sentStartsWith(fx, "trk.level 0 0 124"));
    t = push(true);       // FX
    CHECK(has(t, "FX CMD"));
    CHECK(has(t, "FX VALUE"));
    fx.shell->dispatch({hal::ControlEvent::Kind::Turn, sp16::Control::Knob4, 2}, fx.now); // no command: W
    CHECK(sentStartsWith(fx, "trk.fx 0 0 " + std::to_string('W' << 8 | 8)));
    fx.shell->dispatch({hal::ControlEvent::Kind::Turn, sp16::Control::Knob3, 1}, fx.now); // none → S
    CHECK(sentStartsWith(fx, "trk.fx 0 0 " + std::to_string('S' << 8)));
    // Row 1: SELECT push on the FX field clears the FX only.
    fx.shell->dispatch({hal::ControlEvent::Kind::Turn, sp16::Control::Knob1, 1}, fx.now);
    push(false);
    CHECK(sentStartsWith(fx, "trk.fx 0 1 0"));
    t = push(true);       // back to NOTE
    CHECK(has(t, "NOTE"));
}

TEST_CASE("snapshot.tracker: ROW DIRECTION CW = UP — the ROW knob and SELECT move up the rows on a clockwise turn "
          "(0.2.1, Developer 2026-12-12: up should go up the page)",
          "[snapshot][tracker]")
{
    snapshot::ShellFixture fx;
    fx.views["tracker"] = &demoView();
    REQUIRE(fx.shell->open("track.tracker"));
    fx.settle();
    auto turn = [&](hal::Control c, int v) {
        fx.shell->dispatch({hal::ControlEvent::Kind::Turn, c, static_cast<std::int16_t>(v)}, fx.now);
        return texts(fx.settle());
    };
    turn(sp16::Control::Knob1, 5); // CW = DOWN (default): row 05
    REQUIRE(fx.values.spec("tracker.rowDirection") != nullptr);
    fx.values.set("tracker.rowDirection", 0, 1.0f); // CW = UP
    turn(sp16::Control::Knob1, 2);                  // up two rows: 03
    turn(sp16::Control::Selector, 1);               // and one more: 02
    // Where a pad writes tells the row: EDIT on, pad 1 → trk.note on row 02 (b = row | INS bits).
    fx.shell->dispatch({hal::ControlEvent::Kind::Press, sp16::Control::Rec, 0}, fx.now);
    fx.shell->dispatch({hal::ControlEvent::Kind::Press, sp16::pad(1), 100}, fx.now);
    CHECK(sentStartsWith(fx, "trk.note 0 " + std::to_string(2 | (0 + 2) << 8) + " "));
}

TEST_CASE("snapshot.tracker: the tracker keyboard — note keys over two octaves write and sound, the cursor keys move, "
          "` writes OFF, octave / edit step keys (0.2.2, Developer 2026-12-12)",
          "[snapshot][tracker][keyboard]")
{
    snapshot::ShellFixture fx;
    static gui::screens::TrackerView v;
    v = demoView();
    v.songMode = true;
    v.tracks[0].noteMax = v.tracks[1].noteMax = 119; // song tracks: every note
    fx.views["tracker"] = &v;
    REQUIRE(fx.shell->open("track.tracker"));
    fx.settle();
    using K = hal::ControlEvent::Kind;
    auto key = [&](hal::Control c, int value = 100) {
        fx.shell->dispatch({K::Press, c, static_cast<std::int16_t>(value)}, fx.now);
        fx.shell->dispatch({K::Release, c, 0}, fx.now);
        fx.settle();
    };
    constexpr int ins = (0 + 2) << 8;
    fx.shell->dispatch({K::Press, sp16::Control::Rec, 0}, fx.now); // EDIT on (Esc on the keyboard)
    key(sp16::Control::ExtNote1); // Z: C of OCT 4 = 60 at row 0
    CHECK(sentStartsWith(fx, "trk.note 0 " + std::to_string(0 | ins) + " " + std::to_string(60 | 100 << 8)));
    CHECK(sentStartsWith(fx, "trk.audition 0 " + std::to_string(60 | ins) + " " + std::to_string(100 | 1 << 16)));
    key(sp16::Control::ExtNote32); // ]: 31 semitones up = 91, on row 1 (EDIT STEP 1)
    CHECK(sentStartsWith(fx, "trk.note 0 " + std::to_string(1 | ins) + " " + std::to_string(91 | 100 << 8)));
    key(sp16::Control::ExtRowUp); // back to row 1… then up: row 1
    key(sp16::Control::ExtNoteOff); // ` = OFF at row 1
    CHECK(sentStartsWith(fx, "trk.off 0 1 0"));
    key(sp16::Control::ExtPageDown); // 16 rows down: 18 (row 2 after OFF + 16)
    key(sp16::Control::ExtTrackNext); // track 02
    CHECK(fx.shell->state().selectedTrack == 2);
    key(sp16::Control::ExtOctaveUp);
    CHECK(fx.values.get("tracker.octave", 0) == 5.0f);
    key(sp16::Control::ExtStepUp);
    CHECK(fx.values.get("tracker.editStep", 0) == 2.0f);
    key(sp16::Control::ExtNote1); // C of OCT 5 = 72, on track 2, row 18
    CHECK(sentStartsWith(fx, "trk.note 1 " + std::to_string(18 | ins) + " " + std::to_string(72 | 100 << 8)));
}

TEST_CASE("snapshot.shell: on a screen without a cursor the note keys play the selected instrument, ← → pick a knob "
          "(0.2.2)",
          "[snapshot][keyboard]")
{
    snapshot::ShellFixture fx;
    REQUIRE(fx.shell->open("mixer"));
    fx.settle();
    using K = hal::ControlEvent::Kind;
    fx.shell->dispatch({K::Press, sp16::Control::ExtNote5, 90}, fx.now); // C: E of OCT 4 = 64
    CHECK(sentStartsWith(fx, "trk.audition 0 " + std::to_string(64 | (0 + 2) << 8) + " 90"));
    fx.shell->dispatch({K::Release, sp16::Control::ExtNote5, 0}, fx.now);
    CHECK(sentStartsWith(fx, "trk.audition 0 64 0"));
    fx.shell->dispatch({K::Press, sp16::Control::ExtFieldRight, 0}, fx.now);
    CHECK(has(texts(fx.settle()), "KNOB 2"));
}

TEST_CASE("snapshot.tracker: track scopes under the headers — knob page 2 WAVEFORM, the keyboard's Ctrl+O, each track's "
          "output in its colour (Developer 2026-12-12)",
          "[snapshot][tracker][scope]")
{
    namespace L = gui::layout;
    snapshot::ShellFixture fx;
    static gui::screens::TrackerView v;
    v = demoView();
    v.songMode = true;
    fx.views["tracker"] = &v;
    REQUIRE(fx.shell->open("track.tracker"));
    // Track 01 sounds a tone (half scale), track 02 is silent.
    auto& sc = fx.shell->feeds().scopesToFill();
    for (int i = 0; i < gui::ScopeSnapshot::kPoints; ++i)
        sc.wave[0][static_cast<std::size_t>(i)] = static_cast<std::int8_t>(std::lround(63.0 * std::sin(i * 0.3)));
    fx.shell->feeds().setScopesLive(true);
    const auto own = gui::theme::trackColour(1);
    const float laneTop = L::contentTop + 28; // under the 28 lpx header
    auto traceFills = [&](const gui::DrawList& dl, float laneH) {
        int n = 0;
        float lo = 1e9f, hi = -1e9f;
        for (const auto& c : dl.commands())
            if (c.op == gui::DrawCmd::Op::Fill && c.argb == own && c.rect.y >= laneTop && c.rect.y < laneTop + laneH)
            {
                ++n;
                lo = std::min(lo, c.rect.y);
                hi = std::max(hi, c.rect.y + c.rect.h);
            }
        return std::pair {n, hi - lo};
    };
    auto first = fx.settle();
    CHECK(traceFills(first, 40).first == 0); // OFF by default: no lane
    const auto tOff = texts(first);
    const auto rowsOff = std::count(tOff.begin(), tOff.end(), std::string("12"));

    // Knob page 2, knob 5 = WAVEFORM: OFF › SMALL › LARGE.
    const auto lx = static_cast<std::int16_t>(std::lround(40 / gui::touch::kToCanvas));
    const auto ly = static_cast<std::int16_t>(std::lround((L::stripY + 12) / gui::touch::kToCanvas));
    for (const auto phase : {gui::touch::kDown, gui::touch::kUp})
        fx.shell->dispatch({hal::ControlEvent::Kind::Touch, sp16::Control::Screen, phase, 0, 0, lx, ly}, fx.now);
    auto t = texts(fx.settle());
    CHECK(has(t, "WAVEFORM"));
    CHECK(has(t, "OFF"));
    fx.shell->dispatch({hal::ControlEvent::Kind::Turn, sp16::Control::Knob5, 1}, fx.now);
    const auto& small = fx.settle();
    t = texts(small);
    CHECK(has(t, "SMALL"));
    const auto [nSmall, spanSmall] = traceFills(small, 20);
    CHECK(nSmall > 20);       // the cursor's FULL column: one 2 lpx column per step
    CHECK(spanSmall > 10.0f); // a half-scale tone fills the lane (scaled up to its peak)
    CHECK(spanSmall <= 18.0f);
    snapshot::writePpm(snapshot::render(fx.dl), std::string(APP_ARTIFACT_DIR) + "/tracker-scope-small.ppm");

    fx.shell->dispatch({hal::ControlEvent::Kind::Turn, sp16::Control::Knob5, 1}, fx.now);
    const auto& large = fx.settle();
    CHECK(has(texts(large), "LARGE"));
    CHECK(traceFills(large, 40).second > 30.0f);
    snapshot::writePpm(snapshot::render(fx.dl), std::string(APP_ARTIFACT_DIR) + "/tracker-scope-large.ppm");

    // Knob 6 = METER: a level meter beside each waveform (the MIXER's levels); track 01 at −6 dBFS.
    gui::MeterSnapshot m;
    m.trackPeak[0] = {0.5f, 0.5f};
    fx.shell->feeds().supply(m, gui::PlayheadSnapshot {});
    fx.shell->dispatch({hal::ControlEvent::Kind::Turn, sp16::Control::Knob6, 1}, fx.now);
    const auto& metered = fx.settle();
    CHECK(has(texts(metered), "METER"));
    CHECK(has(texts(metered), "ON"));
    CHECK(traceFills(metered, 40).first > 20); // the waveform stays, narrower
    snapshot::writePpm(snapshot::render(fx.dl), std::string(APP_ARTIFACT_DIR) + "/tracker-scope-meter.ppm");
    fx.shell->dispatch({hal::ControlEvent::Kind::Turn, sp16::Control::Knob6, -1}, fx.now);
    CHECK(has(texts(fx.settle()), "OFF"));

    // The lane takes rows from the pattern; the keyboard's WAVEFORM control steps on (LARGE › OFF).
    fx.shell->dispatch({hal::ControlEvent::Kind::Press, sp16::Control::ExtScope, 0}, fx.now);
    fx.shell->dispatch({hal::ControlEvent::Kind::Release, sp16::Control::ExtScope, 0}, fx.now);
    const auto& off = fx.settle();
    CHECK(traceFills(off, 40).first == 0);
    const auto tBack = texts(off);
    CHECK(std::count(tBack.begin(), tBack.end(), std::string("12")) == rowsOff);
}

// ---- Fork 0.10.0: MIDI pool slots (design §6.5) ----
namespace
{
// A view with slot 05 a MIDI instrument (DIN, CH 02, OUT TRK 03, AUDIO IN STEREO) and slot 01 a sample.
gui::screens::TrackerView& midiView()
{
    static gui::screens::TrackerView v;
    v = demoView();
    std::snprintf(v.instrumentNames[0].data(), v.instrumentNames[0].size(), "Kick");
    v.instrumentState[0] = 2;
    std::snprintf(v.instrumentNames[4].data(), v.instrumentNames[4].size(), "DIN CH 02");
    v.instrumentKind[4] = gui::screens::TrackerView::InstrumentKind::Midi;
    v.instrumentState[4] = 2;
    auto& m = v.instrumentPlay[4].midi;
    m.port = 0;
    m.channel = 2;
    m.program = 12;
    m.bankMsb = 1;
    m.transpose = -12;
    m.audioIn = 1;
    m.sendEarly = 74;
    m.returnState = gui::screens::TrackerView::MidiPlay::kReturnOwn;
    m.returnTrack = 2;
    v.instrumentPlay[4].outputTrack = 2;
    v.instrumentCount = 5;
    std::snprintf(v.midiPortNames[0].data(), v.midiPortNames[0].size(), "Synth Port");
    return v;
}
void tapAt(snapshot::ShellFixture& fx, float x, float y)
{
    const auto lx = static_cast<std::int16_t>(std::lround(x / gui::touch::kToCanvas));
    const auto ly = static_cast<std::int16_t>(std::lround(y / gui::touch::kToCanvas));
    for (const auto phase : {gui::touch::kDown, gui::touch::kUp})
        fx.shell->dispatch({hal::ControlEvent::Kind::Touch, sp16::Control::Screen, phase, 0, 0, lx, ly}, fx.now);
}
void tapRail(snapshot::ShellFixture& fx, int item, int count)
{
    const auto r = gui::layout::railItemOf(item, static_cast<std::size_t>(count));
    tapAt(fx, r.x + 20, r.y + 20);
}
void turnKnob(snapshot::ShellFixture& fx, int knob1, int detents)
{
    constexpr hal::Control kKnobs[] = {sp16::Control::Knob1, sp16::Control::Knob2, sp16::Control::Knob3,
                                       sp16::Control::Knob4, sp16::Control::Knob5, sp16::Control::Knob6};
    fx.shell->dispatch({hal::ControlEvent::Kind::Turn, kKnobs[knob1 - 1], static_cast<std::int16_t>(detents)}, fx.now);
}
} // namespace

TEST_CASE("snapshot.tracker: LOAD INSTRUMENT offers MIDI beside PLUGIN — the slot becomes a MIDI slot on the selected "
          "track and its page opens (fork 0.10.0)",
          "[snapshot][tracker][midi]")
{
    snapshot::ShellFixture fx;
    auto& v = midiView();
    fx.views["tracker"] = &v;
    REQUIRE(fx.shell->open("track.tracker"));
    fx.settle();
    fx.shell->selectTrack(3);
    press(fx, sp16::step(8)); // 08: empty
    press(fx, sp16::step(8)); // LOAD INSTRUMENT
    REQUIRE(fx.shell->current().id == "track.browseInstrument");
    auto t = texts(fx.settle());
    CHECK(has(t, "PLUGIN"));
    CHECK(has(t, "MIDI"));
    snapshot::writePpm(snapshot::render(fx.settle()), std::string(APP_ARTIFACT_DIR) + "/load-instrument-midi.ppm");
    fx.sent.clear();
    tapRail(fx, 4, 5); // MIDI
    CHECK(sentStartsWith(fx, "trk.insMidi 7 2")); // slot 08 on track 03
    CHECK(fx.shell->current().id == "track.instrument");
    CHECK(fx.values.get("tracker.currentInstrument", 0) == 7.0f);
}

TEST_CASE("snapshot.tracker: a MIDI slot — MIDI in the footer, the POOL badge and the context bar chip; its STEP lamp "
          "is green (fork 0.10.0)",
          "[snapshot][tracker][midi][pool]")
{
    snapshot::ShellFixture fx;
    auto& v = midiView();
    fx.views["tracker"] = &v;
    REQUIRE(fx.shell->open("track.tracker"));
    fx.settle();
    press(fx, sp16::step(5)); // instrument 05
    auto t = texts(fx.settle());
    CHECK(has(t, "INS 05  \xC2\xB7  MIDI  \xC2\xB7  DIN CH 02"));
    CHECK(fx.shell->state().screenStepMidi == (std::uint64_t {1} << 4));
    CHECK(fx.shell->state().screenStepPlugins == 0);
    snapshot::writePpm(snapshot::render(fx.settle()), std::string(APP_ARTIFACT_DIR) + "/tracker-footer-midi.ppm");

    // POOL: the MIDI badge; the context bar's chip (the app fills it each frame; here by hand).
    auto& st = fx.shell->state();
    st.pool = 4;
    st.poolMidi = true;
    st.poolName.set("DIN CH 02");
    REQUIRE(fx.shell->open("pool"));
    t = texts(fx.settle());
    CHECK(has(t, "MIDI"));
    CHECK(has(t, "SMP"));
    CHECK(has(t, "INS \xC2\xB7 MIDI"));
    snapshot::writePpm(snapshot::render(fx.settle()), std::string(APP_ARTIFACT_DIR) + "/pool-midi.ppm");
}

TEST_CASE("snapshot.tracker: the MIDI instrument page — knobs PORT · CHANNEL · PROGRAM · BANK · TRANSPOSE · OUT TRK, "
          "page 2 AUDIO IN · VOICES · SEND EARLY · BANK LSB; rail MEASURE · PHRASE · LOAD; the info lines (fork 0.10.0)",
          "[snapshot][tracker][midi]")
{
    snapshot::ShellFixture fx;
    auto& v = midiView();
    fx.views["tracker"] = &v;
    fx.values.set("tracker.currentInstrument", 0, 4.0f);
    REQUIRE(fx.shell->open("track.instrument"));
    auto t = texts(fx.settle());
    for (const auto* s : {"PORT", "CHANNEL", "PROGRAM", "BANK", "TRANSPOSE", "OUT TRK", "MEASURE", "PHRASE", "LOAD"})
        CHECK(has(t, s));
    CHECK_FALSE(has(t, "PLAYBACK"));
    CHECK_FALSE(has(t, "AMP ENV"));
    CHECK_FALSE(has(t, "START"));
    CHECK(has(t, "MIDI  DIN CH 02"));
    CHECK(has(t, "PORT DIN (Synth Port)  \xC2\xB7  CH 02"));
    CHECK(has(t, "PROGRAM 12  \xC2\xB7  BANK 1 / --"));
    CHECK(has(t, "TRANSPOSE -12  \xC2\xB7  POLY  \xC2\xB7  OUTPUT TRACK 03"));
    CHECK(has(t, "RETURN  LINE IN STEREO \xE2\x86\x92 TRACK 03"));
    CHECK(has(t, "LATENCY not measured"));
    CHECK(has(t, "SEND EARLY 7.4 ms"));
    CHECK(has(t, "MIDI 1/2"));
    snapshot::writePpm(snapshot::render(fx.settle()), std::string(APP_ARTIFACT_DIR) + "/instrument-midi.ppm");

    // The knobs write the MIDI fields (domain::InstrumentField 14…22).
    fx.sent.clear();
    turnKnob(fx, 1, 1); // PORT DIN → USB
    CHECK(sentStartsWith(fx, "trk.insParam 4 14 1"));
    turnKnob(fx, 2, 3); // CHANNEL 02 → 05
    CHECK(sentStartsWith(fx, "trk.insParam 4 15 5"));
    turnKnob(fx, 3, -20); // PROGRAM 12 → none
    CHECK(sentStartsWith(fx, "trk.insParam 4 16 -1"));
    turnKnob(fx, 4, 1); // BANK (MSB) 1 → 2
    CHECK(sentStartsWith(fx, "trk.insParam 4 17 2"));
    turnKnob(fx, 5, 24); // TRANSPOSE −12 → +12
    CHECK(sentStartsWith(fx, "trk.insParam 4 19 12"));
    turnKnob(fx, 6, 1); // OUT TRK 03 → 04
    CHECK(sentStartsWith(fx, "trk.insParam 4 13 3"));

    // Page 2 (the KNOBS rail, or a tap on the strip's tab).
    tapRail(fx, 4, 5);
    t = texts(fx.settle());
    for (const auto* s : {"AUDIO IN", "VOICES", "SEND EARLY", "BANK LSB", "MIDI 2/2", "STEREO", "POLY", "7.4 ms"})
        CHECK(has(t, s));
    snapshot::writePpm(snapshot::render(fx.settle()), std::string(APP_ARTIFACT_DIR) + "/instrument-midi-audio.ppm");
    fx.sent.clear();
    turnKnob(fx, 1, -1); // AUDIO IN STEREO → OFF
    CHECK(sentStartsWith(fx, "trk.insParam 4 21 0"));
    turnKnob(fx, 2, 1); // VOICES POLY → MONO
    CHECK(sentStartsWith(fx, "trk.insParam 4 20 1"));
    turnKnob(fx, 3, 2); // SEND EARLY 7.4 → 9.4 ms (1 ms a detent)
    CHECK(sentStartsWith(fx, "trk.insParam 4 22 94"));
    turnKnob(fx, 4, 1); // BANK LSB none → 0
    CHECK(sentStartsWith(fx, "trk.insParam 4 18 0"));
    const auto ly = gui::layout::stripY + 12; // the tab: back to page 1
    tapAt(fx, 40, ly);
    CHECK(has(texts(fx.settle()), "MIDI 1/2"));

    // Another slot kind under the cursor: the sample page's knobs again.
    tapAt(fx, 300, gui::layout::contentTop + 28 + 12); // the list's first row: 01 (Kick)
    t = texts(fx.settle());
    CHECK(has(t, "START"));
    CHECK(has(t, "PLAYBACK"));
    CHECK_FALSE(has(t, "MEASURE"));
}

TEST_CASE("snapshot.tracker: the MIDI page's RETURN warnings — a clash, a shared return, the input monitor also on, "
          "AUDIO IN OFF (fork 0.10.0)",
          "[snapshot][tracker][midi]")
{
    snapshot::ShellFixture fx;
    auto& v = midiView();
    fx.views["tracker"] = &v;
    fx.values.set("tracker.currentInstrument", 0, 4.0f);
    REQUIRE(fx.shell->open("track.instrument"));
    using M = gui::screens::TrackerView::MidiPlay;
    auto& m = v.instrumentPlay[4].midi;
    m.returnState = M::kReturnClash;
    m.returnTrack = 4; // LINE IN plays on track 05 already
    auto t = texts(fx.settle());
    CHECK(has(t, "CLASH: LINE IN ON TRACK 05"));
    snapshot::writePpm(snapshot::render(fx.settle()), std::string(APP_ARTIFACT_DIR) + "/instrument-midi-clash.ppm");
    m.returnState = M::kReturnShared;
    m.returnTrack = 2;
    m.returnOwner = 1;
    v.inputMonitored = true;
    t = texts(fx.settle());
    CHECK(has(t, "RETURN  LINE IN STEREO \xE2\x86\x92 TRACK 03  (shared: slot 02's FX)"));
    CHECK(has(t, "INPUT MONITOR ALSO ON \xE2\x80\x94 you hear it twice"));
    m.returnState = M::kReturnOff;
    m.audioIn = 0;
    v.inputMonitored = false;
    t = texts(fx.settle());
    CHECK(has(t, "RETURN  OFF (AUDIO IN OFF: no audio back)"));
    CHECK_FALSE(has(t, "INPUT MONITOR ALSO ON \xE2\x80\x94 you hear it twice"));
}

TEST_CASE("snapshot.tracker: MEASURE on the MIDI page — refused while playing / without AUDIO IN (a toast says why), "
          "MEASURING…, the result lines (fork 0.10.0)",
          "[snapshot][tracker][midi]")
{
    snapshot::ShellFixture fx;
    auto& v = midiView();
    fx.views["tracker"] = &v;
    fx.values.set("tracker.currentInstrument", 0, 4.0f);
    REQUIRE(fx.shell->open("track.instrument"));
    fx.settle();
    using M = gui::screens::TrackerView::MidiPlay;
    auto& m = v.instrumentPlay[4].midi;

    v.playing = true; // refused while playing: no command, a toast
    fx.sent.clear();
    tapRail(fx, 0, 5);
    CHECK_FALSE(sentStartsWith(fx, "trk.measure"));
    CHECK(has(texts(fx.settle()), "MEASURE: STOP THE SONG FIRST"));
    v.playing = false;
    m.audioIn = 0;
    tapRail(fx, 0, 5);
    CHECK_FALSE(sentStartsWith(fx, "trk.measure"));
    CHECK(has(texts(fx.settle()), "MEASURE: TURN AUDIO IN ON (IT LISTENS ON LINE IN)"));
    m.audioIn = 1;
    tapRail(fx, 0, 5);
    CHECK(sentStartsWith(fx, "trk.measure 4 0 0"));

    m.latencyHits = M::kMeasuring;
    CHECK(has(texts(fx.settle()), "LATENCY MEASURING\xE2\x80\xA6"));
    m.latencyHits = 5;
    m.latencyTenths = 74;
    CHECK(has(texts(fx.settle()), "LATENCY 7.4 ms (5/5)"));
    snapshot::writePpm(snapshot::render(fx.settle()), std::string(APP_ARTIFACT_DIR) + "/instrument-midi-latency.ppm");
    m.latencyHits = 0;
    CHECK(has(texts(fx.settle()), "LATENCY NO SOUND (0/5)"));
    m.latencyHits = 2;
    m.latencyTenths = 51;
    CHECK(has(texts(fx.settle()), "LATENCY UNSTEADY (2/5)"));
    m.latencyHits = 5;
    m.latencyTenths = 1400;
    m.sendEarly = 1000;
    auto t = texts(fx.settle());
    CHECK(has(t, "LATENCY TOO LONG: 140.0 ms (5/5)"));
    CHECK(has(t, "SEND EARLY 100.0 ms (the most)"));
    snapshot::writePpm(snapshot::render(fx.settle()), std::string(APP_ARTIFACT_DIR) + "/instrument-midi-too-long.ppm");
}

TEST_CASE("snapshot.tracker: a MIDI slot's PHRASE rail works as a sample slot's — NEW, then edit; SHIFT = another "
          "(fork 0.10.0)",
          "[snapshot][tracker][midi]")
{
    snapshot::ShellFixture fx;
    auto& v = midiView();
    fx.views["tracker"] = &v;
    fx.values.set("tracker.currentInstrument", 0, 4.0f);
    REQUIRE(fx.shell->open("track.instrument"));
    fx.settle();
    fx.sent.clear();
    tapRail(fx, 1, 5); // no phrase yet: a new one
    CHECK(sentStartsWith(fx, "trk.phraseNew 4"));
    REQUIRE(fx.shell->open("track.instrument"));
    v.instrumentPhrases[4] = 1;
    v.instrumentPlaying[4] = 0;
    fx.settle();
    fx.sent.clear();
    tapRail(fx, 1, 5); // edit the playing one
    CHECK(sentStartsWith(fx, "trk.phraseFocus 4 0"));
    CHECK(fx.shell->current().id == "track.phrase");
    REQUIRE(fx.shell->open("track.instrument"));
    fx.settle();
    fx.sent.clear();
    hal::ControlEvent shift {hal::ControlEvent::Kind::Press, sp16::Control::Shift, 0};
    fx.shell->dispatch(shift, fx.now);
    CHECK(has(texts(fx.settle()), "NEW PHRASE"));
    tapRail(fx, 1, 5);
    shift.kind = hal::ControlEvent::Kind::Release;
    fx.shell->dispatch(shift, fx.now);
    CHECK(sentStartsWith(fx, "trk.phraseNew 4"));
}

TEST_CASE("snapshot.instrument_menu: a MIDI slot — the MIDI badge and card (its page), PHRASES, FX1 / FX2 / LFO; no "
          "PLAYBACK / AMP ENVELOPE / SAMPLING (fork 0.10.0)",
          "[snapshot][tracker][midi]")
{
    snapshot::ShellFixture fx;
    auto& st = fx.shell->state();
    st.pool = 4;
    st.poolMidi = true;
    st.poolName.set("DIN CH 02");
    REQUIRE(fx.shell->open("instrument.menu"));
    auto t = texts(fx.settle());
    CHECK(has(t, "05"));
    CHECK(has(t, "MIDI"));
    CHECK(has(t, "DIN CH 02"));
    CHECK(has(t, "FX1 : NONE"));
    CHECK(has(t, "FX2 : NONE"));
    CHECK(has(t, "LFO"));
    CHECK_FALSE(has(t, "LFO \xC2\xB7 COMING"));
    CHECK(has(t, "PHRASES"));
    CHECK(has(t, "LOAD"));
    CHECK_FALSE(has(t, "PLAYBACK"));
    CHECK_FALSE(has(t, "AMP ENVELOPE"));
    CHECK_FALSE(has(t, "SAMPLING/EDIT"));
    CHECK_FALSE(has(t, "LIVE SAMPLING"));
    CHECK_FALSE(has(t, "SMP"));
    CHECK(st.fxInstrument == 4); // its FX pages edit slot 05's FX (they run on its return)
    snapshot::writePpm(snapshot::render(fx.settle()), std::string(APP_ARTIFACT_DIR) + "/instrument-menu-midi.ppm");
    press(fx, sp16::Control::SelectorPush); // the MIDI card is focused: its page
    CHECK(fx.shell->current().id == "track.instrument");
}

TEST_CASE("snapshot.tracker: the MIDI page — MEASURING… on its button (a tap cancels), NO RESULT, the phrase caption, "
          "a missing port (NOT CONNECTED: pick one with PORT); its hidden rail item is neither focusable nor tappable (fork 0.10.0)",
          "[snapshot][tracker][midi]")
{
    snapshot::ShellFixture fx;
    auto& v = midiView();
    fx.views["tracker"] = &v;
    fx.values.set("tracker.currentInstrument", 0, 4.0f);
    REQUIRE(fx.shell->open("track.instrument"));
    using M = gui::screens::TrackerView::MidiPlay;
    auto& m = v.instrumentPlay[4].midi;
    auto t = texts(fx.settle());
    CHECK(has(t, "MEASURE"));
    // The phrase caption names no PHRASE knob and no sample.
    CHECK(has(t, "None yet: each note sends one note."));
    v.instrumentPhrases[4] = 2;
    v.instrumentPlaying[4] = 1;
    t = texts(fx.settle());
    CHECK(has(t, "Push SELECT to edit it; the PHRASE screen picks which one plays (or OFF)."));
    v.instrumentPlaying[4] = -1;
    t = texts(fx.settle());
    CHECK(has(t, "Phrases are OFF: each note sends one note. The PHRASE screen turns one on."));
    for (const auto& s : t)
        CHECK(s.find("PHRASE knob") == std::string::npos);
    v.instrumentPhrases[4] = 0;

    // Running: the button says so; a tap cancels.
    m.latencyHits = M::kMeasuring;
    t = texts(fx.settle());
    CHECK(has(t, "MEASURING\xE2\x80\xA6"));
    fx.sent.clear();
    tapRail(fx, 0, 5);
    CHECK(sentStartsWith(fx, "trk.measure -1"));
    m.latencyHits = M::kNoResult;
    t = texts(fx.settle());
    CHECK(has(t, "LATENCY NO RESULT"));
    CHECK(has(t, "MEASURE"));

    // A port with nothing behind it: where to set it.
    v.midiPortNames[0][0] = 0;
    t = texts(fx.settle());
    CHECK(has(t, "PORT DIN (NOT CONNECTED)  \xC2\xB7  CH 02"));
    CHECK(has(t, "Pick a connected port with the PORT knob (knob 1)."));
    for (const auto& s : t) // A7b: no pointer to SYNC SOURCE SELECT (a port picked there also changes the sync)
        CHECK(s.find("SYNC SOURCE") == std::string::npos);
    snapshot::writePpm(snapshot::render(fx.settle()), std::string(APP_ARTIFACT_DIR) + "/instrument-midi-no-port.ppm");

    // The 4th rail item is hidden on a MIDI slot: a tap does not reach it, the rotary skips it.
    tapRail(fx, 3, 5);
    CHECK(fx.shell->focus().focused != 3);
    fx.shell->focus().focused = 2; // LOAD
    fx.shell->dispatch({hal::ControlEvent::Kind::Turn, sp16::Control::Selector, 1}, fx.now);
    CHECK(fx.shell->focus().focused != 3);
}

TEST_CASE("snapshot.tracker: the MIDI page's PORT knob — DIN · USB · BOTH, then the USB host devices by name; a host "
          "device unplugged stays selected as NOT CONNECTED (fork 0.10.0 A7b)",
          "[snapshot][tracker][midi]")
{
    using M = gui::screens::TrackerView::MidiField;
    snapshot::ShellFixture fx;
    auto& v = midiView();
    v.midiHostCount = 2;
    std::snprintf(v.midiHostPorts[0].data(), v.midiHostPorts[0].size(), "USB Synth");
    std::snprintf(v.midiHostPorts[1].data(), v.midiHostPorts[1].size(), "USB Drum Machine");
    auto& m = v.instrumentPlay[4].midi;
    m.port = 2; // BOTH
    fx.views["tracker"] = &v;
    fx.values.set("tracker.currentInstrument", 0, 4.0f);
    REQUIRE(fx.shell->open("track.instrument"));
    fx.settle();
    fx.sent.clear();
    turnKnob(fx, 1, 1); // BOTH → the first host device
    CHECK(sentStartsWith(fx, "trk.insParam 4 " + std::to_string(M::kHostPort) + " 0"));
    fx.sent.clear();
    turnKnob(fx, 1, 5); // past the last: the last
    CHECK(sentStartsWith(fx, "trk.insParam 4 " + std::to_string(M::kHostPort) + " 1"));

    // A host device picked (what the app shows after it).
    m.port = 3;
    m.hostIndex = 0;
    m.hostConnected = true;
    std::snprintf(m.hostName.data(), m.hostName.size(), "USB Synth");
    std::snprintf(v.instrumentNames[4].data(), v.instrumentNames[4].size(), "USB Synth CH 02");
    auto t = texts(fx.settle());
    CHECK(has(t, "USB Synth")); // the knob's value
    CHECK(has(t, "PORT USB HOST (USB Synth)  \xC2\xB7  CH 02"));
    CHECK_FALSE(has(t, "Pick a connected port with the PORT knob (knob 1)."));
    snapshot::writePpm(snapshot::render(fx.settle()), std::string(APP_ARTIFACT_DIR) + "/instrument-midi-host.ppm");
    fx.sent.clear();
    turnKnob(fx, 1, 1); // the next device
    CHECK(sentStartsWith(fx, "trk.insParam 4 " + std::to_string(M::kHostPort) + " 1"));
    fx.sent.clear();
    turnKnob(fx, 1, -1); // back to BOTH
    CHECK(sentStartsWith(fx, "trk.insParam 4 " + std::to_string(M::kPort) + " 2"));

    // Unplugged: still selected (its name kept), NOT CONNECTED, and where to pick another. A 20-character name: the
    // PORT line (with CH) and the NOT CONNECTED line fit the info panel (x 696 … 1264).
    v.midiHostCount = 1;
    std::snprintf(v.midiHostPorts[0].data(), v.midiHostPorts[0].size(), "USB Drum Machine");
    v.midiHostPorts[1][0] = 0;
    m.hostIndex = -1;
    m.hostConnected = false;
    std::snprintf(m.hostName.data(), m.hostName.size(), "USB Workstation 88 K");
    t = texts(fx.settle());
    const std::string portLine = "PORT USB HOST (USB Workstation 88 K)  \xC2\xB7  CH 02";
    const std::string missing = "NOT CONNECTED \xE2\x80\x94 pick a connected port with the PORT knob (knob 1).";
    CHECK(has(t, portLine));
    CHECK(has(t, missing));
    CHECK(696.0f + snapshot::measure(gui::TextStyleId::Body, portLine) <= 1264.0f);
    CHECK(696.0f + snapshot::measure(gui::TextStyleId::Caption, missing) <= 1264.0f);
    CHECK(has(t, "USB Workst")); // the knob: 10 characters
    snapshot::writePpm(snapshot::render(fx.settle()),
                       std::string(APP_ARTIFACT_DIR) + "/instrument-midi-host-not-connected.ppm");
    // A longer name (the app keeps up to 31 bytes): cut to 20 on the PORT line.
    std::snprintf(m.hostName.data(), m.hostName.size(), "USB Workstation 88 Keys MIDI 1");
    t = texts(fx.settle());
    CHECK(has(t, portLine));
    // Cut on a character, never inside one (É = 2 bytes): 10 bytes on the knob would split the 5th É.
    std::snprintf(m.hostName.data(), m.hostName.size(), "a\xC3\x89\xC3\x89\xC3\x89\xC3\x89\xC3\x89");
    t = texts(fx.settle());
    CHECK(has(t, "a\xC3\x89\xC3\x89\xC3\x89\xC3\x89"));
    std::snprintf(m.hostName.data(), m.hostName.size(), "USB Synth");
    fx.sent.clear();
    turnKnob(fx, 1, 1); // nothing after it
    CHECK(fx.sent.empty());
    turnKnob(fx, 1, -1); // the attached device before it
    CHECK(sentStartsWith(fx, "trk.insParam 4 " + std::to_string(M::kHostPort) + " 0"));
}
