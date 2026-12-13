// The stock firmware's sample sidecar "<sample>.wav.dat" (SampleAdjunctData: the sample's length in bars and its
// BPM), read when a sample is loaded or listed (SampleLibrary, SamplePool). The file is an uncompressed JUCE binary
// ValueTree (research docs/project-format.md "JUCE binary ValueTree encoding", CC BY 4.0): a node is its type
// (UTF-8, NUL-terminated), a property count, the properties (name NUL-terminated + var) and a child count with the
// children; counts are compressed ints (1 length byte, bit 7 = negative, ≤ 4 little-endian bytes); a var is a
// compressed int N (= 1 + payload) then a marker byte (1 int, 2 / 3 true / false, 4 double, 5 string, 6 int64,
// 7 array, 8 binary, 9 undefined) and N − 1 payload bytes.
//
// Bounded parsing: at most kMaxWavDatBytes, every count checked against the bytes left, nesting capped; a malformed
// file is an error, never an exception. Worker threads only (file access by the callers).
#pragma once

#include "deck/base/Result.h"

#include <cstddef>
#include <cstdint>
#include <span>
#include <vector>

namespace services::library
{
struct WavDat
{
    double bar = 0.0, bpm = 0.0; // the sample's length in bars and its tempo (0 = not set)
    std::int64_t sampleNum = 0;
    friend bool operator== (const WavDat&, const WavDat&) = default;
};
inline constexpr std::size_t kMaxWavDatBytes = 64 * 1024;

// The sidecar's values; an error for a file that is not a SampleAdjunctData tree (or larger than 64 KB).
::base::Result<WavDat> parseWavDat(std::span<const std::byte>);

// A sidecar holding `w` (bar and bpm as doubles, sampleNum as an int when it fits), as the firmware writes it.
std::vector<std::byte> encodeWavDat(const WavDat& w);
} // namespace services::library
