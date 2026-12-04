// Parameter catalogue of the Transient Shaper (ours; engine side fx/effects/TransientShaper.cpp, descriptor
// "transient", knobs fx.transient.<key> in page order = internal index k). Every slot kind; no SYNC form, no options.
//   k0 ATTACK    −100 … +100 %                 k3 OUTPUT  −12 … +12 dB (0.5 dB steps)
//   k1 SUSTAIN   −100 … +100 %                 k4 CLIP    0 … 100 %
//   k2 TIME      1 … 50 ms, 50^(i/100)          k5 MIX     0 … 100 %
// Defaults: +50 % attack, sustain untouched, 15 ms, 0 dB, fully wet.
#include "fx/Knobs.h"

#include <cmath>
#include <cstdio>

namespace fx
{
namespace
{
constexpr Grid kAmount{-100, 101}, kPercent{0, 101}, kOutput{-24, 25};

int put(int n, int len) noexcept
{
    return len < 0 ? 0 : (len < n ? len : n - 1);
}
int fmtAmount(float v, char* b, int n) noexcept
{
    const int i = stepIndex(v, kAmount);
    return put(n, std::snprintf(b, static_cast<std::size_t>(n), i > 0 ? "+%d %%" : "%d %%", i));
}
int fmtTime(float v, char* b, int n) noexcept
{
    const double ms = std::pow(50.0, stepIndex(v, kPercent) / 100.0);
    if (ms < 10.0)
        return put(n, std::snprintf(b, static_cast<std::size_t>(n), "%.1f ms", ms));
    return put(n, std::snprintf(b, static_cast<std::size_t>(n), "%.0f ms", ms));
}
int fmtOutput(float v, char* b, int n) noexcept
{
    const int i = stepIndex(v, kOutput);
    if (i == 0)
        return put(n, std::snprintf(b, static_cast<std::size_t>(n), "0.0 dB"));
    return put(n, std::snprintf(b, static_cast<std::size_t>(n), i > 0 ? "+%.1f dB" : "%.1f dB", 0.5 * i));
}
int fmtPercent(float v, char* b, int n) noexcept
{
    return put(n, std::snprintf(b, static_cast<std::size_t>(n), "%d %%", stepIndex(v, kPercent)));
}

constexpr float kAttackDefault = 0.75f; // +50 %
constexpr float kCentre = 0.5f;
constexpr float kTimeDefault = 0.69f; // 15 ms

constexpr EffectParamDef kParams[] = {
    {.key = "attack",
     .label = "ATTACK",
     .shortLabel = "ATTACK",
     .k = 0,
     .free = kAmount,
     .defInsert = kAttackDefault,
     .defSend = kAttackDefault,
     .defMaster = kAttackDefault,
     .bipolar = true,
     .format = &fmtAmount},
    {.key = "sustain",
     .label = "SUSTAIN",
     .shortLabel = "SUSTAIN",
     .k = 1,
     .free = kAmount,
     .defInsert = kCentre,
     .defSend = kCentre,
     .defMaster = kCentre,
     .bipolar = true,
     .format = &fmtAmount},
    {.key = "time",
     .label = "TIME",
     .shortLabel = "TIME",
     .k = 2,
     .free = kPercent,
     .defInsert = kTimeDefault,
     .defSend = kTimeDefault,
     .defMaster = kTimeDefault,
     .format = &fmtTime},
    {.key = "output",
     .label = "OUTPUT",
     .shortLabel = "OUTPUT",
     .k = 3,
     .free = kOutput,
     .defInsert = kCentre,
     .defSend = kCentre,
     .defMaster = kCentre,
     .bipolar = true,
     .format = &fmtOutput},
    {.key = "clip", .label = "SOFT CLIP", .shortLabel = "CLIP", .k = 4, .free = kPercent, .format = &fmtPercent},
    {.key = "mix",
     .label = "MIX RATIO",
     .shortLabel = "MIX",
     .k = 5,
     .free = kPercent,
     .defInsert = 1.0f,
     .defSend = 1.0f,
     .defMaster = 1.0f,
     .format = &fmtPercent},
};
} // namespace

const EffectParamSet kTransientParamSet{"transient", kParams, {},
                                        static_cast<std::uint8_t>(kSlotInsert | kSlotSend | kSlotMaster), {}};
} // namespace fx
