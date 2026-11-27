// Four floats, one source for every architecture (plan §6.1): NEON on ARM (armv7 + aarch64), SSE2 on x86-64, plain
// scalar elsewhere or with APP_SIMD_SCALAR. Kernels are written once as templates over this type.
//
// "No-fuse" rule: there is no fused multiply-add. mulAdd(a, b, c) is a multiply followed by a separate add on every
// architecture (never vmla/vfma), and the build passes -ffp-contract=off, so the scalar, NEON and SSE paths of a
// kernel produce identical bits. Golden tests depend on that.
#pragma once

#include "base/Compiler.h"

#include <cstddef>

#if ! defined(APP_SIMD_SCALAR) && (defined(__ARM_NEON) || defined(__ARM_NEON__))
 #include <arm_neon.h>
 #define APP_SIMD_NEON 1
#elif ! defined(APP_SIMD_SCALAR) && defined(__SSE2__)
 #include <emmintrin.h>
 #define APP_SIMD_SSE2 1
#else
 #define APP_SIMD_PLAIN 1
#endif

namespace base::simd
{
struct F32x4
{
#if APP_SIMD_NEON
    float32x4_t v;
#elif APP_SIMD_SSE2
    __m128 v;
#else
    float v[4];
#endif

    static APP_ALWAYS_INLINE F32x4 load(const float* p) noexcept
    {
#if APP_SIMD_NEON
        return {vld1q_f32(p)};
#elif APP_SIMD_SSE2
        return {_mm_loadu_ps(p)};
#else
        return {{p[0], p[1], p[2], p[3]}};
#endif
    }
    APP_ALWAYS_INLINE void store(float* p) const noexcept
    {
#if APP_SIMD_NEON
        vst1q_f32(p, v);
#elif APP_SIMD_SSE2
        _mm_storeu_ps(p, v);
#else
        for (int i = 0; i < 4; ++i)
            p[i] = v[i];
#endif
    }
    static APP_ALWAYS_INLINE F32x4 splat(float x) noexcept
    {
#if APP_SIMD_NEON
        return {vdupq_n_f32(x)};
#elif APP_SIMD_SSE2
        return {_mm_set1_ps(x)};
#else
        return {{x, x, x, x}};
#endif
    }
    static APP_ALWAYS_INLINE F32x4 zero() noexcept { return splat(0.0f); }

    APP_ALWAYS_INLINE float lane(int i) const noexcept
    {
        float t[4];
        store(t);
        return t[i];
    }
};

#if APP_SIMD_NEON
 #define APP_SIMD_BIN(name, neon, sse, op)                                                                           \
     APP_ALWAYS_INLINE F32x4 name(F32x4 a, F32x4 b) noexcept { return {neon(a.v, b.v)}; }
#elif APP_SIMD_SSE2
 #define APP_SIMD_BIN(name, neon, sse, op)                                                                           \
     APP_ALWAYS_INLINE F32x4 name(F32x4 a, F32x4 b) noexcept { return {sse(a.v, b.v)}; }
#else
 #define APP_SIMD_BIN(name, neon, sse, op)                                                                           \
     APP_ALWAYS_INLINE F32x4 name(F32x4 a, F32x4 b) noexcept                                                       \
     {                                                                                                               \
         F32x4 r;                                                                                                    \
         for (int i = 0; i < 4; ++i)                                                                                 \
             r.v[i] = op(a.v[i], b.v[i]);                                                                            \
         return r;                                                                                                   \
     }
#endif

namespace detail
{
constexpr float add(float a, float b) noexcept { return a + b; }
constexpr float sub(float a, float b) noexcept { return a - b; }
constexpr float mul(float a, float b) noexcept { return a * b; }
// min/max with the SSE/NEON semantics for ordinary values (NaN handling is not relied upon anywhere).
constexpr float min(float a, float b) noexcept { return a < b ? a : b; }
constexpr float max(float a, float b) noexcept { return a > b ? a : b; }
} // namespace detail

APP_SIMD_BIN(add, vaddq_f32, _mm_add_ps, detail::add)
APP_SIMD_BIN(sub, vsubq_f32, _mm_sub_ps, detail::sub)
APP_SIMD_BIN(mul, vmulq_f32, _mm_mul_ps, detail::mul)
APP_SIMD_BIN(min, vminq_f32, _mm_min_ps, detail::min)
APP_SIMD_BIN(max, vmaxq_f32, _mm_max_ps, detail::max)
#undef APP_SIMD_BIN

APP_ALWAYS_INLINE F32x4 operator+ (F32x4 a, F32x4 b) noexcept { return add(a, b); }
APP_ALWAYS_INLINE F32x4 operator- (F32x4 a, F32x4 b) noexcept { return sub(a, b); }
APP_ALWAYS_INLINE F32x4 operator* (F32x4 a, F32x4 b) noexcept { return mul(a, b); }

// a·b + c as two rounded operations (never fused).
APP_ALWAYS_INLINE F32x4 mulAdd(F32x4 a, F32x4 b, F32x4 c) noexcept { return add(mul(a, b), c); }

APP_ALWAYS_INLINE F32x4 clamp(F32x4 x, F32x4 lo, F32x4 hi) noexcept { return min(max(x, lo), hi); }

// Sum of the four lanes, in the fixed order ((l0 + l1) + (l2 + l3)) on every architecture.
APP_ALWAYS_INLINE float horizontalSum(F32x4 a) noexcept
{
    float t[4];
    a.store(t);
    return (t[0] + t[1]) + (t[2] + t[3]);
}

// |x| per lane (the sign bit cleared: exact on every architecture).
APP_ALWAYS_INLINE F32x4 abs(F32x4 a) noexcept
{
#if APP_SIMD_NEON
    return {vabsq_f32(a.v)};
#elif APP_SIMD_SSE2
    return {_mm_andnot_ps(_mm_set1_ps(-0.0f), a.v)};
#else
    F32x4 r;
    for (int i = 0; i < 4; ++i)
        r.v[i] = a.v[i] < 0.0f ? -a.v[i] : a.v[i];
    return r;
#endif
}

// The largest lane (ordinary values; exact).
APP_ALWAYS_INLINE float horizontalMax(F32x4 a) noexcept
{
    float t[4];
    a.store(t);
    const float x = t[0] > t[1] ? t[0] : t[1], y = t[2] > t[3] ? t[2] : t[3];
    return x > y ? x : y;
}

// A 4×4 transpose in registers: rows a, b, c, d become columns (a = {a0 b0 c0 d0}, …). Moves only: exact.
APP_ALWAYS_INLINE void transpose4(F32x4& a, F32x4& b, F32x4& c, F32x4& d) noexcept
{
#if APP_SIMD_NEON
    const float32x4x2_t ab = vtrnq_f32(a.v, b.v), cd = vtrnq_f32(c.v, d.v);
    a.v = vcombine_f32(vget_low_f32(ab.val[0]), vget_low_f32(cd.val[0]));
    b.v = vcombine_f32(vget_low_f32(ab.val[1]), vget_low_f32(cd.val[1]));
    c.v = vcombine_f32(vget_high_f32(ab.val[0]), vget_high_f32(cd.val[0]));
    d.v = vcombine_f32(vget_high_f32(ab.val[1]), vget_high_f32(cd.val[1]));
#elif APP_SIMD_SSE2
    _MM_TRANSPOSE4_PS(a.v, b.v, c.v, d.v);
#else
    F32x4* r[4] = {&a, &b, &c, &d};
    for (int i = 0; i < 4; ++i)
        for (int j = i + 1; j < 4; ++j)
        {
            const float t = r[i]->v[j];
            r[i]->v[j] = r[j]->v[i];
            r[j]->v[i] = t;
        }
#endif
}

constexpr const char* backendName() noexcept
{
#if APP_SIMD_NEON
    return "neon";
#elif APP_SIMD_SSE2
    return "sse2";
#else
    return "scalar";
#endif
}
} // namespace base::simd
