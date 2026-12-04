// Transient Shaper ("transient"): more or less attack and sustain, whatever the level (no threshold). The app's own
// design (no stock counterpart); the drum tool of a sampler: a kick that clicks, a snare without its ring, a loop
// with more punch.
//
//   level      x = max(|L|, |R|) (the two sides shaped together: the image never moves)
//   followers  four envelopes in the four lanes of one base::simd::F32x4, per sample e += (x − e)·(x > e ? atk : rel)
//                A  fast attack (0.1 ms), release 3·TIME      the level, at once
//                B  attack TIME, release 3·TIME              the level, late by TIME
//                C  fast attack, release 25·TIME             the level with a long memory
//   gain       log2 g = ATTACK·1.5·(log2 A − log2 B)   (A runs ahead of B only at an onset: the attack)
//                     + SUSTAIN·1.0·(log2 C − log2 A)   (C stays up while A falls: the tail)
//              clamped to −24 … +15 dB; every envelope floored at −100 dBFS, so silence is never shaped
//   out        x·g × OUTPUT, then CLIP: a cubic soft clip at 0 dBFS mixed in (boosted attacks stay under it)
//
// Knobs (descriptor page order = internal index k):
//   k0 ATTACK   −100 … +100 %        k3 OUTPUT  −12 … +12 dB (0.5 dB steps)
//   k1 SUSTAIN  −100 … +100 %        k4 CLIP    0 … 100 %
//   k2 TIME     1 … 50 ms (log)      k5 MIX     the shell's
//
// Real time: no allocation, no libm per sample (dsp::vmath log2 / exp2). The followers run one vector per sample;
// their logs are stored, transposed four samples at a time (transpose4) and the gain law, exp2, OUTPUT and CLIP run
// four samples per vector. Budget 6k A9 cycles per block (tests/bench/bench_fx.cpp).
#pragma once

#include "core/Limits.h"
#include "fx/EffectBase.h"

namespace fx
{
class TransientShaper final : public EffectBase
{
public:
    static constexpr float kFastMs = 0.1f;
    static constexpr float kReleaseTimes = 3.0f;  // A and B release = 3·TIME
    static constexpr float kSustainTimes = 25.0f; // C release = 25·TIME
    static constexpr float kAttackScale = 1.5f, kSustainScale = 1.0f;
    static constexpr float kMinLog2 = -4.0f, kMaxLog2 = 2.5f; // −24 … +15 dB
    static constexpr float kFloor = 1.0e-5f;                  // −100 dBFS
    enum Telemetry : int
    {
        kTelGain = 0, // the block's last gain in dB / 24 (−1 … +0.625): the panel's gain bar
    };

    void prepare(double sampleRate, int maxBlock) override;
    void reset() noexcept override;
    void setParam(int index, float value01) noexcept override;
    void setOption(int which, int value) noexcept override; // kClearState
    void process(float* left, float* right, const ProcessContext&) noexcept override;
    float telemetry(int which) const noexcept override;

    // The laws (the knob texts and the tests).
    static int amountPct(float v) noexcept; // −100 … 100 (ATTACK, SUSTAIN)
    static float timeMs(float v) noexcept;  // 1 … 50
    static float outputDb(float v) noexcept; // −12 … 12
    static int percent(float v) noexcept;   // 0 … 100

    float lastGainDb() const noexcept { return lastGainDb_; }

private:
    void targets(bool snap) noexcept;
    void clearState() noexcept;

    double fs_ = 44100.0;
    float v_[core::kKnobs]{0.75f, 0.5f, 0.69f, 0.5f, 0.0f, 1.0f};
    float lastV_[5]{-1.0f, -1.0f, -1.0f, -1.0f, -1.0f};
    alignas(16) float atk_[4]{}, rel_[4]{}, env_[4]{};
    float attack_ = 0.5f, sustain_ = 0.0f, out_ = 1.0f, outTgt_ = 1.0f, clip_ = 0.0f;
    float lastGainDb_ = 0.0f;
    alignas(16) float logs_[core::kBlockFrames][4]{};
};
} // namespace fx
