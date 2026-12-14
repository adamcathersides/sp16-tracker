// The popup goldens (tests/snapshot/v1/popup-<id>.dl): each popup opened over HOME by id (shell->open(id), as v1's
// capture did), two settle frames, compared with the reference frame pixel for pixel. The references were v1's frames
// until the larger text styles; they are v2's own frames since (tests/snapshot/v1/README.md).
#include "deck/boards/sp16/Controls.h"
#include "gui/popups/FxSelectView.h"
#include "snapshot/Fixture.h"

#include <catch_amalgamated.hpp>

#include <algorithm>
#include <functional>
#include <string>
#include <vector>

namespace
{
using Prepare = std::function<void(snapshot::ShellFixture&)>;

snapshot::Diff popupDiff(std::string_view id, const Prepare& prepare = {})
{
    snapshot::ShellFixture fx;
    if (prepare)
        prepare(fx);
    REQUIRE(fx.shell->open(id));
    return fx.against("popup-" + std::string(id));
}

void check(const snapshot::Diff& d)
{
    INFO("differing " << d.differing << " in [" << d.x0 << "," << d.y0 << " – " << d.x1 << "," << d.y1 << "]");
    CHECK(d.same());
}
} // namespace

TEST_CASE("snapshot.popup utility.touchStrip.pitchRange: v1's frame pixel for pixel", "[snapshot][popup]")
{
    check(popupDiff("utility.touchStrip.pitchRange"));
}

TEST_CASE("snapshot.popup bpmQuantize: v1's frame pixel for pixel", "[snapshot][popup]")
{
    check(popupDiff("bpmQuantize"));
}

TEST_CASE("snapshot.popup fx.select: v1's frame pixel for pixel", "[snapshot][popup]")
{
    // v1's insert list (the reference effects in SELECT FX order, UID-831); FX1 of track 1 holds NONE.
    using gui::popups::FxChoice;
    static constexpr FxChoice inserts[] = {
        {"NONE", "none"},         {"CHORUS", "chorus"},         {"FLANGER", "flanger"}, {"2 BAND EQ", "eq2"},
        {"MULTI MODE FILTER", "filter"}, {"DELAY", "delay"},    {"LO-FI", "lofi"},      {"COMPRESSOR", "compressor"},
        {"DISTORTION", "distortion"},    {"PHASER", "phaser"},  {"DUCKER", "ducker"},   {"REVERB", "reverb"},
        {"VINTAGE PITCH", "vpitch"}};
    static const gui::popups::FxSelectView view {inserts, {}, {}, {0, 0, 0, 0}};
    check(popupDiff("fx.select", [](auto& fx) { fx.views["fx.select"] = &view; }));
}
