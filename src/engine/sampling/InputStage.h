// engine::sampling::InputStage — the input stage (spec 02-features/sampling.md SMP-003/004,
// mixer-and-routing.md MIX-021, audio-engine.md "Reference signal flow": INPUT LEVEL → SOFT LIMIT on/off → input
// meter → SAMPLING source | Thru tracks | REC MONITOR).
//
//   raw input (BlockBuffers::inputs, every channel one block late) → clip detect (raw |x| ≥ kClipLevel) → soft limiter
//   (on/off, default OFF: engine::mixer::SoftLimiter, transparent ≤ −3 dBFS, soft knee to the −0.3 dBFS ceiling, NEON;
//   a static shaper, so each channel alone gives what a linked pair gave) → peak meter → BlockBuffers::inputs again.
//   Everything after it — Thru tracks (8a), the input monitor, the MeterFeed input peak, the sampler's input — reads
//   the post-limiter channels.
//
// Limiter OFF (the default) or a channel below −3 dBFS: no copy, the pointer stays the raw input (the shaper is
// identity there). Limiter ON and a louder channel: one copy of 64 floats into this stage's buffer, then the shaper.
//
// Threads: audio thread only (setLimiter from the step-1 drain); no allocation. Budget: limiter ≤ 300,
// meter ≤ 60 A9 cycles per block and stereo pair (a USB interface's 10 inputs: 5 pairs).
#pragma once

#include "core/audio/InputChannels.h"
#include "engine/EngineApi.h"
#include "engine/mixer/Mixer.h"
#include "engine/stages/BlockBuffers.h"

#include <cstdint>

namespace engine::sampling
{
class InputStage
{
public:
    static constexpr float kClipLevel = 0.9999f; // S16 full scale is 32767/32768 = 0.99997

    void setLimiter(bool on) noexcept { limiter_on_ = on; }
    bool limiter() const noexcept { return limiter_on_; }

    // Step 1½ (after the FIFO drain, before 8a): b.inputs → the post-limiter channels. Absent channels: peak 0.
    void process(stages::BlockBuffers& b) noexcept;

    float peak(int ch) const noexcept // post-limiter, this block (AudioIO::in index)
    {
        return ch >= 0 && ch < core::audio::kMaxInputs ? peak_[ch] : 0.0f;
    }
    bool clipped() const noexcept { return clip_ != 0; }       // a raw input channel reached full scale this block
    bool clipped(int ch) const noexcept { return ch >= 0 && ch < 64 && ((clip_ >> ch) & 1u) != 0; }
    const mixer::SoftLimiter& shaper() const noexcept { return limiter_; }

private:
    mixer::SoftLimiter limiter_; // builds its table in the constructor (message thread, with the engine)
    bool limiter_on_ = false;
    std::uint64_t clip_ = 0; // bit c = raw channel c clipped this block
    float peak_[core::audio::kMaxInputs] {};
    alignas(16) float shaped_[core::audio::kMaxInputs][kBlockFrames] {};
};
} // namespace engine::sampling
