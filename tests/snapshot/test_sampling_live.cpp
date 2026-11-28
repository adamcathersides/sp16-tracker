// LIVE SAMPLING against v1's frame (tests/snapshot/v1/sampling_live.dl): no sampler (no ring: the empty ring view,
// LAST TAKE with no take, UNLOAD / SAVE disabled) and the strip with v1's session defaults (TRACK 1 · LINE IN,
// 1 BAR, OFF, +0 ms, LIBRARY, MONITOR LEVEL 100).
#include "snapshot/Screens.h"

TEST_CASE("snapshot.sampling_live: LIVE SAMPLING is v1's frame pixel for pixel", "[snapshot]")
{
    snapshot::ShellFixture fx;
    snapshot::checkScreen(fx, "sampling.live", "sampling_live");
}
