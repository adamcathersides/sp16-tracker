// TRACKER (fork: freesp16-tracker): the screen opens over a demo "tracker" view, shows notes / velocities / locks as
// tracker rows, and the VIEW knob steps through track16's densities. Each density's frame is written to the
// artifacts folder (tracker-<view>.ppm) for a visual check; the assertions read the frame's texts.
#include "snapshot/Screens.h"

#include "deck/boards/sp16/Controls.h"
#include "gui/core/Touch.h"
#include "gui/screens/tracker/TrackerView.h"

#include <algorithm>
#include <string>
#include <vector>

namespace
{
using gui::screens::TrackerCellKind;
using gui::screens::TrackerTrackKind;

const gui::screens::TrackerView& demoView()
{
    static gui::screens::TrackerView v;
    v = {};
    v.patternLength = 32;
    for (int t = 0; t < core::kTracks; ++t)
    {
        auto& tv = v.tracks[static_cast<std::size_t>(t)];
        tv.kind = t < 8 ? TrackerTrackKind::Sample : t < 12 ? TrackerTrackKind::Midi : TrackerTrackKind::Plugin;
        tv.noteMin = tv.kind == TrackerTrackKind::Sample ? 36 : 0;
        tv.noteMax = tv.kind == TrackerTrackKind::Sample ? 84 : 119;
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
    CHECK(has(t, "01 SMP")); // the cursor's track, FULL header
    CHECK(has(t, "AUTO")); // the VIEW knob
    snapshot::writePpm(snapshot::render(fx.dl), std::string(APP_ARTIFACT_DIR) + "/tracker-auto.ppm");

    // VIEW: FULL, WIDE, MEDIUM, COMPACT, RAIN (the knob clamps at RAIN).
    const char* names[] = {"full", "wide", "medium", "compact", "rain"};
    const char* labels[] = {"FULL", "WIDE", "MEDIUM", "COMPACT", "RAIN"};
    for (int d = 0; d < 5; ++d)
    {
        turnView(fx, 1);
        t = texts(fx.settle());
        CHECK(has(t, labels[d]));
        CHECK(has(t, "C-4")); // the cursor's track stays FULL in every view
        snapshot::writePpm(snapshot::render(fx.dl), std::string(APP_ARTIFACT_DIR) + "/tracker-" + names[d] + ".ppm");
    }
    turnView(fx, 3);
    t = texts(fx.settle());
    CHECK(has(t, "RAIN"));
}

TEST_CASE("snapshot.tracker: FULL shows a step's first lock and that more follow", "[snapshot][tracker]")
{
    snapshot::ShellFixture fx;
    fx.views["tracker"] = &demoView();
    REQUIRE(fx.shell->open("track.tracker"));
    // Cursor to track 3 (STEP 3): the hat with its locked row 6 is the FULL column.
    hal::ControlEvent e;
    e.kind = hal::ControlEvent::Kind::Press;
    e.control = sp16::step(3);
    fx.shell->dispatch(e, fx.now);
    const auto t = texts(fx.settle());
    CHECK(has(t, "L05-20+"));
    CHECK(has(t, "03 SMP"));
}

TEST_CASE("snapshot.tracker: an empty view draws an empty 16-row pattern", "[snapshot][tracker]")
{
    snapshot::ShellFixture fx;
    REQUIRE(fx.shell->open("track.tracker"));
    const auto t = texts(fx.settle());
    CHECK(has(t, "---"));
    CHECK(has(t, "15")); // the whole 16-row pattern fits
    CHECK_FALSE(has(t, "16")); // … and ends at row 15
}

TEST_CASE("snapshot.tracker: SHIFT + SELECT push on SEQUENCE opens TRACKER", "[snapshot][tracker]")
{
    snapshot::ShellFixture fx;
    REQUIRE(fx.shell->open("track.sequence"));
    fx.settle();
    auto send = [&](hal::ControlEvent::Kind k, hal::Control c) {
        hal::ControlEvent e;
        e.kind = k;
        e.control = c;
        e.source = hal::kSourceKeyboard;
        fx.shell->dispatch(e, fx.now);
        fx.settle(1);
    };
    send(hal::ControlEvent::Kind::Press, sp16::Control::Shift);
    send(hal::ControlEvent::Kind::Press, sp16::Control::SelectorPush);
    send(hal::ControlEvent::Kind::Release, sp16::Control::SelectorPush);
    send(hal::ControlEvent::Kind::Release, sp16::Control::Shift);
    CHECK(fx.shell->current().id == "track.tracker");
    for (const auto& l : fx.log)
        UNSCOPED_INFO(l);
}

TEST_CASE("snapshot.tracker: a tap on SEQUENCE's TRACKER button opens TRACKER", "[snapshot][tracker]")
{
    snapshot::ShellFixture fx;
    REQUIRE(fx.shell->open("track.sequence"));
    fx.settle();
    hal::ControlEvent e;
    e.kind = hal::ControlEvent::Kind::Touch;
    e.control = sp16::Control::Screen;
    e.x = static_cast<std::int16_t>(940 / gui::touch::kToCanvas); // the button's centre (canvas 888–992), in panel pixels
    e.y = static_cast<std::int16_t>((632 - 96 + 44) / gui::touch::kToCanvas);
    e.value = gui::touch::kDown;
    fx.shell->dispatch(e, fx.now);
    e.value = gui::touch::kUp;
    fx.shell->dispatch(e, fx.now);
    fx.settle(1);
    CHECK(fx.shell->current().id == "track.tracker");
}

TEST_CASE("snapshot.tracker: knob 1 moves the rows, knob 2 the track, SHIFT + SELECT the track", "[snapshot][tracker]")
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
    CHECK(has(t, "03 SMP"));
    send(hal::ControlEvent::Kind::Press, sp16::Control::Shift);
    send(hal::ControlEvent::Kind::Turn, sp16::Control::Selector, 6); // track 09
    send(hal::ControlEvent::Kind::Release, sp16::Control::Shift);
    t = texts1();
    CHECK(has(t, "09 MIDI"));
    CHECK(has(t, "09"));
}

TEST_CASE("snapshot.tracker: a pad writes the note and sounds it until released", "[snapshot][tracker]")
{
    snapshot::ShellFixture fx;
    fx.views["tracker"] = &demoView();
    REQUIRE(fx.shell->open("track.tracker"));
    fx.settle();
    hal::ControlEvent e;
    e.kind = hal::ControlEvent::Kind::Press;
    e.control = sp16::pad(5); // E of OCTAVE 4: MIDI 64
    e.value = 100;
    fx.shell->dispatch(e, fx.now);
    e.kind = hal::ControlEvent::Kind::Release;
    e.value = 0;
    fx.shell->dispatch(e, fx.now);
    const auto& s = fx.sent;
    REQUIRE(s.size() >= 3);
    CHECK(std::find(s.begin(), s.end(), "trk.note 0 0 " + std::to_string(64 | 100 << 8)) != s.end());
    const auto on = std::find(s.begin(), s.end(), "trk.audition 0 64 100");
    const auto off = std::find(s.begin(), s.end(), "trk.audition 0 64 0");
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
    REQUIRE(fx.shell->open("track.sequence"));
    fx.settle();
    REQUIRE(fx.shell->open("track.tracker"));
    const auto t = texts(fx.settle());
    CHECK(has(t, "WIDE"));
    CHECK(has(t, "3\xC2\xB7" "4"));
}
