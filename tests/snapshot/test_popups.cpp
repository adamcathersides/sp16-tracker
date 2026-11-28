// The popup goldens (tests/snapshot/v1/popup-<id>.dl): each popup opened over HOME by id (shell->open(id), as v1's
// capture did), two settle frames, compared with v1's frame pixel for pixel.
#include "snapshot/Fixture.h"

#include <catch_amalgamated.hpp>

#include <string>

namespace
{
snapshot::Diff popupDiff(std::string_view id)
{
    snapshot::ShellFixture fx;
    REQUIRE(fx.shell->open(id));
    return fx.against("popup-" + std::string(id));
}
} // namespace

#define POPUP_GOLDEN(id)                                                                                               \
    TEST_CASE("snapshot.popup " id ": v1's frame pixel for pixel", "[snapshot][popup]")                                \
    {                                                                                                                  \
        const auto d = popupDiff(id);                                                                                  \
        INFO("differing " << d.differing << " in [" << d.x0 << "," << d.y0 << " – " << d.x1 << "," << d.y1 << "]");    \
        CHECK(d.same());                                                                                               \
    }

POPUP_GOLDEN("track.type")
