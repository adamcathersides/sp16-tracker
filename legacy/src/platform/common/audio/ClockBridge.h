// HYBRID audio (external USB audio interface plan §3.3, technical review §2): the unit's codec stays the clock the
// engine runs on, a USB interface runs beside it on its own crystal. Its inputs reach the engine and the engine's
// ports reach its outputs through one drift-tracking resampler per direction, driven from the codec's audio thread
// with non-blocking reads and writes (plan D8: no second real-time thread).
//
//   capture   USB frames, whenever they arrive → FIFO (source rate) → exactly one codec period, read at `step` source
//             frames per output frame
//   playback  one codec period from the engine → FIFO (codec rate) → as many USB frames as keep its buffer at the
//             target, read at 1 / step
//
// `step` = nominal (USB rate / codec rate) × (1 + correction): a PI loop on how full the capture FIFO is (or the
// playback FIFO when the interface has no inputs) keeps it near its target, so neither side drifts away; the
// correction is clamped to ±2000 ppm (two crystals are within ±100 ppm). Interpolation: 4-point cubic Hermite
// (the ratio is ≈ 1: its images sit far below the converters' noise for program material; plan §3.3's 16-tap sinc
// stays the upgrade if listening says otherwise). A FIFO that runs dry or overflows (a USB hiccup) is re-primed:
// silence for about one period, counted in drops().
//
// Audio thread only; prepare() allocates (message thread, device stopped).
#pragma once

#include <cstdint>
#include <vector>

namespace platform::common
{
// One direction: a planar FIFO of source frames read at a fractional position.
class DriftFifo
{
public:
    void prepare(int channels, int capacityFrames);
    void reset() noexcept;
    int channels() const noexcept { return channels_; }
    // Source frames waiting beyond the read position (fractional).
    double fill() const noexcept { return static_cast<double>(count_) - frac_; }
    // Appends n frames (planar, in[c][i]); what does not fit is dropped (overflow, counted).
    void push(const float* const* in, int n) noexcept;
    // Writes n output frames into out[c] (planar) reading `step` source frames per output frame; false (and silence
    // from the first missing frame on) when the FIFO runs dry.
    bool pull(float* const* out, int n, double step) noexcept;
    // How many output frames pull() can make at `step` before running dry.
    int pullable(double step) const noexcept;
    std::uint64_t overflows() const noexcept { return overflows_; }

private:
    float at(int c, int i) const noexcept; // i-th waiting frame of channel c (i may be −1 … count_ + 2)
    void consume(int frames) noexcept;

    int channels_ = 0, capacity_ = 0;
    std::vector<float> data_; // channels_ × capacity_, ring
    int head_ = 0;            // index of the first waiting frame
    int count_ = 0;           // waiting frames
    double frac_ = 0.0;       // read position within the first waiting frame [0, 1)
    std::vector<float> prev_; // the frame before head_ per channel (Hermite's x[−1])
    std::uint64_t overflows_ = 0;
};

// The PI loop: fill error (frames) → step correction.
class DriftControl
{
public:
    void reset(double nominal) noexcept;
    // Called once per codec period of `periodFrames` with the measured fill and its target (source frames).
    double update(double fill, double target, int periodFrames) noexcept;
    double step() const noexcept { return step_; }
    double ppm() const noexcept { return integral_ * 1e6; } // the other clock as the loop has found it

private:
    double nominal_ = 1.0, step_ = 1.0, integral_ = 0.0, smoothed_ = 0.0;
    bool primed_ = false;
};
} // namespace platform::common
