// Limiter — see Limiter.h.
#include "fx/effects/Limiter.h"

#include "dsp/kernels/delay_kernels.h"
#include "dsp/kernels/vec_math.h"
#include "fx/EffectRegistryOrder.h"
#include "fx/FxShell.h"
#include "fx/effects/Effects.h"

#include <cmath>

namespace fx
{
namespace
{
constexpr int kN = core::kBlockFrames;
static_assert(kN % 4 == 0 && Limiter::kLookAhead == kN);
using F = base::simd::F32x4;
using dsp::delay::rintIdx;

float dbToGain(float db) noexcept
{
    return static_cast<float>(std::pow(10.0, static_cast<double>(db) / 20.0));
}
} // namespace

// ---------------------------------------------------------------------------------------------------- laws

float Limiter::gainDb(float v) noexcept
{
    return 0.5f * static_cast<float>(rintIdx(0, 49, v));
}
float Limiter::ceilingDb(float v) noexcept
{
    return 0.1f * static_cast<float>(rintIdx(-120, 1, v));
}
float Limiter::releaseMs(float v) noexcept
{
    return static_cast<float>(std::pow(10.0, 0.03 * static_cast<double>(rintIdx(0, 101, v))));
}
float Limiter::percent(float v) noexcept
{
    return static_cast<float>(rintIdx(0, 101, v));
}

// ---------------------------------------------------------------------------------------------------- set-up

void Limiter::prepare(double sampleRate, int)
{
    fs_ = sampleRate;
    reset();
}

void Limiter::clearState() noexcept
{
    for (int c = 0; c < 2; ++c)
    {
        for (int i = 0; i < kN; ++i)
        {
            prevX_[c][i] = 0.0f;
            prevM_[c][i] = 1.0f;
        }
        for (int i = 0; i <= kN; ++i)
            suffix_[c][i] = 1.0f;
        env_[c] = 1.0f;
    }
    minGain_ = 1.0f;
}

void Limiter::reset() noexcept
{
    for (auto& v : lastV_)
        v = -1.0f;
    targets(true);
    clearState();
}

void Limiter::setParam(int index, float value01) noexcept
{
    if (index >= 0 && index < core::kKnobs)
        v_[index] = value01;
}

void Limiter::setOption(int which, int value) noexcept
{
    if (which == kClearState && value != 0)
        clearState();
}

float Limiter::telemetry(int which) const noexcept
{
    if (which != kTelGainReduction || minGain_ >= 1.0f)
        return 0.0f;
    const float db = -20.0f * std::log10(minGain_ > 1.0e-6f ? minGain_ : 1.0e-6f);
    return db >= kGrFullScaleDb ? 1.0f : db / kGrFullScaleDb;
}

void Limiter::targets(bool snap) noexcept // control rate: only what changed
{
    if (v_[0] != lastV_[0])
    {
        lastV_[0] = v_[0];
        gainTgt_ = dbToGain(gainDb(v_[0]));
    }
    if (v_[1] != lastV_[1])
    {
        lastV_[1] = v_[1];
        ceil_ = dbToGain(ceilingDb(v_[1]));
    }
    if (v_[2] != lastV_[2])
    {
        lastV_[2] = v_[2];
        rel_ = static_cast<float>(1.0 - std::exp(-1000.0 / (static_cast<double>(releaseMs(v_[2])) * fs_)));
    }
    if (v_[3] != lastV_[3])
    {
        lastV_[3] = v_[3];
        link_ = percent(v_[3]) / 100.0f;
    }
    if (v_[4] != lastV_[4])
    {
        lastV_[4] = v_[4];
        clip_ = percent(v_[4]) / 100.0f;
    }
    if (snap)
        gainCur_ = gainTgt_;
}

// ---------------------------------------------------------------------------------------------------- audio

void Limiter::process(float* left, float* right, const ProcessContext&) noexcept
{
    namespace s = base::simd;
    namespace vm = dsp::vmath;
    targets(false);
    float* io[2] = {left, right};

    // GAIN (a straight ramp to a new value over the block) and CLIP: x = g·in; x += clip·(c·softClip(x/c) − x)
    const float g0 = gainCur_, dg = (gainTgt_ - gainCur_) / static_cast<float>(kN);
    gainCur_ = gainTgt_;
    const F ramp = F::set(0.0f, 1.0f, 2.0f, 3.0f) * dg;
    const F c = F::splat(ceil_), invC = F::splat(1.0f / ceil_), clip = F::splat(clip_);
    for (int ch = 0; ch < 2; ++ch)
        for (int i = 0; i < kN; i += 4)
        {
            const F g = F::splat(g0 + static_cast<float>(i) * dg) + ramp;
            F x = F::load(io[ch] + i) * g;
            if (clip_ > 0.0f)
                x = x + clip * (c * vm::softClip(x * invC) - x);
            x.store(x_[ch] + i);
        }

    // the detector: r = ceiling / max(p, ceiling), p = |x| pulled toward the louder side by LINK
    const F link = F::splat(link_);
    for (int i = 0; i < kN; i += 4)
    {
        const F aL = s::abs(F::load(x_[0] + i)), aR = s::abs(F::load(x_[1] + i));
        const F mx = s::max(aL, aR);
        const F pL = aL + link * (mx - aL), pR = aR + link * (mx - aR);
        s::min(c * vm::recip(s::max(pL, c)), F::splat(1.0f)).store(r_[0] + i);
        s::min(c * vm::recip(s::max(pR, c)), F::splat(1.0f)).store(r_[1] + i);
    }

    // the look-ahead (window minimum, then window mean), the release, the delayed output
    constexpr float kInvN = 1.0f / static_cast<float>(kN);
    float lowest = 1.0f;
    for (int ch = 0; ch < 2; ++ch)
    {
        const float* r = r_[ch];
        float* m = m_[ch];
        float* pm = prevM_[ch];
        float* suf = suffix_[ch];
        float pre = 1.0f;
        for (int i = 0; i < kN; ++i) // min over [i − 63, i] = min(this block's [0, i], the previous block's [i + 1, 63])
        {
            pre = r[i] < pre ? r[i] : pre;
            m[i] = pre < suf[i + 1] ? pre : suf[i + 1];
        }
        float sum = 0.0f;
        for (int i = 0; i < kN; ++i)
            sum += pm[i];
        float env = env_[ch];
        const float rel = rel_;
        const float* px = prevX_[ch];
        float* out = io[ch];
        for (int i = 0; i < kN; ++i)
        {
            sum += m[i] - pm[i]; // mean over [i − 63, i]
            const float b = sum * kInvN;
            env = b < env ? b : env + (b - env) * rel;
            lowest = env < lowest ? env : lowest;
            const float xd = i < kN - 1 ? px[i + 1] : x_[ch][0]; // the input 63 samples ago
            out[i] = xd * env;
        }
        env_[ch] = env;
        suf[kN] = 1.0f; // this block's suffix minimum, for the next block
        for (int i = kN - 1; i >= 0; --i)
            suf[i] = r[i] < suf[i + 1] ? r[i] : suf[i + 1];
        for (int i = 0; i < kN; i += 4)
        {
            F::load(m + i).store(pm + i);
            F::load(x_[ch] + i).store(prevX_[ch] + i);
            s::clamp(F::load(out + i), F::splat(-ceil_), c).store(out + i);
        }
    }
    minGain_ = lowest;
}
} // namespace fx

// Registration: every slot kind (the Master first of all); the input never faded (the limiter only lowers the gain),
// no wet high-pass, always fully wet (WetOnly: k5 has no knob). The panel shows the IN / GR / OUT meters over the
// GAIN → CEILING transfer.
const fx::EffectDescriptor fx::effects::kLimiterEffect{
    .id = "limiter",
    .name = "LIMITER",
    .slots = fx::kAllSlotKinds,
    .params = {"fx.limiter.gain", "fx.limiter.ceiling", "fx.limiter.release", "fx.limiter.link", "fx.limiter.clip", ""},
    .options = {},
    .visual = "limiter",
    .shell = {.gateMode = static_cast<std::uint8_t>(fx::GateMode::Open),
              .mixLaw = static_cast<std::uint8_t>(fx::MixLaw::WetOnly),
              .wetHighPass = false,
              .skipWhenSilent = false,
              .clampOutput = false},
    .create = &fx::make<fx::Limiter>,
    .featureFlag = {}};
