// The codec group's data and conversions (see CodecMap.h). Device-independent.
#include "deck/platforms/sp16/io/CodecMap.h"

#include "deck/base/simd/F32x4.h"
#include "deck/platforms/shared/audio/PcmFormat.h"

#include <algorithm>
#include <charconv>
#include <cmath>
#include <cstring>

namespace deck::platform::imx6::io
{
bool parseTdmMap(std::string_view text, boards::TdmMap& base) noexcept
{
    static constexpr std::string_view kNames[] = {"main", "out34", "out56", "out78"};
    auto map = base;
    while (! text.empty())
    {
        const auto comma = text.find(',');
        const auto field = text.substr(0, comma);
        text = comma == std::string_view::npos ? std::string_view {} : text.substr(comma + 1);
        if (field.empty())
            continue;
        const auto colon = field.find(':'), slash = field.find('/');
        if (colon == std::string_view::npos || slash == std::string_view::npos || slash < colon)
            return false;
        const auto name = field.substr(0, colon);
        int port = -1;
        for (int p = 0; p < kTdmPairs; ++p)
            if (name == kNames[p])
                port = p;
        int l = -1, r = -1;
        const auto ls = field.substr(colon + 1, slash - colon - 1), rs = field.substr(slash + 1);
        const auto lr = std::from_chars(ls.data(), ls.data() + ls.size(), l);
        const auto rr = std::from_chars(rs.data(), rs.data() + rs.size(), r);
        if (port < 0 || lr.ec != std::errc {} || lr.ptr != ls.data() + ls.size() || rr.ec != std::errc {} ||
            rr.ptr != rs.data() + rs.size() || l < 0 || r < 0 || l >= boards::kMainPcmChannels ||
            r >= boards::kMainPcmChannels)
            return false;
        map[static_cast<std::size_t>(port)].left = l;
        map[static_cast<std::size_t>(port)].right = r;
    }
    base = map;
    return true;
}

namespace
{
namespace simd = base::simd;

bool allZero(const float* p, int n) noexcept // ±0.0 both count as silence
{
    const auto zero = simd::F32x4::zero();
    int i = 0;
    for (; i + 4 <= n; i += 4)
        if (simd::any(simd::greaterThan(simd::abs(simd::F32x4::load(p + i)), zero)))
            return false;
    for (; i < n; ++i)
        if (p[i] != 0.0f)
            return false;
    return true;
}

// One channel into its TDM slot: shared::toS16(x · gain) four at a time (clamp, × 32767, half away from zero).
void packChannel(const float* src, int frames, float gain, std::int16_t* out, TpdfDither* dither) noexcept
{
    constexpr int ch = boards::kMainPcmChannels;
    const auto lo = simd::F32x4::splat(-1.0f), hi = simd::F32x4::splat(1.0f), zero = simd::F32x4::zero();
    const auto up = simd::F32x4::splat(0.5f), down = simd::F32x4::splat(-0.5f);
    const auto full = simd::F32x4::splat(32767.0f), fullNeg = simd::F32x4::splat(-32767.0f);
    int i = 0;
    for (; i + 4 <= frames; i += 4)
    {
        __builtin_prefetch(src + i + 16); // two cache lines ahead
        const auto x = simd::min(simd::max(simd::F32x4::load(src + i) * gain, lo), hi);
        auto s = x * 32767.0f;
        if (dither != nullptr)
        {
            const auto d = simd::F32x4::set(dither->next(), dither->next(), dither->next(), dither->next());
            const auto quiet = simd::lessEqual(simd::abs(x), zero); // exactly 0: no dither
            s = simd::min(simd::max(s + simd::select(quiet, zero, d), fullNeg), full);
        }
        int v[4];
        simd::truncToInt(s + simd::select(simd::greaterEqual(s, zero), up, down)).store(v);
        for (int k = 0; k < 4; ++k)
            out[(i + k) * ch] = static_cast<std::int16_t>(v[k]);
    }
    for (; i < frames; ++i)
    {
        float s = std::clamp(src[i] * gain, -1.0f, 1.0f) * 32767.0f;
        if (dither != nullptr && s != 0.0f)
            s = std::clamp(s + dither->next(), -32767.0f, 32767.0f);
        out[i * ch] = static_cast<std::int16_t>(static_cast<int>(s + (s >= 0.0f ? 0.5f : -0.5f)));
    }
}
} // namespace

void packTdm(std::span<const float* const> logical, int frames, const boards::TdmMap& map, float gain,
             std::int16_t* out, TpdfDither* dither) noexcept
{
    constexpr int ch = boards::kMainPcmChannels;
    std::memset(out, 0, sizeof(std::int16_t) * static_cast<std::size_t>(frames * ch));
    for (int p = 0; p < kTdmPairs; ++p)
    {
        const auto& slot = map[static_cast<std::size_t>(p)];
        for (int side = 0; side < 2; ++side)
        {
            const auto c = static_cast<std::size_t>(2 * p + side);
            const int dst = side == 0 ? slot.left : slot.right;
            const float* src = c < logical.size() ? logical[c] : nullptr;
            if (src == nullptr || dst < 0 || allZero(src, frames))
                continue;
            packChannel(src, frames, gain, out + dst, dither);
        }
    }
}

void packS24(const float* l, const float* r, int frames, float gain, std::int32_t* out) noexcept
{
    for (int i = 0; i < frames; ++i)
    {
        out[2 * i] = l != nullptr ? shared::toS24(l[i] * gain) : 0;
        out[2 * i + 1] = r != nullptr ? shared::toS24(r[i] * gain) : 0;
    }
}

void unpackS24(const std::int32_t* in, int frames, float* l, float* r, float gain) noexcept
{
    for (int i = 0; i < frames; ++i)
    {
        l[i] = shared::fromS24(in[2 * i]) * gain;
        r[i] = shared::fromS24(in[2 * i + 1]) * gain;
    }
}

unsigned hpCutoffDacCode(int value1023) noexcept
{
    const double x = static_cast<double>(std::clamp(value1023, 0, 1023)) / 1023.0;
    const auto code = static_cast<int>(kDacMin + (kDacMax - kDacMin) * x * x * x + 0.5);
    return static_cast<unsigned>(std::clamp(code, kDacMin, kDacMax));
}
unsigned CvSlew::step(unsigned target, double elapsedMs) noexcept
{
    const auto t = static_cast<double>(target);
    if (value_ < 0.0)
        value_ = t;
    else
    {
        const double dt = std::clamp(elapsedMs, 0.0, 10.0 * kTauMs);
        value_ += (t - value_) * (1.0 - std::exp(-dt / kTauMs));
        if (std::abs(t - value_) < 0.5)
            value_ = t;
    }
    return static_cast<unsigned>(std::lround(value_));
}
} // namespace deck::platform::imx6::io
