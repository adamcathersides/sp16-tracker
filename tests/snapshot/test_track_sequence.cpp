// SEQUENCE against v1's frame (tests/snapshot/v1/track_sequence.dl): track 1, an empty 16-step pattern (no "sequence"
// view: the screen's empty state), BAR1 shown, TRIGGER TYPE FULL focused, the SEQUENCE strip.
#include "snapshot/Screens.h"

#include "gui/screens/sequence/SequenceView.h"

#include <algorithm>
#include <string>
#include <vector>

// Fork (freesp16-tracker): SEQUENCE has a TRACKER button between BAR and CLEAR (BAR is narrower), so the frame no
// longer matches v1's; the comparison stays, expected to fail, so a further change shows in the artifacts.
TEST_CASE("snapshot.track_sequence: SEQUENCE is v1's frame pixel for pixel", "[snapshot][!shouldfail]")
{
    snapshot::ShellFixture fx;
    snapshot::checkScreen(fx, "track.sequence", "track_sequence");
}

TEST_CASE("snapshot.track_sequence: SEQUENCE shows the TRACKER button (fork)", "[snapshot][tracker]")
{
    snapshot::ShellFixture fx;
    REQUIRE(fx.shell->open("track.sequence"));
    const auto& dl = fx.settle();
    int n = 0;
    for (const auto& c : dl.commands())
        if (c.op == gui::DrawCmd::Op::Text && dl.textOf(c) == "TRACKER")
            ++n;
    CHECK(n == 1);
}

// TRACK LENGTH: a 3-step track in a 32-step pattern shows its own length; a track following the pattern "n PTN".
TEST_CASE("snapshot.track_sequence: LENGTH shows the track's own length", "[snapshot]")
{
    snapshot::ShellFixture fx;
    static gui::screens::SequenceView view;
    view = {};
    view.length = 3;
    view.patternLength = 32;
    view.trackLength = 3;
    fx.views["sequence"] = &view;
    REQUIRE(fx.shell->open("track.sequence"));
    const auto texts = [&] {
        std::vector<std::string> out;
        const auto& dl = fx.settle();
        for (const auto& c : dl.commands())
            if (c.op == gui::DrawCmd::Op::Text)
                out.emplace_back(dl.textOf(c));
        return out;
    };
    auto t = texts();
    CHECK(std::count(t.begin(), t.end(), "LENGTH") == 1);
    CHECK(std::count(t.begin(), t.end(), "3") >= 1);
    view.trackLength = 0; // following the pattern: "32 PTN"
    view.length = 32;
    t = texts();
    CHECK(std::count(t.begin(), t.end(), "32 PTN") == 1);
}
