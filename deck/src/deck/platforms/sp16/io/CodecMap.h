// The unit's codec group as data and pure conversions (plan §13.1 "CodecGroup"): how the logical channels of the
// internal audio device map onto the three PCMs of the board (boards/Sp16Board.h). Host-testable; the ALSA side is
// platform/sp16/audio/CodecGroup.
//
// The internal device's logical channels, in the order the app maps them (hal OutputPort pairs):
//   outputs  0/1 MAIN, 2/3 OUT 3-4, 4/5 OUT 5-6, 6/7 OUT 7-8, 8/9 PHONES, 10/11 FILTER SEND (with the loop)
//   inputs   0/1 LINE IN, 2/3 FILTER RETURN (with the loop)
#pragma once

#include "deck/platforms/sp16/boards/Sp16Board.h"

#include <cstdint>
#include <span>
#include <string_view>

namespace deck::platform::imx6::io
{
constexpr int kTdmPairs = 4;              // MAIN, OUT 3-4, OUT 5-6, OUT 7-8 on the TDM PCM
constexpr int kLogicalPairsMain = kTdmPairs;
constexpr int kPhonesFirst = 2 * kTdmPairs; // logical output channel of PHONES L
constexpr int kSendFirst = kPhonesFirst + 2;

// "main:12/14,out34:8/10,…" over `map` (ports main, out34, out56, out78). False (map unchanged) on bad syntax, an
// unknown port or a channel outside 0…15.
bool parseTdmMap(std::string_view text, boards::TdmMap& map) noexcept;

// Triangular (TPDF) dither of ±1 LSB for the S16 outputs: the difference of two uniform numbers (xorshift32). Audio
// thread; deterministic from its seed.
class TpdfDither
{
public:
    explicit TpdfDither(std::uint32_t seed = 0x9e3779b9u) noexcept : state_(seed != 0 ? seed : 1u) {}
    float next() noexcept { return uniform() - uniform(); } // −1…1 LSB
private:
    float uniform() noexcept
    {
        state_ ^= state_ << 13;
        state_ ^= state_ >> 17;
        state_ ^= state_ << 5;
        return static_cast<float>(state_ >> 8) * (1.0f / 16777216.0f);
    }
    std::uint32_t state_;
};

// The logical pairs → the 16-channel interleaved S16 TDM frame (unused channels 0), × gain, four samples at a time
// (NEON on the unit) and bit for bit shared::toS16. `logical` holds kTdmPairs·2 channel pointers (null = silent); an
// all-zero channel is skipped. With `dither`, every sample that is not exactly 0 gets TPDF dither, so digital silence
// stays silence.
void packTdm(std::span<const float* const> logical, int frames, const boards::TdmMap& map, float gain,
             std::int16_t* interleaved, TpdfDither* dither = nullptr) noexcept;
// A stereo pair → interleaved S24_LE (low-aligned in 32 bits) × gain; null = silence.
void packS24(const float* left, const float* right, int frames, float gain, std::int32_t* interleaved) noexcept;
// Interleaved stereo S24_LE → a planar pair × gain.
void unpackS24(const std::int32_t* interleaved, int frames, float* left, float* right, float gain = 1.0f) noexcept;

// The HP CUTOFF control voltage: the 12-bit DAC code (DAC7811 on /dev/dac_spi4.0) of afs.hpCutoff 0…1023, kept in
// the board's calibrated span 4…3276: 4 + 3272·(i/1023)³ (v1 AnalogBoard, an exponential-looking sweep in Hz).
constexpr int kDacMin = 4, kDacMax = 3276;
unsigned hpCutoffDacCode(int value1023) noexcept;
// The code glides to a new target over about 50 ms (one pole, stepped at each call with the time since the last), so a
// fast HP CUTOFF turn sweeps the filter instead of stepping it (zipper noise). The first call jumps.
class CvSlew
{
public:
    static constexpr double kTauMs = 50.0;
    unsigned step(unsigned target, double elapsedMs) noexcept;
    bool settled(unsigned target) const noexcept { return value_ == static_cast<double>(target); }

private:
    double value_ = -1.0;
};
// The vendor DAC driver's synchronous write returns 0 on success, a generic one 2: both are a sent word.
constexpr bool dacWriteOk(long result) noexcept { return result == 0 || result == 2; }
} // namespace deck::platform::imx6::io
