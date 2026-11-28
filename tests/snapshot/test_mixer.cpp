// MIXER against v1's frame (tests/snapshot/v1/mixer.dl): the 16 ChannelStrips, the SEND / MASTER bus pair, the narrow
// rail (ANALOG FILTER, the FX SETTING card, OUTPUT SETTING) and the MIXER strip, opened from HOME.
#include "snapshot/Fixture.h"

#include <catch_amalgamated.hpp>

TEST_CASE("snapshot.mixer: MIXER is v1's frame pixel for pixel", "[snapshot]")
{
    snapshot::ShellFixture fx;
    REQUIRE(fx.shell->open("mixer"));
    const auto d = fx.against("mixer");
    INFO("differing " << d.differing << " in [" << d.x0 << "," << d.y0 << " – " << d.x1 << "," << d.y1 << "]");
    CHECK(d.same());
}
