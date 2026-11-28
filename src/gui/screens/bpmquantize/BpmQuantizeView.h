// What BPM/QUANTIZE shows that is not a catalogue parameter (view "bpmQuantize"): the record quantise grid of the
// QUANTIZE row (OFF, 1/32, 1/16T, 1/16, 1/8T, 1/8: the model's QuantizeUnit cannot hold it yet, a known model gap) and
// the metronome, and the AUDIO INPUT BPM reading (domain/InputBpm, polled while the view is read). Null view: 1/16
// (SEQ-042 default), metronome off, no reading. Edits are commands (Commands.md); SET writes project.tempo itself.
#pragma once

namespace gui::screens
{
struct BpmQuantizeView
{
    int recordQuantize = 3; // index into OFF, 1/32, 1/16T, 1/16, 1/8T, 1/8
    bool metronome = false;
    // AUDIO INPUT BPM (manual A p.16): the monitored input's tempo while the panel is open; invalid = "– – –".
    bool audioValid = false;
    float audioBpm = 0;
};
} // namespace gui::screens
