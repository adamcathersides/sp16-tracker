// Parameter catalogue of the Limiter (ours; engine side fx/effects/Limiter.cpp, descriptor "limiter", knobs
// fx.limiter.<key> in page order = internal index k). Every slot kind; no SYNC form, no options, no MIX (always wet).
//   k0 GAIN      0 … +24 dB (0.5 dB steps)
//   k1 CEILING   −12.0 … 0.0 dBFS (0.1 dB steps)
//   k2 RELEASE   1 … 1000 ms, ms = 10^(3i/100)
//   k3 LINK      0 … 100 %
//   k4 CLIP      0 … 100 %
// Defaults: a transparent safety limiter at −0.3 dBFS on a track or the Send; on the Master +4 dB into it, a little
// clip: louder at once, and the ceiling holds.
#include "fx/Knobs.h"

#include <cmath>
#include <cstdio>

namespace fx
{
namespace
{
constexpr Grid kGain{0, 49}, kCeiling{-120, 1}, kRelease{0, 101}, kPercent{0, 101};

int put(int n, int len) noexcept
{
    return len < 0 ? 0 : (len < n ? len : n - 1);
}
int fmtGain(float v, char* b, int n) noexcept
{
    const int i = stepIndex(v, kGain);
    if (i == 0)
        return put(n, std::snprintf(b, static_cast<std::size_t>(n), "0.0 dB"));
    return put(n, std::snprintf(b, static_cast<std::size_t>(n), "+%.1f dB", 0.5 * i));
}
int fmtCeiling(float v, char* b, int n) noexcept
{
    const int i = stepIndex(v, kCeiling);
    if (i == 0)
        return put(n, std::snprintf(b, static_cast<std::size_t>(n), "0.0 dB"));
    return put(n, std::snprintf(b, static_cast<std::size_t>(n), "%.1f dB", 0.1 * i));
}
int fmtRelease(float v, char* b, int n) noexcept
{
    const double ms = std::pow(10.0, 0.03 * stepIndex(v, kRelease));
    if (ms < 10.0)
        return put(n, std::snprintf(b, static_cast<std::size_t>(n), "%.1f ms", ms));
    return put(n, std::snprintf(b, static_cast<std::size_t>(n), "%.0f ms", ms));
}
int fmtPercent(float v, char* b, int n) noexcept
{
    return put(n, std::snprintf(b, static_cast<std::size_t>(n), "%d %%", stepIndex(v, kPercent)));
}

constexpr float kCeilingDefault = 117.0f / 120.0f; // −0.3 dB
constexpr float kReleaseDefault = 0.6f;            // 63 ms

constexpr EffectParamDef kParams[] = {
    {.key = "gain",
     .label = "GAIN",
     .shortLabel = "GAIN",
     .k = 0,
     .free = kGain,
     .defMaster = 8.0f / 48.0f, // +4 dB
     .format = &fmtGain},
    {.key = "ceiling",
     .label = "CEILING",
     .shortLabel = "CEILING",
     .k = 1,
     .free = kCeiling,
     .defInsert = kCeilingDefault,
     .defSend = kCeilingDefault,
     .defMaster = kCeilingDefault,
     .format = &fmtCeiling},
    {.key = "release",
     .label = "RELEASE",
     .shortLabel = "RELEASE",
     .k = 2,
     .free = kRelease,
     .defInsert = kReleaseDefault,
     .defSend = kReleaseDefault,
     .defMaster = kReleaseDefault,
     .format = &fmtRelease},
    {.key = "link",
     .label = "STEREO LINK",
     .shortLabel = "LINK",
     .k = 3,
     .free = kPercent,
     .defInsert = 1.0f,
     .defSend = 1.0f,
     .defMaster = 1.0f,
     .format = &fmtPercent},
    {.key = "clip",
     .label = "SOFT CLIP",
     .shortLabel = "CLIP",
     .k = 4,
     .free = kPercent,
     .defMaster = 0.2f,
     .format = &fmtPercent},
};
} // namespace

const EffectParamSet kLimiterParamSet {"limiter", kParams, {}, static_cast<std::uint8_t>(kSlotInsert | kSlotSend | kSlotMaster), {}};
} // namespace fx
