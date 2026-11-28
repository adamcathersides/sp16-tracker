// What BPM/QUANTIZE shows that is not a catalogue parameter (view "bpmQuantize"): the record quantise grid of the
// QUANTIZE row (OFF, 1/32, 1/16T, 1/16, 1/8T, 1/8: the model's QuantizeUnit cannot hold it yet, a known model gap) and
// the metronome. Null view: 1/16 (SEQ-042 default) and metronome off. Edits are commands (Commands.md).
#pragma once

namespace gui::screens
{
struct BpmQuantizeView
{
    int recordQuantize = 3; // index into OFF, 1/32, 1/16T, 1/16, 1/8T, 1/8
    bool metronome = false;
};
} // namespace gui::screens
