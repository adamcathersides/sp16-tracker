#include "engine/sampling/InputStage.h"

#include "engine/dsp/simd/Kernels.h"

#include <cstring>

namespace engine::sampling
{
void InputStage::process(stages::BlockBuffers& b) noexcept
{
    clip_ = 0;
    for (int c = 0; c < core::audio::kMaxInputs; ++c)
    {
        const float* in = b.inputs[static_cast<std::size_t>(c)];
        if (in == nullptr)
        {
            peak_[c] = 0.0f;
            continue;
        }
        const float p = simd::peakAbs(in, kBlockFrames);
        if (p >= kClipLevel)
            clip_ |= std::uint64_t {1} << c;
        if (! limiter_on_ || p <= limiter_.threshold())
        {
            peak_[c] = p; // the shaper is the identity here: the raw input is the post-limiter input
            continue;
        }
        float* out = shaped_[c];
        std::memcpy(out, in, sizeof shaped_[c]);
        limiter_.processChannel(out, kBlockFrames);
        // The shaper is monotonic in |x|, so the post-limiter peak is the shaped raw peak (no second pass).
        peak_[c] = limiter_.shape(p);
        b.inputs[static_cast<std::size_t>(c)] = out;
    }
}
} // namespace engine::sampling
