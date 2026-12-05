#include "audio/Patches.h"

#include <array>

namespace audio
{
namespace
{
constexpr std::string_view kOutputNames[] = {
    "MAIN L",   "MAIN R",   "OUT 3",    "OUT 4",    "OUT 5",    "OUT 6",    "OUT 7",         "OUT 8",
    "PHONES L", "PHONES R", "FILTER SEND L", "FILTER SEND R", "DIRECT 1", "DIRECT 2", "DIRECT 3", "DIRECT 4",
    "DIRECT 5", "DIRECT 6", "DIRECT 7", "DIRECT 8"};
static_assert(std::size(kOutputNames) == static_cast<std::size_t>(kOutputs));
constexpr std::string_view kInputNames[] = {"LINE IN L", "LINE IN R", "FILTER RETURN L", "FILTER RETURN R"};
static_assert(std::size(kInputNames) == static_cast<std::size_t>(model::input::kInExtFirst));

constexpr int kDesktopOutputs = 8; // MAIN, OUT 3-4, 5-6, 7-8 (logical 0 … 7)
constexpr int kDesktopInputs = 2;  // LINE IN L/R
constexpr int kFilterSend = 2 * static_cast<int>(engine::OutPort::FilterSend);

int logicalNamed(std::string_view name, std::span<const std::string_view> names) noexcept
{
    for (std::size_t l = 0; l < names.size(); ++l)
        if (! name.empty() && name == names[l])
            return static_cast<int>(l);
    return -1;
}
} // namespace

std::string_view outputName(int logical) noexcept
{
    return logical >= 0 && logical < kOutputs ? kOutputNames[static_cast<std::size_t>(logical)] : std::string_view {};
}

std::string_view inputName(int logical) noexcept
{
    return logical >= 0 && logical < model::input::kInExtFirst ? kInputNames[static_cast<std::size_t>(logical)]
                                                                : std::string_view {};
}

Patch masterPatch(std::span<const hal::ChannelInfo> inputs, std::span<const hal::ChannelInfo> outputs,
                  const MasterOptions& o)
{
    Patch p;
    bool named = false;
    for (std::size_t c = 0; c < outputs.size(); ++c)
        if (const int l = logicalNamed(outputs[c].name, kOutputNames); l >= 0)
            named = p.setOutput(static_cast<int>(c), l) || named;
    if (! named)
        for (int c = 0; c < kDesktopOutputs && c < static_cast<int>(outputs.size()); ++c)
            p.setOutput(c, c);
    bool namedIn = false;
    for (std::size_t c = 0; c < inputs.size(); ++c)
        if (const int l = logicalNamed(inputs[c].name, kInputNames); l >= 0)
            namedIn = p.addInput(static_cast<int>(c), l) || namedIn;
    if (! namedIn)
        for (int c = 0; c < kDesktopInputs && c < static_cast<int>(inputs.size()); ++c)
            p.addInput(c, model::input::kInLineL + c);
    // The desktop's analog filter loop: both pairs or neither, on a device without named channels (a unit's codecs
    // carry their own loop).
    const int devOut = static_cast<int>(outputs.size()), devIn = static_cast<int>(inputs.size());
    if (! named && o.loopSendPair > 0 && o.loopReturnPair > 0 && 2 * o.loopSendPair <= devOut && 2 * o.loopReturnPair <= devIn)
    {
        const int send = 2 * (o.loopSendPair - 1), ret = 2 * (o.loopReturnPair - 1);
        p.setOutput(send, kFilterSend);
        p.setOutput(send + 1, kFilterSend + 1);
        p.addInput(ret, model::input::kInReturnL);
        p.addInput(ret + 1, model::input::kInReturnR);
    }
    return p;
}

Patch interfacePatch(const hal::AudioFormat& f, std::uint64_t usedInputs, std::uint8_t usedDirect)
{
    Patch p;
    for (int c = 0; c < kDesktopOutputs && (c | 1) < f.outputChannels; ++c) // whole pairs: USB 1/2 = MAIN, …
        p.setOutput(c, c);
    for (int k = 0; k < engine::kDirectChannels && k < f.outputChannels; ++k) // the tracks' USB OUT wins
        if (((usedDirect >> k) & 1u) != 0)
            p.setOutput(k, engine::kDirectFirst + k);
    for (int k = 0; k < model::input::kMaxExtInputs && k < f.inputChannels; ++k)
        if (((usedInputs >> k) & 1u) != 0)
            p.addInput(k, model::input::kInExtFirst + k);
    return p;
}

std::uint8_t directOutputsOf(int u) noexcept
{
    if (u >= 1 && u <= 4)
        return static_cast<std::uint8_t>(3u << (2 * (u - 1))); // a pair
    if (u >= 5 && u <= 12)
        return static_cast<std::uint8_t>(1u << (u - 5)); // one channel
    return 0;
}

std::uint64_t externalInputsOf(int inputCode) noexcept
{
    std::uint64_t mask = 0;
    const auto c = model::input::decode(inputCode);
    for (int u = c.ext ? c.extFirst : 1; c.ext && u <= c.extLast; ++u)
        mask |= std::uint64_t {1} << (u - 1);
    return mask;
}
} // namespace audio
