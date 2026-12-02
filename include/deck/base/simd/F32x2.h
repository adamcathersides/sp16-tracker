// Two floats (the L/R lanes of a stereo recursive filter), one source for every architecture, with the same no-fuse
// rule as F32x4: separate multiply and add, so the NEON, SSE2 and scalar builds give identical bits.
#pragma once

#include "deck/base/simd/F32x4.h"

namespace deck::base::simd
{
struct F32x2
{
#if DECK_SIMD_NEON
    float32x2_t v;
#elif DECK_SIMD_SSE2
    __m128 v; // lanes 0 and 1 used; 2 and 3 hold zeros
#else
    float v[2];
#endif

    static DECK_ALWAYS_INLINE F32x2 set(float a, float b) noexcept
    {
#if DECK_SIMD_NEON
        return {vset_lane_f32(b, vdup_n_f32(a), 1)};
#elif DECK_SIMD_SSE2
        return {_mm_setr_ps(a, b, 0.0f, 0.0f)};
#else
        return {{a, b}};
#endif
    }
    static DECK_ALWAYS_INLINE F32x2 load(const float* p) noexcept { return set(p[0], p[1]); }
    static DECK_ALWAYS_INLINE F32x2 splat(float x) noexcept { return set(x, x); }
    DECK_ALWAYS_INLINE float lo() const noexcept
    {
#if DECK_SIMD_NEON
        return vget_lane_f32(v, 0);
#elif DECK_SIMD_SSE2
        return _mm_cvtss_f32(v);
#else
        return v[0];
#endif
    }
    DECK_ALWAYS_INLINE float hi() const noexcept
    {
#if DECK_SIMD_NEON
        return vget_lane_f32(v, 1);
#elif DECK_SIMD_SSE2
        return _mm_cvtss_f32(_mm_shuffle_ps(v, v, _MM_SHUFFLE(1, 1, 1, 1)));
#else
        return v[1];
#endif
    }
    DECK_ALWAYS_INLINE void store(float* p) const noexcept
    {
        p[0] = lo();
        p[1] = hi();
    }
};

#if DECK_SIMD_NEON
 #define DECK_SIMD_BIN2(name, neon, sse, op)                                                                          \
     DECK_ALWAYS_INLINE F32x2 name(F32x2 a, F32x2 b) noexcept { return {neon(a.v, b.v)}; }
#elif DECK_SIMD_SSE2
 #define DECK_SIMD_BIN2(name, neon, sse, op)                                                                          \
     DECK_ALWAYS_INLINE F32x2 name(F32x2 a, F32x2 b) noexcept { return {sse(a.v, b.v)}; }
#else
 #define DECK_SIMD_BIN2(name, neon, sse, op)                                                                          \
     DECK_ALWAYS_INLINE F32x2 name(F32x2 a, F32x2 b) noexcept { return {{op(a.v[0], b.v[0]), op(a.v[1], b.v[1])}}; }
#endif
DECK_SIMD_BIN2(add, vadd_f32, _mm_add_ps, detail::add)
DECK_SIMD_BIN2(sub, vsub_f32, _mm_sub_ps, detail::sub)
DECK_SIMD_BIN2(mul, vmul_f32, _mm_mul_ps, detail::mul)
DECK_SIMD_BIN2(min, vmin_f32, _mm_min_ps, detail::min)
DECK_SIMD_BIN2(max, vmax_f32, _mm_max_ps, detail::max)
#undef DECK_SIMD_BIN2

DECK_ALWAYS_INLINE F32x2 operator+ (F32x2 a, F32x2 b) noexcept { return add(a, b); }
DECK_ALWAYS_INLINE F32x2 operator- (F32x2 a, F32x2 b) noexcept { return sub(a, b); }
DECK_ALWAYS_INLINE F32x2 operator* (F32x2 a, F32x2 b) noexcept { return mul(a, b); }
DECK_ALWAYS_INLINE F32x2 operator* (F32x2 a, float s) noexcept { return mul(a, F32x2::splat(s)); }
} // namespace deck::base::simd
