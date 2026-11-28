// The popup goldens (tests/snapshot/v1/popup-<id>.dl): each popup opened over HOME by id (shell->open(id), as v1's
// capture did), two settle frames, compared with v1's frame pixel for pixel.
//
// BANK MSB / LSB / PROG differ from v1 by design (plan Appendix A.4: 0–127, default 0, always sent; v1: −1 = OFF):
// - AS-1: v1's default (−1, no AS-1 bank or program chosen) is the v2 state "MSB not 0 / program past P99", which
//   draws the same list without a current row: those frames are compared pixel for pixel.
// - MIDI: v1 shows "---" where v2 shows "000"; the golden cannot match ([!mayfail]), and a command-level comparison
//   checks that the value text is the only difference.
// - TRACK TYPE lists PLUGIN after v1's four types (freesp16 PR #16): the golden cannot match ([!mayfail]); the rows
//   are checked by name.
#include "gui/popups/FxSelectView.h"
#include "snapshot/Fixture.h"

#include <catch_amalgamated.hpp>

#include <cmath>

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

// The settled frame equals the golden command for command, except texts `from` (v1) drawn as `to` (v2).
bool sameExceptText(std::string_view id, std::string_view from, std::string_view to)
{
    snapshot::ShellFixture fx;
    REQUIRE(fx.shell->open(id));
    gui::DrawList golden;
    std::string error;
    REQUIRE(snapshot::loadGolden("popup-" + std::string(id), golden, error));
    const auto& mine = fx.settle();
    const auto a = golden.commands(), b = mine.commands();
    REQUIRE(a.size() == b.size());
    int replaced = 0;
    for (std::size_t i = 0; i < a.size(); ++i)
    {
        const auto &x = a[i], &y = b[i];
        CAPTURE(i);
        REQUIRE(x.op == y.op);
        REQUIRE(x.argb == y.argb);
        // Positions to a thousandth of a pixel: an animation's settled value may differ in the last float bit
        // between compilers / FPUs (armel), which never changes a pixel.
        REQUIRE(std::abs(x.rect.x - y.rect.x) < 1e-3f);
        REQUIRE(std::abs(x.rect.y - y.rect.y) < 1e-3f);
        if (x.op == gui::DrawCmd::Op::Text)
        {
            REQUIRE(x.style == y.style);
            REQUIRE(x.align == y.align);
            const auto tx = golden.textOf(x), ty = mine.textOf(y);
            if (tx != ty)
            {
                REQUIRE(tx == from);
                REQUIRE(ty == to);
                ++replaced;
            }
        }
        else
        {
            REQUIRE(std::abs(x.rect.w - y.rect.w) < 1e-3f);
            REQUIRE(std::abs(x.rect.h - y.rect.h) < 1e-3f);
            REQUIRE(x.radius == y.radius);
        }
    }
    return replaced > 0;
}

void check(const snapshot::Diff& d)
{
    INFO("differing " << d.differing << " in [" << d.x0 << "," << d.y0 << " – " << d.x1 << "," << d.y1 << "]");
    CHECK(d.same());
}
} // namespace

TEST_CASE("snapshot.popup track.type: v1's frame pixel for pixel", "[snapshot][popup][!mayfail]")
{
    check(popupDiff("track.type")); // v2 adds PLUGIN (freesp16 PR #16): one row more than v1's four
}

TEST_CASE("snapshot.popup track.type: v1's rows in v1's order, then PLUGIN", "[snapshot][popup]")
{
    snapshot::ShellFixture fx;
    REQUIRE(fx.shell->open("track.type"));
    const auto& mine = fx.settle();
    std::vector<std::string> rows;
    for (const auto& c : mine.commands())
        if (c.op == gui::DrawCmd::Op::Text)
            for (const char* want : {"SAMPLE", "THRU", "MIDI", "TORAIZ AS-1", "PLUGIN"})
                if (mine.textOf(c) == want)
                    rows.emplace_back(want);
    REQUIRE(rows.size() >= 5); // HOME behind the popup draws type badges too: the popup's rows come last
    CHECK(std::vector<std::string>(rows.end() - 5, rows.end()) ==
          std::vector<std::string> {"SAMPLE", "THRU", "MIDI", "TORAIZ AS-1", "PLUGIN"});
}

TEST_CASE("snapshot.popup track.midiChannel: v1's frame pixel for pixel", "[snapshot][popup]")
{
    check(popupDiff("track.midiChannel"));
}

TEST_CASE("snapshot.popup as1.bankSelect: v1's frame pixel for pixel (no AS-1 bank chosen)", "[snapshot][popup]")
{
    check(popupDiff("as1.bankSelect", [](auto& fx) { fx.values.set("midi.bankMsb", fx.shell->state().trackScope(), 1); }));
}

TEST_CASE("snapshot.popup as1.progChange: v1's frame pixel for pixel (no AS-1 program chosen)", "[snapshot][popup]")
{
    check(popupDiff("as1.progChange", [](auto& fx) { fx.values.set("midi.program", fx.shell->state().trackScope(), 99); }));
}

TEST_CASE("snapshot.popup midi.bankSelect: v1's frame pixel for pixel", "[snapshot][popup][!mayfail]")
{
    check(popupDiff("midi.bankSelect")); // v1 "---" (OFF), v2 "000" (plan Appendix A.4)
}

TEST_CASE("snapshot.popup midi.progChange: v1's frame pixel for pixel", "[snapshot][popup][!mayfail]")
{
    check(popupDiff("midi.progChange")); // v1 "---" (OFF), v2 "000" (plan Appendix A.4)
}

TEST_CASE("snapshot.popup midi.bankSelect / progChange: v1's commands but the value text", "[snapshot][popup]")
{
    CHECK(sameExceptText("midi.bankSelect", "---", "000"));
    CHECK(sameExceptText("midi.progChange", "---", "000"));
}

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
