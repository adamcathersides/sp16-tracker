// The status row's STRIP chips (gui/core/TouchStripView.h): while a screen has taken the touch strip, STRIP and one
// chip per taker in the `strip` colour, the first (it has the strip) filled, the others outlined; none without takers.
#include "snapshot/Fixture.h"

#include "gui/core/Layout.h"
#include "gui/core/TouchStripView.h"

#include <catch_amalgamated.hpp>

#include <string_view>

namespace
{
const gui::DrawCmd* textCmd(const gui::DrawList& dl, std::string_view text)
{
    for (const auto& c : dl.commands())
        if (c.op == gui::DrawCmd::Op::Text && dl.textOf(c) == text && c.rect.y < gui::layout::statusH)
            return &c;
    return nullptr;
}
} // namespace

TEST_CASE("snapshot.status_strip: STRIP chips name who has the touch strip, in the strip colour", "[snapshot]")
{
    snapshot::ShellFixture fx;
    const auto& p = gui::tokens::dark;
    gui::TouchStripView strip;
    fx.views[std::string(gui::kTouchStripView)] = &strip;
    fx.settle();
    CHECK(textCmd(fx.dl, "STRIP") == nullptr); // the ribbon has it: no chip

    strip.owners = {"XFADER", "XY FX"};
    strip.count = 2;
    fx.settle();
    const auto* label = textCmd(fx.dl, "STRIP");
    const auto* first = textCmd(fx.dl, "XFADER");
    const auto* second = textCmd(fx.dl, "XY FX");
    REQUIRE(label != nullptr);
    REQUIRE(first != nullptr);
    REQUIRE(second != nullptr);
    CHECK(label->argb == p.strip);
    CHECK(label->rect.x < first->rect.x);
    CHECK(first->rect.x < second->rect.x);
    CHECK(first->argb == p.onAccent); // on its filled chip
    CHECK(second->argb == p.strip);   // waiting: an outlined chip
    bool filled = false, outlined = false;
    for (const auto& c : fx.dl.commands())
    {
        filled |= c.op == gui::DrawCmd::Op::Fill && c.argb == p.strip && c.rect.y < gui::layout::statusH;
        outlined |= c.op == gui::DrawCmd::Op::Stroke && c.argb == p.strip && c.rect.y < gui::layout::statusH;
    }
    CHECK(filled);
    CHECK(outlined);

    strip.count = 0; // given back: the chips go with the next frame
    fx.settle();
    CHECK(textCmd(fx.dl, "STRIP") == nullptr);
}
