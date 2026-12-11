// A diagnostic audio callback: a sine on the first two outputs at −18 dBFS with a 20 ms fade-in, everything else
// silent. What an app plays before its engine exists, and what the audio devices' tests listen to. Real-time safe.
#pragma once

#include "deck/hal/Audio.h"

#include <atomic>
#include <cmath>
#include <numbers>

namespace deck::hal
{
class TestTone final : public AudioCallback
{
public:
    explicit TestTone(double hz) : hz_(hz) {}

    void prepare(const AudioFormat& f) override
    {
        step_ = 2.0 * std::numbers::pi * hz_ / f.rate;
        fadeStep_ = static_cast<float>(1.0 / (0.02 * f.rate));
        phase_ = 0.0;
        gain_ = 0.0f;
    }

    void process(const AudioIO& io) noexcept override
    {
        for (std::size_t c = 0; c < io.outputs.size(); ++c)
            for (int i = 0; i < io.frames; ++i)
                io.outputs[c][i] = 0.0f;
        if (hz_ > 0.0 && ! io.outputs.empty())
        {
            for (int i = 0; i < io.frames; ++i)
            {
                gain_ = gain_ + fadeStep_ > 1.0f ? 1.0f : gain_ + fadeStep_;
                const float v = static_cast<float>(std::sin(phase_)) * kLevel * gain_;
                phase_ += step_;
                if (phase_ > 2.0 * std::numbers::pi)
                    phase_ -= 2.0 * std::numbers::pi;
                io.outputs[0][i] = v;
                if (io.outputs.size() > 1)
                    io.outputs[1][i] = v;
            }
        }
        periods_.fetch_add(1, std::memory_order_relaxed);
    }

    std::uint64_t periods() const noexcept { return periods_.load(std::memory_order_relaxed); }

    static constexpr float kLevel = 0.125f; // −18 dBFS

private:
    double hz_;
    double step_ = 0.0, phase_ = 0.0;
    float gain_ = 0.0f, fadeStep_ = 0.0f;
    std::atomic<std::uint64_t> periods_ {0};
};
} // namespace deck::hal
