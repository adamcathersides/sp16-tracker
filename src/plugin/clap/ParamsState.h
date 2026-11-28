// The state of a plug-in without clap.state (PR #16's "params-v1"): its writable parameters, kept by the host. The text
// `params-v1:` and a JSON array of [id, value], one pair per writable parameter in the plug-in's order:
//   params-v1:[[10, 0.5], [13, 2.0], [16, 0.10000000000000001]]
// Written exactly as PR #16 wrote it (JUCE's one-line JSON with at most 17 decimals: integral values as "2.0",
// magnitudes below 1e-5 or from 1e6 on in exponent form, trailing zeros dropped), so a state saved by either host is
// the same bytes and reads in the other. Reading takes any JSON numbers; as in PR #16 the ids must be integers in
// 0..2^32-1 and the values finite, or the whole state is refused. Non-finite values are left out when writing (PR #16
// wrote null, which it could not read back).
#pragma once

#include <clap/id.h>

#include <cstddef>
#include <span>
#include <string>
#include <string_view>
#include <vector>

namespace plugin::clap
{
inline constexpr std::string_view kParamsStatePrefix = "params-v1:";

struct ParamValue
{
    clap_id id;
    double value;
};

std::string encodeParamsState(std::span<const ParamValue> values);
bool isParamsState(std::span<const std::byte> bytes) noexcept; // starts with the prefix
// The pairs of a params-v1 text in order. False (out cleared) when it is not one or is malformed.
bool decodeParamsState(std::string_view text, std::vector<ParamValue>& out);
} // namespace plugin::clap
