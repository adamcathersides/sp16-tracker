// Fork (freesp16-tracker): the TRACKER's view and commands through app::UiRouter (app/views/track/Tracker.cpp): the
// "tracker" view follows the model (notes, velocities, locks, track kinds, the pattern's length), trk.note /
// trk.velocity / trk.clear edit it through the CommandBus (undoable), trk.audition needs an engine.
#include "app/UiRouter.h"
#include "app/views/Areas.h"
#include "domain/TrackerEdits.h"
#include "domain/TrackerSong.h"
#include "edit/CommandBus.h"
#include "gui/screens/tracker/PhraseView.h"
#include "gui/screens/tracker/TrackerView.h"
#include "model/Project.h"

#include <catch_amalgamated.hpp>

#include <string>
#include <string_view>

namespace
{
struct Area
{
    edit::CommandBus bus;
    app::AppContext ctx;
    app::UiRouter router;
    Area()
    {
        ctx.bus = &bus;
        app::registerTrackArea(router, ctx);
    }
    bool cmd(std::string_view id, int a = 0, int b = 0, int c = 0) { return router.command({id, a, b, c}); }
    const gui::screens::TrackerView& view() const
    {
        const auto* v = static_cast<const gui::screens::TrackerView*>(router.view("tracker"));
        REQUIRE(v != nullptr);
        return *v;
    }
    model::Project& edit() { return const_cast<model::Project&>(bus.project()); } // test set-up only
};
using gui::screens::TrackerCellKind;
using gui::screens::TrackerTrackKind;
} // namespace

TEST_CASE("app tracker: the view shows the current pattern's tracks as tracker rows", "[app][tracker]")
{
    Area a;
    auto& scene = a.edit().scenes[0];
    scene.tracks[0].type = model::TrackType::Sample;
    scene.tracks[9].type = model::TrackType::Midi;
    auto& pat = scene.patterns[0];
    pat.length = 32;
    pat.trackMutes[4] = true;
    pat.cells[0][3].trig = model::Trig::Full;
    pat.cells[0][3].velocity = 99;
    pat.setLock({3, 0, model::LockSlot::Pitch, 5.0, {}});
    pat.setLock({3, 0, model::LockSlot::Pan, -10.0, {}});
    pat.cells[9][0].trig = model::Trig::Half;
    pat.setLock({0, 9, model::LockSlot::MidiNote, 48.0, {}});
    pat.cells[2][1].trig = model::Trig::Param;

    const auto& v = a.view();
    CHECK(v.patternLength == 32);
    CHECK(v.playStep == 0); // no engine: nothing plays
    CHECK(v.tracks[0].kind == TrackerTrackKind::Sample);
    CHECK(v.tracks[9].kind == TrackerTrackKind::Midi);
    CHECK(v.tracks[4].muted);
    CHECK(v.tracks[0].noteMin == 36);
    CHECK(v.tracks[0].noteMax == 84);
    CHECK(v.tracks[9].noteMax == 119);

    const auto& c = v.cells[0][3];
    CHECK(c.kind == TrackerCellKind::Full);
    CHECK(c.note == 65);
    CHECK(c.velocity == 99);
    CHECK(c.locks == 1); // PAN; the PITCH lock is the note
    CHECK(c.fxSlot == static_cast<std::uint8_t>(model::LockSlot::Pan));
    CHECK(c.fxValue == -10.0f);

    CHECK(v.cells[9][0].kind == TrackerCellKind::Half);
    CHECK(v.cells[9][0].note == 48);
    CHECK(v.cells[2][1].kind == TrackerCellKind::Param);
    CHECK(v.cells[2][1].note == -1);
    CHECK(v.cells[5][5].kind == TrackerCellKind::Empty);
}

TEST_CASE("app tracker: trk.note, trk.velocity and trk.clear edit the pattern and undo", "[app][tracker]")
{
    Area a;
    a.edit().scenes[0].tracks[2].type = model::TrackType::Sample;
    const auto before = a.bus.project().scenes[0].patterns[0];

    REQUIRE(a.cmd("trk.note", 2, 7, 62 | 80 << 8)); // D-4, velocity 80
    CHECK(a.view().cells[2][7].note == 62);
    CHECK(a.view().cells[2][7].velocity == 80);
    REQUIRE(a.cmd("trk.velocity", 2, 7, 33));
    CHECK(a.view().cells[2][7].velocity == 33);
    REQUIRE(a.cmd("trk.note", 2, 7, 64)); // velocity 0 in the command: kept
    CHECK(a.view().cells[2][7].note == 64);
    CHECK(a.view().cells[2][7].velocity == 33);
    REQUIRE(a.cmd("trk.clear", 2, 7));
    CHECK(a.view().cells[2][7].kind == TrackerCellKind::Empty);
    CHECK_FALSE(a.cmd("trk.clear", 2, 7));

    for (int i = 0; i < 4; ++i)
        REQUIRE(a.bus.undo());
    CHECK(a.bus.project().scenes[0].patterns[0] == before);
}

TEST_CASE("app tracker: trk.audition needs the engine", "[app][tracker]")
{
    Area a;
    CHECK_FALSE(a.cmd("trk.audition", 0, 60, 100)); // no EngineHost in this context
}

TEST_CASE("app tracker: trk.copy / trk.paste / trk.cut / trk.clearBlock through the router", "[app][tracker]")
{
    Area a;
    REQUIRE(a.cmd("trk.note", 1, 0, 60 | 90 << 8));
    REQUIRE(a.cmd("trk.note", 1, 1, 62 | 91 << 8));
    CHECK_FALSE(a.cmd("trk.paste", 4, 8)); // nothing copied yet
    REQUIRE(a.cmd("trk.copy", 1 | 1 << 8, 0 | 1 << 8));
    CHECK(a.view().clipRows == 2);
    CHECK(a.view().clipTracks == 1);
    REQUIRE(a.cmd("trk.paste", 4, 8));
    CHECK(a.view().cells[4][8].note == 60);
    CHECK(a.view().cells[4][9].velocity == 91);
    REQUIRE(a.cmd("trk.cut", 4 | 4 << 8, 8 | 9 << 8));
    CHECK(a.view().cells[4][8].kind == TrackerCellKind::Empty);
    REQUIRE(a.cmd("trk.paste", 6, 0));
    CHECK(a.view().cells[6][1].note == 62);
    REQUIRE(a.cmd("trk.clearBlock", 0 | 15 << 8, 0 | 63 << 8));
    CHECK(a.view().cells[1][0].kind == TrackerCellKind::Empty);
    CHECK(a.view().cells[6][1].kind == TrackerCellKind::Empty);
}

TEST_CASE("app tracker: trk.noteAt keeps the timing; trk.insertRow / trk.deleteRow", "[app][tracker]")
{
    Area a;
    REQUIRE(a.cmd("trk.noteAt", 3, 2, 60 | 100 << 8 | (64 - 5) << 16));
    CHECK(a.bus.project().scenes[0].patterns[0].cells[3][2].offset == -5);
    REQUIRE(a.cmd("trk.insertRow", 3, 0));
    CHECK(a.view().cells[3][3].note == 60);
    REQUIRE(a.cmd("trk.deleteRow", 3, 0));
    CHECK(a.view().cells[3][2].note == 60);
}

TEST_CASE("app tracker: an instrument's sample; notes carry INSTR; the view lists names", "[app][tracker]")
{
    Area a;
    auto& p = a.edit();
    p.samples.push_back({"sha256:k1", "$Lib/Samples/Kick.wav", "Kick", {}});

    CHECK_FALSE(a.cmd("trk.instFromTrack", 4, 2)); // gone with P1 one pool
    REQUIRE(domain::trackerSetInstrument(a.bus, 4, "sha256:k1", "Kick"));
    REQUIRE(a.bus.project().instruments.size() == 5);
    CHECK(a.bus.project().instruments[4].sample() == "sha256:k1");
    const auto& v = a.view();
    CHECK(v.instrumentCount == 5);
    CHECK(std::string(v.instrumentNames[4].data()) == "Kick");
    CHECK(v.instrumentState[4] == 1); // no sample host in this test: known, not loaded
    CHECK(v.instrumentState[0] == 0); // an empty slot

    // A note with INSTR 4 (b's bits 8–15 = 4 + 2); the INS column shows it and it is not counted as an FX lock.
    REQUIRE(a.cmd("trk.note", 0, 3 | (4 + 2) << 8, 60 | 100 << 8));
    CHECK(a.view().cells[0][3].instrument == 4);
    CHECK(a.view().cells[0][3].locks == 0);
    REQUIRE(a.cmd("trk.note", 0, 3 | 1 << 8, 61)); // 1 = clear INSTR
    CHECK(a.view().cells[0][3].instrument == -1);
    REQUIRE(a.cmd("trk.noteAt", 1, 0 | (7 + 2) << 8, 60 | 100 << 8 | 64 << 16));
    CHECK(a.view().cells[1][0].instrument == 7);

    REQUIRE(a.cmd("trk.instClear", 4));
    CHECK(a.bus.project().instruments.empty());
}

TEST_CASE("app tracker: the phrase view and commands", "[app][tracker][phrase]")
{
    Area a;
    a.edit().samples.push_back({"sha256:b1", "$Lib/Samples/Bass.wav", "Bass", {}});
    REQUIRE(domain::trackerSetInstrument(a.bus, 2, "sha256:b1", "Bass"));
    const auto view = [&] {
        const auto* v = static_cast<const gui::screens::PhraseView*>(a.router.view("tracker.phrase"));
        REQUIRE(v != nullptr);
        return *v;
    };
    CHECK(view().instrument == -1); // nothing focused
    REQUIRE(a.cmd("trk.phraseFocus", 2, -1));
    CHECK(view().instrument == 2);
    CHECK(view().phrase == -1);
    CHECK(std::string(view().name.data()) == "Bass");
    REQUIRE(a.cmd("trk.phraseNew", 2));
    CHECK(view().phrase == 0);
    CHECK(view().playing == 0);
    REQUIRE(a.cmd("trk.phraseLine", 2, 0 | 1 << 8, (67 + 2) | 100 << 8));
    CHECK(view().note[1] == 67);
    CHECK(view().velocity[1] == 100);
    REQUIRE(a.cmd("trk.phraseLine", 2, 0 | 2 << 8, 0)); // OFF
    CHECK(view().note[2] == gui::screens::PhraseView::kNoteOff);
    REQUIRE(a.cmd("trk.phraseProps", 2, 0, 1 << 8 | 8)); // LPB 8
    CHECK(view().lpb == 8);
    REQUIRE(a.cmd("trk.phraseSelect", 2, -1));
    CHECK(view().playing == -1);
}

TEST_CASE("app tracker: song mode — the view and the edits are the song pattern's", "[app][tracker][trk]")
{
    Area a;
    REQUIRE(a.cmd("trk.mode", 1));
    REQUIRE(a.cmd("trk.pattern", 2));
    CHECK(a.view().songMode);
    CHECK(a.view().songPattern == 2);
    CHECK(a.view().patternLength == 64); // a new pattern

    CHECK_FALSE(a.cmd("trk.note", 9, 100, 72)); // row 100 is past a new pattern's 64 rows
    REQUIRE(a.cmd("trk.note", 9, 10 | (5 + 2) << 8, 72 | 64 << 8)); // track 10, row 10, C-5, INS 05, vel 64
    const auto& song = a.bus.project().song;
    REQUIRE(song.patterns.size() == 3);
    const auto* c = domain::trk::cellAt(song.patterns[2], 9, 0, 10);
    REQUIRE(c != nullptr);
    CHECK(c->note == 72);
    CHECK(c->instrument == 5);
    CHECK(c->volume == 64 * 128 / 127);
    CHECK(a.view().cells[9][10].instrument == 5);
}

TEST_CASE("app tracker: song mode edits — rows, velocity, clear, insert / delete; the step patterns untouched", "[app][tracker][trk]")
{
    Area a;
    REQUIRE(a.cmd("trk.mode", 1));
    const auto steps = a.bus.project().scenes[0].patterns[0];
    REQUIRE(a.cmd("trk.note", 0, 3, 60 | 100 << 8));
    CHECK(a.view().cells[0][3].note == 60);
    CHECK(a.view().cells[0][3].instrument == -1);
    REQUIRE(a.cmd("trk.velocity", 0, 3, 64));
    CHECK(a.view().cells[0][3].velocity == 63);
    REQUIRE(a.cmd("trk.noteAt", 0, 5 | (1 + 2) << 8, 62 | 127 << 8 | (64 - 4) << 16));
    CHECK(domain::trk::cellAt(a.bus.project().song.patterns[0], 0, 0, 5)->delay == -4);
    REQUIRE(a.cmd("trk.insertRow", 0, 0));
    CHECK(a.view().cells[0][4].note == 60);
    REQUIRE(a.cmd("trk.deleteRow", 0, 0));
    CHECK(a.view().cells[0][3].note == 60);
    REQUIRE(a.cmd("trk.clear", 0, 3));
    CHECK(a.view().cells[0][3].note == -1);
    CHECK(a.bus.project().scenes[0].patterns[0] == steps); // the step sequencer's patterns: untouched
    REQUIRE(a.cmd("trk.mode", 0));
    CHECK_FALSE(a.view().songMode);
}

TEST_CASE("app tracker: song mode OFF / CUT — trk.off writes the note stop; the view shows it (Developer 2026-12-08)",
          "[app][tracker][trk]")
{
    Area a;
    CHECK_FALSE(a.cmd("trk.off", 0, 4, 0)); // step mode: no OFF
    REQUIRE(a.cmd("trk.mode", 1));
    REQUIRE(a.cmd("trk.note", 0, 0 | (3 + 2) << 8, 60 | 100 << 8));
    REQUIRE(a.cmd("trk.off", 0, 4, 0));
    REQUIRE(a.cmd("trk.off", 1, 6, 1));
    const auto& pat = a.bus.project().song.patterns[0];
    REQUIRE(domain::trk::cellAt(pat, 0, 0, 4) != nullptr);
    CHECK(domain::trk::cellAt(pat, 0, 0, 4)->note == model::trk::kNoteOff);
    CHECK(domain::trk::cellAt(pat, 0, 0, 4)->instrument == model::trk::kNone);
    CHECK(domain::trk::cellAt(pat, 1, 0, 6)->note == model::trk::kNoteCut);
    CHECK(a.view().cells[0][4].note == -2);
    CHECK(a.view().cells[1][6].note == -3);
    REQUIRE(a.cmd("trk.off", 0, 0, 0)); // over a note: the note goes, the stop stays
    CHECK(domain::trk::cellAt(pat, 0, 0, 0)->note == model::trk::kNoteOff);
    REQUIRE(a.bus.undo());
    CHECK(domain::trk::cellAt(a.bus.project().song.patterns[0], 0, 0, 0)->note == 60);
}

TEST_CASE("app tracker: song mode BLOCK — trk.copy / trk.cut / trk.paste / trk.clearBlock on the song pattern", "[app][tracker][trk]")
{
    Area a;
    REQUIRE(a.cmd("trk.mode", 1));
    const auto steps = a.bus.project().scenes[0].patterns[0];
    REQUIRE(a.cmd("trk.note", 1, 2, 60 | 100 << 8));
    REQUIRE(a.cmd("trk.note", 2, 3, 64 | 100 << 8));
    REQUIRE(a.cmd("trk.copy", 1 | 2 << 8, 2 | 3 << 8)); // tracks 2–3, rows 2–3
    CHECK(a.view().clipTracks == 2);
    CHECK(a.view().clipRows == 2);
    REQUIRE(a.cmd("trk.paste", 5, 40));
    CHECK(a.view().cells[5][40].note == 60);
    CHECK(a.view().cells[6][41].note == 64);
    REQUIRE(a.cmd("trk.cut", 5 | 6 << 8, 40 | 41 << 8));
    CHECK(a.view().cells[5][40].note == -1);
    CHECK(a.view().cells[6][41].note == -1);
    REQUIRE(a.cmd("trk.paste", 0, 63)); // clipped at row 63: the clip's row 1 (track 2's note) is past the end
    CHECK(a.view().cells[0][63].note == 60);
    CHECK(a.bus.project().song.patterns[0].cells.size() == 3); // the two originals + the pasted one
    REQUIRE(a.cmd("trk.clearBlock", 0 | 15 << 8, 0 | 63 << 8));
    CHECK(a.bus.project().song.patterns[0].cells.empty());
    CHECK_FALSE(a.cmd("trk.clearBlock", 0 | 15 << 8, 0 | 63 << 8)); // nothing left
    CHECK(a.bus.project().scenes[0].patterns[0] == steps); // the step sequencer's patterns: untouched

    // Rows past 64 (a 256-row pattern) and the step clipboard kept apart.
    REQUIRE(a.cmd("trk.pattern", 1));
    REQUIRE(a.cmd("trk.note", 0, 0, 60 | 100 << 8)); // creates pattern 2
    a.edit().song.patterns[1].rows = 256;
    REQUIRE(a.cmd("trk.copy", 0, 0));
    REQUIRE(a.cmd("trk.paste", 3, 200));
    CHECK(domain::trk::cellAt(a.bus.project().song.patterns[1], 3, 0, 200) != nullptr);
    REQUIRE(a.cmd("trk.mode", 0));
    CHECK(a.view().clipTracks == 0); // step mode's own clipboard: nothing copied there
}

TEST_CASE("app tracker: trk.insParam edits an instrument's playback settings; the view shows them (M2)", "[app][tracker]")
{
    Area a;
    a.edit().samples.push_back({"sha256:aa", "$Lib/pad.wav", "Pad", {}});
    REQUIRE(domain::trackerSetInstrument(a.bus, 4, "sha256:aa"));
    using F = domain::InstrumentField;
    REQUIRE(a.cmd("trk.insParam", 4, static_cast<int>(F::Start), 500));
    REQUIRE(a.cmd("trk.insParam", 4, static_cast<int>(F::End), 2500));
    REQUIRE(a.cmd("trk.insParam", 4, static_cast<int>(F::Loop), 1));
    REQUIRE(a.cmd("trk.insParam", 4, static_cast<int>(F::Transpose), 7));
    CHECK_FALSE(a.cmd("trk.insParam", 4, 99, 1)); // no such field
    CHECK_FALSE(a.cmd("trk.insParam", 5, static_cast<int>(F::Start), 1)); // an empty slot
    const auto& play = a.view().instrumentPlay[4];
    CHECK(play.frames == 0); // no sample host here: not loaded
    CHECK(play.start == 500);
    CHECK(play.end == 2500);
    CHECK(play.loop);
    CHECK(play.transpose == 7);
    CHECK(a.view().instrumentPlay[5].volume == 127);
}
