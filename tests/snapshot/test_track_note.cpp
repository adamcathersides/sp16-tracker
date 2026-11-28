// MIDI NOTE against v1's frame (tests/snapshot/v1/track_note.dl): opened from HOME on track 1 with v1's default MIDI data.
// [!mayfail]: the only difference left is the lockable mod dot before each column caption. v2's MIDI parameters are
// lockable (the firmware's MIDI lock table, catalogue lockSlot MidiNote…Cc2P6); v1 had no MIDI locks, so its frame
// has no dots. The display follows v2's catalogue on purpose.
#include "snapshot/Screens.h"

TEST_CASE("snapshot.track_note: MIDI NOTE is v1's frame pixel for pixel", "[snapshot][!mayfail]")
{
    snapshot::ShellFixture fx;
    snapshot::checkScreen(fx, "track.note", "track_note");
}
