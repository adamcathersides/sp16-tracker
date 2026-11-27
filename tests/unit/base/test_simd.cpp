#include "base/simd/F32x4.h"

#include <catch_amalgamated.hpp>

#include <bit>
#include <cstdint>
#include <random>

using namespace base::simd;

namespace
{
// The scalar reference, computed one rounded operation at a time.
float refMulAdd(float a, float b, float c)
{
    volatile float p = a * b;
    return p + c;
}
} // namespace

TEST_CASE("F32x4: matches the scalar reference bit for bit (no fused multiply-add)")
{
    INFO("backend " << backendName());
    std::mt19937 rng(42);
    std::uniform_real_distribution<float> d(-4.0f, 4.0f);
    for (int round = 0; round < 10'000; ++round)
    {
        float a[4], b[4], c[4], out[4];
        for (int i = 0; i < 4; ++i)
        {
            a[i] = d(rng);
            b[i] = d(rng);
            c[i] = d(rng);
        }
        mulAdd(F32x4::load(a), F32x4::load(b), F32x4::load(c)).store(out);
        for (int i = 0; i < 4; ++i)
            REQUIRE(std::bit_cast<std::uint32_t>(out[i]) == std::bit_cast<std::uint32_t>(refMulAdd(a[i], b[i], c[i])));
        (F32x4::load(a) - F32x4::load(b)).store(out);
        for (int i = 0; i < 4; ++i)
            REQUIRE(out[i] == a[i] - b[i]);
        min(F32x4::load(a), F32x4::load(b)).store(out);
        for (int i = 0; i < 4; ++i)
            REQUIRE(out[i] == (a[i] < b[i] ? a[i] : b[i]));
    }
}

TEST_CASE("F32x4: horizontal sum has a fixed order")
{
    const float v[4] = {1e8f, 1.0f, -1e8f, 1.0f};
    REQUIRE(horizontalSum(F32x4::load(v)) == (1e8f + 1.0f) + (-1e8f + 1.0f));
}

TEST_CASE("F32x4: clamp and splat")
{
    const float v[4] = {-2.0f, -0.5f, 0.5f, 2.0f};
    const auto r = clamp(F32x4::load(v), F32x4::splat(-1.0f), F32x4::splat(1.0f));
    REQUIRE(r.lane(0) == -1.0f);
    REQUIRE(r.lane(1) == -0.5f);
    REQUIRE(r.lane(3) == 1.0f);
}
