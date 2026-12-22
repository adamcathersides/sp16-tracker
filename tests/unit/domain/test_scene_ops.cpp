// domain::scenes: the scene-level edits the tracker still uses — the selection, TRACK NAME and XFADER groups — each
// edit one undo step restored bit-exactly, refusals as null.
#include "domain/SceneOps.h"

#include "edit/CommandBus.h"
#include "model/Project.h"

#include <catch_amalgamated.hpp>

#include <string>

using namespace domain::scenes;

namespace
{
bool run(edit::CommandBus& bus, std::unique_ptr<edit::Command> c)
{
    if (! c)
        return false;
    bus.execute(std::move(c));
    return true;
}

// A project with some content: scene 1 named, track 3 with its own volume, pattern 1 of scene 1 muting track 3.
std::unique_ptr<model::Project> sample()
{
    auto p = model::newProject();
    auto& s = p->scenes[0];
    s.name = "INTRO";
    s.tracks[2].volume = 77;
    auto& pat = s.patterns[0];
    pat.length = 16;
    pat.trackMutes[2] = true;
    return p;
}
} // namespace

TEST_CASE("scenes: selection")
{
    edit::CommandBus bus(sample());
    const auto depth = bus.history().undoDepth();
    REQUIRE(run(bus, setCurrent(bus.project(), 4, 2)));
    CHECK(bus.project().settings.currentScene == 4);
    CHECK(bus.project().settings.currentPattern == 2);
    CHECK(bus.history().undoDepth() == depth); // a selection is not an undo step
    CHECK_FALSE(setCurrent(bus.project(), 4, 2));

    // A pattern of a scene with a SCENE BPM sets the tempo; a scene without one keeps it.
    const double tempo = bus.project().settings.tempo;
    REQUIRE(run(bus, setCurrent(bus.project(), 3, 0)));
    CHECK(bus.project().settings.tempo == tempo);
    auto withBpm = sample();
    withBpm->scenes[5].bpm = 93.5;
    edit::CommandBus bpmBus(std::move(withBpm));
    REQUIRE(run(bpmBus, setCurrent(bpmBus.project(), 5, 1)));
    CHECK(bpmBus.project().settings.tempo == 93.5);
}

TEST_CASE("scenes: TRACK NAME — trimmed, at most 16 characters, empty again, one undo step each")
{
    edit::CommandBus bus(sample());
    CHECK(normalizeTrackName("  KICK  ") == "KICK");
    CHECK(normalizeTrackName("ABCDEFGHIJKLMNOPQRS") == "ABCDEFGHIJKLMNOP");
    const std::string turtle = "\xC5\xBC\xC3\xB3\xC5\x82w "; // "żółw ": 5 code points, 8 bytes
    CHECK(normalizeTrackName(turtle + turtle + turtle + turtle) ==
          "\xC5\xBC\xC3\xB3\xC5\x82w \xC5\xBC\xC3\xB3\xC5\x82w \xC5\xBC\xC3\xB3\xC5\x82w \xC5\xBC"); // 16 code points
    CHECK(normalizeTrackName("ABCDEFGHIJKLMNO PQ") == "ABCDEFGHIJKLMNO"); // the cut ends on a space: dropped
    REQUIRE(run(bus, renameTrack(bus.project(), 2, 5, " CLAP ")));
    CHECK(bus.project().scenes[2].tracks[5].name == "CLAP");
    CHECK_FALSE(renameTrack(bus.project(), 2, 5, "CLAP")); // unchanged: nothing
    CHECK_FALSE(renameTrack(bus.project(), 2, 16, "X"));   // no such track
    REQUIRE(run(bus, renameTrack(bus.project(), 2, 5, "")));
    CHECK(bus.project().scenes[2].tracks[5].name.empty()); // the sample's name again
    REQUIRE(bus.undo());
    CHECK(bus.project().scenes[2].tracks[5].name == "CLAP");
    REQUIRE(bus.undo());
    CHECK(bus.project().scenes[2].tracks[5].name.empty());
}

TEST_CASE("scenes: XFADER groups per pattern")
{
    edit::CommandBus bus(sample());
    const auto& pat = [&]() -> const model::Pattern& { return bus.project().scenes[2].patterns[5]; };
    for (int t = 0; t < core::kTracks; ++t) // a pattern never set: 1–8 in A, 9–16 in B
        CHECK(pat().xfadeB[static_cast<std::size_t>(t)] == (t >= 8));
    REQUIRE(run(bus, setXfadeGroup(bus.project(), 2, 5, 0, true)));
    CHECK(pat().xfadeB[0]);
    CHECK_FALSE(bus.project().scenes[2].patterns[4].xfadeB[0]); // the other patterns keep theirs
    CHECK_FALSE(setXfadeGroup(bus.project(), 2, 5, 0, true));    // no change, no command
    CHECK_FALSE(setXfadeGroup(bus.project(), 2, 5, 16, false));  // out of range
    REQUIRE(bus.undo());                                         // one step
    CHECK_FALSE(pat().xfadeB[0]);
}
