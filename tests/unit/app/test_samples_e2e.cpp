// End to end in the application's wiring: a WAV in the library, a project whose track 1 plays it, the project
// installed through domain::EngineSync, the sample loaded by SampleHost (workers → pool → slot → EngineBridge), then a
// pad hit on the engine host's device callback must sound; clearing the model's sample silences the next hit.
#include "app/EngineHost.h"
#include "app/SampleHost.h"
#include "app/SettingsValues.h"
#include "app/UiRouter.h"
#include "app/UiSync.h"
#include "app/views/Areas.h"
#include "gui/screens/browse/BrowseView.h"
#include "gui/core/UiState.h"
#include "gui/screens/tracker/ArrangerView.h"
#include "gui/screens/tracker/TrackerView.h"

#include "deck/base/threads/ThreadMap.h"
#include "edit/CommandBus.h"
#include "engine/bridge/EngineBridge.h"
#include "engine/seq/TrackerPlayer.h"
#include "model/Project.h"

#include <catch_amalgamated.hpp>

#include <cmath>
#include <cstdio>
#include <cstdint>
#include <filesystem>
#include <fstream>
#include <string>
#include <vector>

namespace fs = std::filesystem;

namespace
{
void put32(std::ofstream& f, std::uint32_t v) { f.write(reinterpret_cast<const char*>(&v), 4); }
void put16(std::ofstream& f, std::uint16_t v) { f.write(reinterpret_cast<const char*>(&v), 2); }

// A mono 16-bit 44.1 kHz WAV: a 220 Hz sine at half scale (little-endian host).
void writeTone(const fs::path& file, int frames)
{
    std::ofstream f(file, std::ios::binary);
    f.write("RIFF", 4);
    put32(f, static_cast<std::uint32_t>(36 + frames * 2));
    f.write("WAVEfmt ", 8);
    put32(f, 16);
    put16(f, 1);
    put16(f, 1);
    put32(f, 44100);
    put32(f, 44100 * 2);
    put16(f, 2);
    put16(f, 16);
    f.write("data", 4);
    put32(f, static_cast<std::uint32_t>(frames * 2));
    for (int i = 0; i < frames; ++i)
        put16(f, static_cast<std::uint16_t>(static_cast<std::int16_t>(
                     16000.0 * std::sin(2.0 * 3.14159265358979 * 220.0 * i / 44100.0))));
}

struct Rig
{
    explicit Rig(const fs::path& lib)
        : samples(base::threads::ThreadMap {}, lib, [] { return fs::path {}; }), engine()
    {
        samples.attach(engine);
        bus.setApplyHook([this](const edit::ChangeSet& c, const model::Project& p) { engine.sync().apply(c, p); });
    }
    ~Rig()
    {
        bus.setApplyHook({});
        samples.detach();
    }
    // Runs `periods` device periods; returns the peak of MAIN L.
    float run(int periods)
    {
        float peak = 0;
        std::vector<float> l(256), r(256);
        float* outs[] = {l.data(), r.data()}; // logical MAIN L / R
        deck::audioio::Block b;
        b.out = outs;
        b.numOut = 2;
        b.frames = 256;
        for (int i = 0; i < periods; ++i)
        {
            engine.process(b);
            engine.collect();
            samples.frame();
            for (float v : l)
                peak = std::max(peak, std::abs(v));
        }
        return peak;
    }
    // Pumps the sample workers until track 1 of scene 1 is installed (or a timeout).
    bool waitLoaded()
    {
        for (int i = 0; i < 2000; ++i)
        {
            samples.workers().drain();
            run(1);
            if (samples.tracks().current(core::SceneIndex(0), core::TrackIndex(0)) != nullptr &&
                ! samples.tracks().loading(core::SceneIndex(0), core::TrackIndex(0)))
                return true;
        }
        return false;
    }
    app::SampleHost samples; // before the engine: the pool outlives the engine's references
    app::EngineHost engine;
    edit::CommandBus bus;
};
} // namespace

TEST_CASE("app: a project's sample loads, reaches the engine and sounds on a pad")
{
    const auto lib = fs::path(APP_ARTIFACT_DIR) / "app" / "samples-e2e";
    fs::remove_all(lib);
    fs::create_directories(lib / "Samples");
    writeTone(lib / "Samples" / "tone.wav", 44100);

    Rig rig(lib);
    auto project = std::make_unique<model::Project>(rig.bus.project());
    model::SampleRef ref {"sha256:tone", "$Lib/Samples/tone.wav", "tone", {}};
    project->samples.push_back(ref);
    project->scenes[0].tracks[0].playback.sample = ref.id;
    rig.engine.sync().installProject(*project);
    REQUIRE(rig.waitLoaded());
    rig.run(8); // the install message drains
    CHECK(rig.run(4) < 1e-6f); // nothing plays before the pad

    rig.engine.bridge().postNote({.pad = 0, .track = 0, .velocity = 127});
    CHECK(rig.run(16) > 0.01f);
    CHECK(rig.engine.sync().stats().failed == 0);
}

// Fork, tracker-first: the tracker song in the app's wiring — instrument 01 holds the tone (SampleHost's pool), song
// pattern 00 has one note with INS 01 on a track with no sample of its own; PLAY must sound it (as the pads do).
TEST_CASE("app: a tracker song's note with an instrument sounds when the transport plays", "[trk]")
{
    const auto lib = fs::path(APP_ARTIFACT_DIR) / "app" / "samples-e2e-trk";
    fs::remove_all(lib);
    fs::create_directories(lib / "Samples");
    writeTone(lib / "Samples" / "tone.wav", 44100);

    Rig rig(lib);
    auto project = std::make_unique<model::Project>(rig.bus.project());
    model::SampleRef ref {"sha256:tone", "$Lib/Samples/tone.wav", "tone", {}};
    project->samples.push_back(ref);
    project->instruments.resize(1);
    project->instruments[0].playback.sample = ref.id;
    project->instruments[0].name = "tone";
    model::TrkCell c;
    c.track = 2;
    c.row = 0;
    c.note = 60;
    c.instrument = 0;
    project->song.patterns.resize(1);
    project->song.patterns[0].cells.push_back(c);
    project->song.order = {0};
    rig.engine.sync().installProject(*project);
    rig.samples.syncInstruments(*project);
    for (int i = 0; i < 2000 && (rig.samples.instruments().current(core::SceneIndex(0), core::TrackIndex(0)) == nullptr ||
                                  rig.samples.instruments().loading(core::SceneIndex(0), core::TrackIndex(0)));
         ++i)
    {
        rig.samples.workers().drain();
        rig.run(1);
    }
    REQUIRE(rig.samples.instruments().current(core::SceneIndex(0), core::TrackIndex(0)) != nullptr);
    REQUIRE(rig.engine.bridge().install(engine::bridge::InstallKind::Song, 0, 0, engine::seq::buildSong(project->song)));
    rig.run(8);
    CHECK(rig.run(4) < 1e-6f); // stopped: silence

    REQUIRE(rig.engine.bridge().transport(engine::TransportCmd::Play));
    CHECK(rig.run(32) > 0.01f);
    // A note rings on past the rows after it (Developer 2026-12-22, the 0.9.0 pre-merge build: "each note is being
    // stopped on the next tick"): the 1 s tone still sounds 4–6 rows later (120 BPM, LPB 4: a row ≈ 21.5 periods).
    CHECK(rig.run(60) > 0.01f);
    CHECK(rig.run(30) > 0.01f);

    // STOP silences it (Developer 2026-12-08: "the samples continue to the end"); the tone is a second long, so without
    // the stop's choke it would still sound here.
    REQUIRE(rig.engine.bridge().transport(engine::TransportCmd::Stop, 1));
    rig.run(8); // the choke's short fade
    CHECK(rig.run(8) < 1e-6f);

    // An OFF in the song stops the one-shot sample too (Developer 2026-12-08: "OFF should stop all notes"): row 0 the
    // note, row 2 OFF (120 BPM, LPB 4: 0.25 s = 43 periods in), the tone (1 s) silent well before its end.
    auto withOff = project->song;
    model::TrkCell off;
    off.track = 2;
    off.row = 2;
    off.note = model::trk::kNoteOff;
    withOff.patterns[0].cells.push_back(off);
    withOff.patterns[0].rows = 16;
    REQUIRE(rig.engine.bridge().install(engine::bridge::InstallKind::Song, 0, 0, engine::seq::buildSong(withOff)));
    rig.run(4);
    REQUIRE(rig.engine.bridge().transport(engine::TransportCmd::Play));
    CHECK(rig.run(30) > 0.01f); // row 0's note sounds
    rig.run(24);                 // past row 2's OFF (and its release)
    CHECK(rig.run(8) < 1e-6f);   // without the OFF the tone would still sound here
}

// The same through the app's TRACKER commands (the regression of 2026-12-07: PLAY was silent because the frame hook
// sent the song only when the project was replaced, never after an edit): instrument 01 loaded with LOAD INSTRUMENT,
// a note entered with trk.note (song mode, INS 01), the frame hook sends the song, PLAY sounds it.
TEST_CASE("app: a note entered on TRACKER after start-up is in the song the engine plays", "[trk]")
{
    const auto lib = fs::path(APP_ARTIFACT_DIR) / "app" / "samples-e2e-trk2";
    fs::remove_all(lib);
    fs::create_directories(lib / "Samples");
    writeTone(lib / "Samples" / "tone.wav", 44100);

    Rig rig(lib);
    app::AppContext ctx;
    ctx.bus = &rig.bus;
    ctx.engine = &rig.engine;
    ctx.samples = &rig.samples;
    app::UiRouter router;
    app::registerTrackArea(router, ctx);
    rig.engine.sync().installProject(rig.bus.project());
    router.frame(0); // start-up: the (empty) song goes to the engine
    rig.run(8);

    // LOAD INSTRUMENT: tone.wav into instrument 01.
    REQUIRE(router.command({"browse.open", 0, 0, 0}));
    const auto rowOf = [&](std::string_view name) {
        const auto* b = static_cast<const gui::screens::BrowseView*>(router.view("browse"));
        for (std::size_t i = 0; i < b->rows.size(); ++i)
            if (b->rows[i].name == name)
                return static_cast<int>(i);
        return -1;
    };
    REQUIRE(router.command({"browse.toggle", 0, 0, 0}));
    REQUIRE(router.command({"browse.toggle", rowOf("Samples"), 0, 0}));
    REQUIRE(router.command({"browse.loadInstrument", 0, rowOf("tone.wav"), 0}));
    for (int i = 0; i < 2000 && (rig.bus.project().instruments.empty() ||
                                  rig.samples.instruments().current(core::SceneIndex(0), core::TrackIndex(0)) == nullptr);
         ++i)
    {
        rig.samples.workers().drain();
        rig.samples.frame();
        rig.samples.syncInstruments(rig.bus.project());
        rig.run(1);
    }
    REQUIRE_FALSE(rig.bus.project().instruments.empty());

    // EDIT: a pad's note at row 0 of track 3 with INS 01 (b = row | (instrument + 2) << 8, c = note | velocity << 8).
    REQUIRE(router.command({"trk.note", 2, 0 | (0 + 2) << 8, 60 | 100 << 8}));
    router.frame(16); // the hook sends the edited song
    rig.run(8);
    CHECK(rig.run(4) < 1e-6f);
    REQUIRE(rig.engine.bridge().transport(engine::TransportCmd::Play));
    CHECK(rig.run(32) > 0.01f);
}


TEST_CASE("app: LIVE's queue — trk.queue starts a pattern where the playing pass ends; the engine reports it (P3c); "
          "start-up is ARRANGEMENT; the arranger view shows the mode (Developer 2026-12-11)",
          "[trk]")
{
    const auto lib = fs::path(APP_ARTIFACT_DIR) / "app" / "samples-e2e-queue";
    fs::remove_all(lib);
    fs::create_directories(lib / "Samples");
    Rig rig(lib);
    app::SettingsValues settings;
    app::AppContext ctx;
    ctx.bus = &rig.bus;
    ctx.engine = &rig.engine;
    ctx.samples = &rig.samples;
    ctx.settings = &settings;
    app::UiRouter router;
    app::registerTrackArea(router, ctx);
    rig.engine.sync().installProject(rig.bus.project());
    settings.set("tracker.livePattern", 0, 9.0f); // LIVE looped 09 when the app was closed last time
    router.frame(0); // the song (the edited pattern 01 looping) goes to the engine — ARRANGEMENT, not 09
    rig.run(4);
    CHECK(rig.engine.feed().trackerLive == -1);
    CHECK(rig.engine.feed().trackerQueued == -2);
    CHECK(settings.get("tracker.livePattern", 0) == -1.0f);
    const auto* a = static_cast<const gui::screens::ArrangerView*>(router.view("arranger"));
    REQUIRE(a != nullptr);
    CHECK(a->live == -1);

    // Stopped: a queued pattern is the song at once.
    REQUIRE(router.command({"trk.queue", 4, 0, 0}));
    rig.run(4);
    CHECK(rig.engine.feed().trackerLive == 4);
    CHECK(settings.get("tracker.livePattern", 0) == 4.0f);
    CHECK(settings.get("tracker.pattern", 0) == 4.0f); // the TRACKER shows it
    a = static_cast<const gui::screens::ArrangerView*>(router.view("arranger"));
    CHECK(a->live == 4); // LIVE

    // Playing: the next one waits for the pass end (pattern 05: 64 rows at LPB 4 = 16 beats).
    REQUIRE(rig.engine.bridge().transport(engine::TransportCmd::Play));
    rig.run(8);
    REQUIRE(router.command({"trk.queue", 7, 0, 0}));
    rig.run(8);
    CHECK(rig.engine.feed().trackerLive == 4);
    CHECK(rig.engine.feed().trackerQueued == 7);
    router.frame(32); // an ordinary sync does not re-send (or jump to) what is queued
    rig.run(8);
    CHECK(rig.engine.feed().trackerQueued == 7);
    // Back to the song: queued too.
    REQUIRE(router.command({"trk.queue", -1, 0, 0}));
    rig.run(4);
    CHECK(rig.engine.feed().trackerQueued == -1);
    a = static_cast<const gui::screens::ArrangerView*>(router.view("arranger"));
    CHECK(a->live == -1);   // ARRANGEMENT asked for …
    CHECK(a->queued == -1); // … from where the loop ends
}

// ARRANGER (DESIGN-v2 §2c): arr.* edit the order list in the app's wiring; the song the engine plays follows; the
// context bar's readout says POS · PAT · ROW; with FOLLOW on TRACKER's pattern follows the playing position.
TEST_CASE("app: ARRANGER — arr.* edit the order list; POS · PAT · ROW and FOLLOW track the playing position", "[trk][arranger]")
{
    const auto lib = fs::path(APP_ARTIFACT_DIR) / "app" / "samples-e2e-arranger";
    fs::remove_all(lib);
    fs::create_directories(lib / "Samples");
    Rig rig(lib);
    app::SettingsValues settings;
    app::AppContext ctx;
    ctx.bus = &rig.bus;
    ctx.engine = &rig.engine;
    ctx.samples = &rig.samples;
    ctx.settings = &settings;
    app::UiRouter router;
    app::registerTrackArea(router, ctx);
    rig.engine.sync().installProject(rig.bus.project());
    settings.set("tracker.pattern", 0, 2.0f); // TRACKER edits pattern 02
    settings.set("tracker.follow", 0, 1.0f);

    // An empty order list: one position, the edited pattern. REPEAT makes it the song's position 00 (and 01).
    const auto* a = static_cast<const gui::screens::ArrangerView*>(router.view("arranger"));
    REQUIRE(a != nullptr);
    CHECK(a->implicit);
    CHECK(a->count == 1);
    CHECK(a->pattern[0] == 2);
    REQUIRE(router.command({"arr.rows", 2, 8, 0})); // pattern 02: 8 rows (2 beats)
    REQUIRE(router.command({"arr.colour", 2, 0x3A7FD0, 0})); // COLOUR from the knob: not a recent colour
    a = static_cast<const gui::screens::ArrangerView*>(router.view("arranger"));
    CHECK(a->recentCount == 0);
    // From the picker (c = 1, Developer 2026-12-12): first in the RECENT row, no duplicates, newest first.
    REQUIRE(router.command({"arr.colour", 2, 0x102030, 1}));
    REQUIRE(router.command({"arr.colour", 2, 0xFF8000, 1}));
    REQUIRE(router.command({"arr.colour", 2, 0x102030, 1}));
    REQUIRE(a->setName);
    a->setName(2, "Verse"); // NAME
    a = static_cast<const gui::screens::ArrangerView*>(router.view("arranger"));
    CHECK(a->colour[0] == 0x102030);
    REQUIRE(a->recentCount == 2);
    CHECK(a->recent[0] == 0x102030);
    CHECK(a->recent[1] == 0xFF8000);
    CHECK(settings.list("arranger.recentColours") == std::vector<std::string> {"102030", "FF8000"});
    CHECK(static_cast<const gui::screens::TrackerView*>(router.view("tracker"))->songPatternColour == 0x102030);
    CHECK(static_cast<const gui::screens::TrackerView*>(router.view("tracker"))->patternColour[2] == 0x102030);
    CHECK(std::string(a->name[0].data()) == "Verse");
    CHECK(std::string(static_cast<const gui::screens::TrackerView*>(router.view("tracker"))->songPatternName.data()) == "Verse");
    REQUIRE(router.command({"arr.op", 2, 0, 0}));   // REPEAT
    REQUIRE(router.command({"arr.op", 0, 1, 0}));   // NEW after position 01: pattern 00 (free), 8 rows
    a = static_cast<const gui::screens::ArrangerView*>(router.view("arranger"));
    CHECK_FALSE(a->implicit);
    REQUIRE(a->count == 3);
    CHECK(a->pattern[2] == 0);
    CHECK(a->rows[2] == 8);
    CHECK(rig.bus.project().song.order == std::vector<int> {2, 2, 0});
    REQUIRE(router.command({"arr.pattern", 1, 5, 0}));
    CHECK(rig.bus.project().song.order == std::vector<int> {2, 5, 0});
    CHECK_FALSE(router.command({"arr.op", 9, 0, 0}));

    // Stopped: the readout shows the edited pattern.
    gui::UiState st;
    app::syncSongPlace(st, rig.bus.project(), nullptr, settings);
    CHECK(st.position.view() == "--\xC2\xB7" "02\xC2\xB7--");
    CHECK(st.positionCaption == "POS \xC2\xB7 PAT \xC2\xB7 ROW");

    // Playing: the song (order 02, 05, 00) plays; past position 00 (8 rows) the readout and TRACKER follow.
    router.frame(0); // the song to the engine
    rig.run(4);
    REQUIRE(rig.engine.bridge().transport(engine::TransportCmd::Play));
    // 120 BPM, LPB 4: a row = 0.125 s = 5512 frames ≈ 21.5 periods; row 10 (position 01, pattern 05) ≈ 216 periods.
    rig.run(230);
    const auto feed = rig.engine.feed();
    REQUIRE(feed.playing);
    REQUIRE(feed.trackerRow >= 8);
    REQUIRE(feed.trackerRow < 16);
    app::syncSongPlace(st, rig.bus.project(), &feed, settings);
    char want[48];
    std::snprintf(want, sizeof want, "01\xC2\xB7" "05\xC2\xB7%02d", feed.trackerRow - 8);
    CHECK(st.position.view() == want);
    CHECK(settings.get("tracker.pattern", 0) == 5.0f); // FOLLOW: TRACKER shows the playing pattern
    a = static_cast<const gui::screens::ArrangerView*>(router.view("arranger"));
    CHECK(a->playingPos == 1);
    // FOLLOW off: it stays.
    settings.set("tracker.follow", 0, 0.0f);
    settings.set("tracker.pattern", 0, 2.0f);
    app::syncSongPlace(st, rig.bus.project(), &feed, settings);
    CHECK(settings.get("tracker.pattern", 0) == 2.0f);
}

// 0.3.0: ARRANGER LOOP (arr.loop) and JUMP (arr.jump) through the app's wiring: the loop reaches the song the engine
// plays and the context bar's tag; JUMP stopped = where PLAY starts, playing = at the next row; not in LIVE mode.
TEST_CASE("app: ARRANGER LOOP and JUMP — arr.loop / arr.jump, the engine plays the range, the readout tags it", "[trk][arranger]")
{
    const auto lib = fs::path(APP_ARTIFACT_DIR) / "app" / "samples-e2e-loop";
    fs::remove_all(lib);
    fs::create_directories(lib / "Samples");
    Rig rig(lib);
    app::SettingsValues settings;
    app::AppContext ctx;
    ctx.bus = &rig.bus;
    ctx.engine = &rig.engine;
    ctx.samples = &rig.samples;
    ctx.settings = &settings;
    app::UiRouter router;
    app::registerTrackArea(router, ctx);
    rig.engine.sync().installProject(rig.bus.project());
    settings.set("tracker.pattern", 0, 0.0f);
    REQUIRE(router.command({"arr.rows", 0, 8, 0})); // pattern 00: 8 rows (2 beats)
    REQUIRE(router.command({"arr.op", 1, 0, 0}));   // CLONE: 00, 01
    REQUIRE(router.command({"arr.op", 1, 1, 0}));   // CLONE: 00, 01, 02 (8 rows each)
    REQUIRE(rig.bus.project().song.order.size() == 3);

    // LOOP 01, then SHIFT + LOOP at 02: 01–02. The view, the readout's tag.
    REQUIRE(router.command({"arr.loop", 1, 0, 0}));
    REQUIRE(router.command({"arr.loop", 2, 1, 0}));
    const auto* a = static_cast<const gui::screens::ArrangerView*>(router.view("arranger"));
    REQUIRE(a != nullptr);
    CHECK(a->loopStart == 1);
    CHECK(a->loopEnd == 2);
    gui::UiState st;
    app::syncSongPlace(st, rig.bus.project(), nullptr, settings);
    CHECK(st.positionTag.view() == "LOOP 01\xE2\x80\x93" "02");

    // Stopped: JUMP to 02 = PLAY starts there.
    router.frame(0);
    rig.run(4);
    REQUIRE(router.command({"arr.jump", 2, 0, 0}));
    rig.run(4);
    CHECK(rig.engine.feed().trackerCue == 16);
    a = static_cast<const gui::screens::ArrangerView*>(router.view("arranger"));
    CHECK(a->cuePos == 2);
    CHECK_FALSE(router.command({"arr.jump", 7, 0, 0})); // no such position

    // Playing from 02 (rows 16–23); at its end the loop goes back to 01 (row 8), not on to the song's start.
    REQUIRE(rig.engine.bridge().transport(engine::TransportCmd::Play));
    rig.run(8); // a row ≈ 21.5 periods at 120 BPM, LPB 4
    REQUIRE(rig.engine.feed().playing);
    CHECK(rig.engine.feed().trackerRow >= 16);
    CHECK(rig.engine.feed().trackerCue == 16); // the start point stays until changed (Developer 2026-12-12)
    rig.run(8 * 22); // past row 24
    CHECK(rig.engine.feed().trackerRow >= 8);
    CHECK(rig.engine.feed().trackerRow < 16);

    // Playing: JUMP to 00 lands at the next row.
    REQUIRE(router.command({"arr.jump", 0, 0, 0}));
    rig.run(30);
    CHECK(rig.engine.feed().trackerRow >= 0);
    CHECK(rig.engine.feed().trackerRow < 3);

    // LOOP inside the loop: off; the tag goes.
    REQUIRE(router.command({"arr.loop", 1, 0, 0}));
    app::syncSongPlace(st, rig.bus.project(), nullptr, settings);
    CHECK(st.positionTag.view().empty());
    CHECK(rig.bus.project().song.loopStart == -1);

    // LIVE mode: no JUMP.
    REQUIRE(router.command({"trk.queue", 1, 0, 0}));
    CHECK_FALSE(router.command({"arr.jump", 0, 0, 0}));
}

// 0.2.0 (Developer 2026-12-12): VOL — the level of what the track plays, held from its row on (with or without a note),
// not the mixer fader; back to full when the song stops.
TEST_CASE("app: a song's VOL changes the level of the playing note and holds; STOP lets go", "[trk]")
{
    const auto lib = fs::path(APP_ARTIFACT_DIR) / "app" / "samples-e2e-vol";
    fs::remove_all(lib);
    fs::create_directories(lib / "Samples");
    writeTone(lib / "Samples" / "tone.wav", 44100 * 4); // long enough to ring through the rows

    Rig rig(lib);
    auto project = std::make_unique<model::Project>(rig.bus.project());
    model::SampleRef ref {"sha256:tone", "$Lib/Samples/tone.wav", "tone", {}};
    project->samples.push_back(ref);
    project->instruments.resize(1);
    project->instruments[0].playback.sample = ref.id;
    model::TrkCell note;
    note.track = 2;
    note.row = 0;
    note.note = 60;
    note.instrument = 0;
    model::TrkCell half; // row 4 (0.5 s at 120 BPM, LPB 4): VOL 40 = half, no note
    half.track = 2;
    half.row = 4;
    half.level = 0x40;
    project->song.patterns.resize(1);
    project->song.patterns[0].rows = 64;
    project->song.patterns[0].cells = {note, half};
    project->song.order = {0};
    rig.engine.sync().installProject(*project);
    rig.samples.syncInstruments(*project);
    for (int i = 0; i < 2000 && (rig.samples.instruments().current(core::SceneIndex(0), core::TrackIndex(0)) == nullptr ||
                                  rig.samples.instruments().loading(core::SceneIndex(0), core::TrackIndex(0)));
         ++i)
    {
        rig.samples.workers().drain();
        rig.run(1);
    }
    REQUIRE(rig.samples.instruments().current(core::SceneIndex(0), core::TrackIndex(0)) != nullptr);
    REQUIRE(rig.engine.bridge().install(engine::bridge::InstallKind::Song, 0, 0, engine::seq::buildSong(project->song)));
    rig.run(8);
    REQUIRE(rig.engine.bridge().transport(engine::TransportCmd::Play));
    rig.run(20);                      // the attack
    const float full = rig.run(40);   // rows 0–3 (≈ 0.23 s): full level
    rig.run(30);                      // past row 4 (86 periods = 0.5 s)
    const float after = rig.run(40);  // VOL 40 holds
    REQUIRE(full > 0.01f);
    CHECK(after == Catch::Approx(full * 0.5f).epsilon(0.1));
    REQUIRE(rig.engine.bridge().transport(engine::TransportCmd::Stop, 1));
    rig.run(16);
    CHECK(rig.run(8) < 1e-6f);
}

// Diagnostic (hidden; Developer's unit project, 2026-12-22): SP16_DIAG_BUNDLE = a .sixteen bundle, SP16_DIAG_LIB = a
// library folder whose Samples/ holds its samples by file name. Plays the song and prints MAIN's peak per row.
#include "services/store/Bundle.h"
#include "app/GuiHost.h"
#include "deck/platforms/shared/display/MemorySurface.h"
#include <cstdlib>
TEST_CASE("diag: a unit project's song, MAIN per row", "[.diag]")
{
    const char* b = std::getenv("SP16_DIAG_BUNDLE");
    const char* l = std::getenv("SP16_DIAG_LIB");
    REQUIRE(b != nullptr);
    REQUIRE(l != nullptr);
    auto opened = services::store::openBundle(b);
    REQUIRE(opened.ok());
    auto project = std::move(opened.value().project);
    for (auto& s : project->samples)
        s.path = "$Lib/Samples/" + fs::path(s.path).filename().string();
    Rig rig(l);
    rig.engine.sync().installProject(*project);
    rig.samples.syncInstruments(*project);
    for (int i = 0; i < 4000; ++i)
    {
        bool busy = false;
        for (int k = 0; k < static_cast<int>(project->instruments.size()); ++k)
            busy = busy || rig.samples.instruments().current(core::SceneIndex(k / 16), core::TrackIndex(k % 16)) == nullptr ||
                   rig.samples.instruments().loading(core::SceneIndex(k / 16), core::TrackIndex(k % 16));
        if (! busy)
            break;
        rig.samples.workers().drain();
        rig.run(1);
    }
    REQUIRE(rig.engine.bridge().install(engine::bridge::InstallKind::Song, 0, 0, engine::seq::buildSong(project->song)));
    rig.run(8);
    REQUIRE(rig.engine.bridge().transport(engine::TransportCmd::Play));
    const double rowPeriods = 60.0 / project->settings.tempo / 4.0 * 44100.0 / 256.0;
    std::printf("tempo %.1f, %.2f periods per row\n", project->settings.tempo, rowPeriods);
    double acc = 0;
    for (int row = 0; row < 48; ++row)
    {
        acc += rowPeriods;
        const int n = static_cast<int>(acc);
        acc -= n;
        // the row in 4 quarters
        std::printf("row %2d:", row);
        for (int q = 0; q < 4; ++q)
            std::printf(" %.3f", static_cast<double>(rig.run(q < 3 ? n / 4 : n - 3 * (n / 4))));
        std::printf("\n");
    }
}

// The same with the app's GUI frame loop running (GuiHost: the views, TRACKER's song sync, the surface).
TEST_CASE("diag: a unit project's song through the app's frame loop, MAIN per row", "[.diag]")
{
    const char* b = std::getenv("SP16_DIAG_BUNDLE");
    const char* l = std::getenv("SP16_DIAG_LIB");
    REQUIRE(b != nullptr);
    REQUIRE(l != nullptr);
    auto opened = services::store::openBundle(b);
    REQUIRE(opened.ok());
    auto project = std::move(opened.value().project);
    for (auto& s : project->samples)
        s.path = "$Lib/Samples/" + fs::path(s.path).filename().string();
    Rig rig(l);
    app::SettingsValues settings;
    app::AppContext ctx;
    ctx.settings = &settings;
    ctx.samples = &rig.samples;
    app::GuiHost gui(rig.bus, &rig.engine, "", {}, ctx);
    deck::platform::shared::MemorySurface surface({800, 480});
    double now = 1000.0;
    const auto step = [&](int periods)
    {
        float peak = 0;
        for (int i = 0; i < periods; ++i)
        {
            peak = std::max(peak, rig.run(1));
            now += 256.0 / 44.1;
            gui.frame(surface, now);
        }
        return peak;
    };
    rig.bus.replaceProject(std::make_unique<model::Project>(*project));
    rig.samples.syncInstruments(rig.bus.project());
    for (int i = 0; i < 4000; ++i)
    {
        bool busy = false;
        for (int k = 0; k < static_cast<int>(project->instruments.size()); ++k)
            busy = busy || rig.samples.instruments().current(core::SceneIndex(k / 16), core::TrackIndex(k % 16)) == nullptr ||
                   rig.samples.instruments().loading(core::SceneIndex(k / 16), core::TrackIndex(k % 16));
        if (! busy)
            break;
        rig.samples.workers().drain();
        step(1);
    }
    step(20);
    REQUIRE(rig.engine.bridge().transport(engine::TransportCmd::Play));
    const double rowPeriods = 60.0 / project->settings.tempo / 4.0 * 44100.0 / 256.0;
    double acc = 0;
    for (int row = 0; row < 32; ++row)
    {
        acc += rowPeriods;
        const int n = static_cast<int>(acc);
        acc -= n;
        std::printf("row %2d:", row);
        for (int q = 0; q < 4; ++q)
            std::printf(" %.3f", static_cast<double>(step(q < 3 ? n / 4 : n - 3 * (n / 4))));
        std::printf("\n");
    }
}
