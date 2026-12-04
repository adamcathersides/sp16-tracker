// Vector maths of the dynamics and modulation effects (fx/effects/Limiter, TransientShaper, StereoImager,
// FreqShifter, Resonator): four lanes of base::simd::F32x4, no libm, no division, no branch. One source for every
// architecture (NEON on the unit, SSE2 / plain on a computer), built only from base::simd operations, so the four
// lanes and a scalar call (the *1 forms: one lane of the same code) give the same bits everywhere.
//
//   recip(a)        1/a for normal a > 0: the 0x7EF311C3 bit guess, three Newton steps (relative error < 2e-7)
//   log2(x)         x > 0 (clamped to 1e-30): exponent and mantissa from the float's bits read as a number,
//                   log2 of the mantissa by a 4th-order fit (absolute error ≈ 2e-4 = 0.0012 dB)
//   exp2(y)         y clamped to [−60, 60]: floor, a 4th-order fit of 2^f, the exponent built as float bits (relative
//                   error ≈ 7e-6)
//   softClip(u)     u − 4/27·u³ on [−1.5, 1.5], ±1 beyond: unity slope at 0, reaches ±1 with zero slope (a cubic
//                   saturator with no corner; |softClip(u)| ≤ 1)
//
// The base::simd integer type has no AND or shift, so the exponent comes from converting the float's bit pattern to
// a float (bits / 2^23 = biased exponent + mantissa fraction): exact to 2^-24 of the mantissa, far below the fit.
#pragma once

#include "deck/base/simd/F32x4.h"

namespace dsp::vmath
{
using F = base::simd::F32x4;
using I = base::simd::I32x4;

inline F recip(F a) noexcept
{
    namespace s = base::simd;
    F x = s::fromBits(I::splat(0x7EF311C3) - s::bitsOf(a));
    const F two = F::splat(2.0f);
    x = x * (two - a * x);
    x = x * (two - a * x);
    x = x * (two - a * x);
    return x;
}

inline F floor(F y) noexcept // y within ±2^23
{
    namespace s = base::simd;
    const F t = s::toFloat(s::truncToInt(y));
    return s::select(s::greaterThan(t, y), t - F::splat(1.0f), t);
}

inline F log2(F x) noexcept
{
    namespace s = base::simd;
    x = s::max(x, F::splat(1.0e-30f));
    const F t = s::toFloat(s::bitsOf(x)) * F::splat(1.0f / 8388608.0f); // biased exponent + mantissa fraction
    const F e = s::toFloat(s::truncToInt(t));
    const F m = (t - e) + F::splat(1.0f); // the mantissa, [1, 2)
    F p = m * F::splat(-0.07915037f);
    p = p + F::splat(0.62881573f);
    p = p * m;
    p = p - F::splat(2.08106020f);
    p = p * m;
    p = p + F::splat(4.02837277f);
    p = p * m;
    p = p - F::splat(2.49677377f);
    return (e - F::splat(127.0f)) + p;
}

inline F exp2(F y) noexcept
{
    namespace s = base::simd;
    y = s::clamp(y, F::splat(-60.0f), F::splat(60.0f));
    const F fi = floor(y);
    const F f = y - fi;
    F p = f * F::splat(0.01367653f);
    p = p + F::splat(0.05166688f);
    p = p * f;
    p = p + F::splat(0.24171026f);
    p = p * f;
    p = p + F::splat(0.69293129f);
    p = p * f;
    p = p + F::splat(1.00000728f);
    const F scale = s::fromBits(s::truncToInt((fi + F::splat(127.0f)) * F::splat(8388608.0f))); // 2^fi
    return p * scale;
}

inline F softClip(F u) noexcept
{
    namespace s = base::simd;
    const F c = s::clamp(u, F::splat(-1.5f), F::splat(1.5f));
    return c - (c * (c * c)) * F::splat(4.0f / 27.0f);
}

// One value through the same lane code (control rate, tests).
inline float recip1(float a) noexcept { return recip(F::splat(a)).lane(0); }
inline float log21(float x) noexcept { return log2(F::splat(x)).lane(0); }
inline float exp21(float y) noexcept { return exp2(F::splat(y)).lane(0); }
inline float softClip1(float u) noexcept { return softClip(F::splat(u)).lane(0); }
} // namespace dsp::vmath
