// Limiter ("limiter"): a look-ahead brickwall limiter for the Master FX (also a Send or a track insert). The app's
// own design (no stock counterpart): it makes a mix louder up to a ceiling the output never crosses.
//
//   in × GAIN (ramped over a block) → soft clip toward the ceiling (CLIP) → detector → gain → out = in(−63) × gain
//   detector  p = |x| per channel, pulled toward max(|L|, |R|) by LINK; r = min(1, ceiling / p), the gain that
//             keeps that sample under the ceiling
//   look-ahead the minimum of r over the last 64 samples, then its mean over the last 64 samples: the gain starts
//             going down 63 samples before a peak and is at the peak's r (or lower) when the peak, delayed by 63
//             samples, comes out. The ramp is a straight line over 1.45 ms (no click, no overshoot).
//   release   rising gain follows a one-pole (RELEASE, the time to 63 %); falling gain is the look-ahead's at once
//   output    the delayed input × gain, clamped to ±ceiling (the guarantee against rounding)
//
// With a 64-sample window both look-ahead filters run in O(1) per sample on block data: the minimum over the last 64
// samples is min(prefix minimum of this block, suffix minimum of the previous one), and the mean is a running sum
// recomputed from the previous block at every block start (no drift).
//
// Knobs (descriptor page order = internal index k):
//   k0 GAIN      0 … +24 dB (0.5 dB steps)       drive into the limiter
//   k1 CEILING   −12.0 … 0.0 dBFS (0.1 dB steps)  the output peak level
//   k2 RELEASE   1 … 1000 ms (log)                the gain's return after a peak
//   k3 LINK      0 … 100 %                         0: each side limits alone; 100: both sides by the louder one
//   k4 CLIP      0 … 100 %                         a cubic soft clip toward the ceiling before the limiter: shaves
//                                                  short peaks as harmonics instead of gain reduction (louder)
//   k5 —                                           (the limiter is always fully wet: the shell's WetOnly law)
//
// Latency 63 samples (the shell does not compensate: plain dry/wet never applies, the mix law is WetOnly).
// Real time: no allocation after prepare (every buffer is a member, ≈ 2.6 KB), no libm per sample (the reciprocal
// is dsp::vmath::recip); the detector, the gain ramp and the output run four samples per base::simd::F32x4, the two
// scans and the release per sample. Budget 8k A9 cycles per block (tests/bench/bench_fx.cpp).
#pragma once

#include "core/Limits.h"
#include "fx/EffectBase.h"

namespace fx
{
class Limiter final : public EffectBase
{
public:
    static constexpr int kLookAhead = core::kBlockFrames; // the window (64)
    static constexpr int kLatency = kLookAhead - 1;
    enum Telemetry : int
    {
        kTelGainReduction = 0, // the block's deepest gain reduction, 0 … 1 = kGrFullScaleDb (the panel's GR bar)
    };
    static constexpr float kGrFullScaleDb = 24.0f;

    void prepare(double sampleRate, int maxBlock) override;
    void reset() noexcept override;
    void setParam(int index, float value01) noexcept override;
    void setOption(int which, int value) noexcept override; // kClearState
    void process(float* left, float* right, const ProcessContext&) noexcept override;
    int latencySamples() const noexcept override { return kLatency; }
    float telemetry(int which) const noexcept override;

    // The laws (the knob texts and the tests).
    static float gainDb(float v) noexcept;    // 0 … 24
    static float ceilingDb(float v) noexcept; // −12 … 0
    static float releaseMs(float v) noexcept; // 1 … 1000
    static float percent(float v) noexcept;   // 0 … 100

    // Introspection (tests).
    float gain(int channel) const noexcept { return env_[channel]; }

private:
    void targets(bool snap) noexcept;
    void clearState() noexcept;

    double fs_ = 44100.0;
    float v_[core::kKnobs]{0.0f, 117.0f / 120.0f, 0.6f, 1.0f, 0.0f, 0.0f}; // the catalogue's insert defaults
    float lastV_[5]{-1.0f, -1.0f, -1.0f, -1.0f, -1.0f};
    float gainCur_ = 1.0f, gainTgt_ = 1.0f, ceil_ = 1.0f, rel_ = 0.001f, link_ = 1.0f, clip_ = 0.0f;
    float minGain_ = 1.0f;

    alignas(16) float x_[2][kLookAhead]{};       // this block after GAIN and CLIP
    alignas(16) float prevX_[2][kLookAhead]{};   // the previous block's
    alignas(16) float r_[2][kLookAhead]{};       // the detector's gain per sample
    alignas(16) float m_[2][kLookAhead]{};       // the window minimum per sample
    alignas(16) float prevM_[2][kLookAhead]{};   // the previous block's
    float suffix_[2][kLookAhead + 1]{};          // the previous block's suffix minimum of r (index 64 = 1)
    float env_[2]{1.0f, 1.0f};
};
} // namespace fx
