// The app's logical channels and the patches that put them on devices (deck::audioio, plan §8.5). The logical channels
// are the engine's: outputs 2·OutPort + side (MAIN L/R, OUT 3 … 8, PHONES L/R, FILTER SEND L/R), then the direct
// outputs 1 … 8 (the tracks' USB OUT), inputs in
// model/InputCodes.h order (LINE IN L/R, FILTER RETURN L/R, external inputs 1 … 32). The engine never sees a device;
// these functions decide where each logical channel plays or comes from. Pure.
//
//   master      a device channel named like a logical channel takes it (the SP-16's and the DJS-1000's codecs name
//               theirs so: "MAIN L", "PHONES R", "FILTER RETURN L", …); a device without such names gets the desktop
//               order: outputs MAIN, OUT 3-4, 5-6, 7-8 pair by pair, inputs LINE IN L/R. On such a device the
//               desktop's analog filter (UTILITY AFS SEND / AFS RETURN, 1-based pairs, both or neither): FILTER SEND
//               on that output pair instead of what the order put there, FILTER RETURN from that input pair.
//   interface   a USB interface (a secondary): outputs USB 1/2 = MAIN, 3/4 = OUT 3-4, 5/6 = OUT 5-6, 7/8 = OUT 7-8 as
//               far as it has channels (v1's map), except that a channel k a track's USB OUT uses (bit k of
//               `usedDirect`) plays direct output k + 1 instead; inputs: device input k feeds external input k + 1,
//               for the ones the project uses (bit k of `usedInputs`; a channel nobody uses is not converted).
#pragma once

#include "deck/audioio/AudioIo.h"
#include "deck/hal/Audio.h"
#include "engine/Topology.h"
#include "model/InputCodes.h"

#include <cstdint>
#include <span>
#include <string_view>

namespace audio
{
using Patch = deck::audioio::Patch;

inline constexpr int kOutputs = engine::kOutputChannels; // the engine's logical output channels
inline constexpr int kInputs = model::input::kMaxInputs; // its logical input channels

std::string_view outputName(int logical) noexcept; // "MAIN L" … "FILTER SEND R", "DIRECT 1" … "DIRECT 8"
std::string_view inputName(int logical) noexcept;  // "LINE IN L" … "FILTER RETURN R", then "" (external inputs)

struct MasterOptions
{
    int loopSendPair = 0, loopReturnPair = 0; // the desktop's analog filter pairs (1-based, 0 = off)
};
Patch masterPatch(std::span<const hal::ChannelInfo> inputs, std::span<const hal::ChannelInfo> outputs,
                  const MasterOptions& options = {});

Patch interfacePatch(const hal::AudioFormat& format, std::uint64_t usedInputs, std::uint8_t usedDirect = 0);

// The external inputs (bit k = external input k + 1) an input code uses (model/InputCodes.h; 0 for LINE IN).
std::uint64_t externalInputsOf(int inputCode) noexcept;
// The direct outputs (bit k = direct output k + 1) a track's USB OUT uses (model::DirectOut; 0 for OFF).
std::uint8_t directOutputsOf(int directOut) noexcept;
} // namespace audio
