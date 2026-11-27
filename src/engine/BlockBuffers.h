// The per-block working set the engine's steps read and write (plan §5.1): fixed size, allocated once with the engine,
// never resized. "active" bits let empty stages cost almost nothing: a track whose bit is clear is skipped by the
// strips and bus sums (its buffer content is then unspecified, never read).
#pragma once

#include "engine/Block.h"
#include "engine/Topology.h"

#include <array>
#include <cstdint>

namespace engine
{
struct BlockBuffers
{
    std::array<StereoBlock, kTracks> track {}; // step 9: one block per track (post-fader after the mixer)
    std::uint32_t activeTracks = 0;            // bit t = track t produced audio this block
    StereoBlock mainBus {}, sendBus {}, aux {}, master {};
    bool sendActive = false, auxActive = false;
    // The monitored input (the sampler's SOURCE, LINE IN while it resamples): the input monitor, the input meter and
    // the BPM detection; null = no input. Set by the input stage.
    const float* inputL = nullptr;
    const float* inputR = nullptr;
    // Step 13: the block each logical output port plays this block (port[2p] = L, port[2p + 1] = R of OutPort p);
    // null = silent (the block adapter writes zeros).
    std::array<const float*, 2 * kPorts> port {};
};
} // namespace engine
