// Compressor kernels (spec 02-features/effects/compressor.md FX-1120/1123/1125; research
// docs/effects/compressor.md, CC BY 4.0; arithmetic operation for operation as the MIT model tools/fx/compressor.py).
// The per-block scalar work (gain computer, target tracking, the geometric ramp and the slew limiter, which are serial
// recurrences) lives in engine/fx/effects/Compressor.cpp; these are its vectorisable stages, each with a scalar
// reference (`scalar::`) and a NEON version (`neon::`, ARMv7 subset: vabsq/vmaxq/vcgtq/vbslq/vmulq/vaddq — never
// vmlaq/vfmaq), bit for bit equal on normal (finite) inputs (tests/unit/fx/test_fx_compressor.cpp):
//
//   peakDetect   the peak detector 0xf8b88: level = max over the block of max(|L|, |R|), floored at 1e-8, and the
//                1-based position of its FIRST occurrence (the attack ramp length, FX-1120/1160)
//   applyGain    out = f32(g[i]·in[i]) on both channels (FX-1123 "out = gain·in")
//   crossfade    the look-ahead mix a = f32(f32(d·c) + f32(x·f)) with per-sample c = 1 − f, f (FX-1125), non-fused
//
// Hot helpers are inline (the device ABI is softfp: float arguments travel in core registers).
#pragma once

#include "dsp/Numerics.h"


namespace dsp::compressor
{
constexpr float kLevelFloor = 1e-8f; // 0x322bcc77 (FX-1120)

namespace scalar
{
// Returns the level; pos = 1-based in-block position of the first maximum (1 when n <= 0).
inline float peakDetect(const float* l, const float* r, int n, int& pos) noexcept
{
    float peak = 0.0f;
    pos = 1;
    for (int i = 0; i < n; ++i)
    {
        float a = l[i], b = r[i];
        if (a <= 0.0f)
            a = -a;
        if (b <= 0.0f)
            b = -b;
        if (a <= b)
            a = b;
        if (a < kLevelFloor)
            a = kLevelFloor;
        if (peak < a)
        {
            pos = i + 1;
            peak = a;
        }
    }
    return peak;
}

inline void applyGain(const float* g, const float* inL, const float* inR, float* outL, float* outR, int n) noexcept
{
    for (int i = 0; i < n; ++i)
    {
        outL[i] = g[i] * inL[i];
        outR[i] = inR[i] * g[i];
    }
}

// a[i] = f32(f32(d[i]·c[i]) + f32(x[i]·f[i])), in place on a (a may alias d).
inline void crossfade(float* a, const float* d, const float* x, const float* c, const float* f, int n) noexcept
{
    APP_FX_NOFUSE
    for (int i = 0; i < n; ++i)
    {
        const float p = d[i] * c[i];
        const float q = x[i] * f[i];
        a[i] = p + q;
    }
}
} // namespace scalar

} // namespace dsp::compressor
