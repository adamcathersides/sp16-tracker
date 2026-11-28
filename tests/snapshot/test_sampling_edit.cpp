// SAMPLING/EDIT against v1's frame (tests/snapshot/v1/sampling_edit.dl): no sampler (no "sampling" view), no sample
// on track 1 (the empty editor's prompt), the INPUT meter at rest, SCENE | PATTERN greyed and the strip with v1's
// session defaults (LINE IN, OFF, OFF, OFF · AT ONCE, 0, —).
#include "snapshot/Screens.h"

TEST_CASE("snapshot.sampling_edit: SAMPLING/EDIT is v1's frame pixel for pixel", "[snapshot]")
{
    snapshot::ShellFixture fx;
    snapshot::checkScreen(fx, "sampling.edit", "sampling_edit");
}
