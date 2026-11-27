#include "platform/common/audio/ClockBridge.h"

#include <algorithm>
#include <cmath>

namespace platform::common
{
void DriftFifo::prepare(int channels, int capacityFrames)
{
    channels_ = std::max(0, channels);
    capacity_ = std::max(8, capacityFrames);
    data_.assign(static_cast<std::size_t>(channels_) * static_cast<std::size_t>(capacity_), 0.0f);
    prev_.assign(static_cast<std::size_t>(channels_), 0.0f);
    reset();
}

void DriftFifo::reset() noexcept
{
    head_ = count_ = 0;
    frac_ = 0.0;
    std::fill(prev_.begin(), prev_.end(), 0.0f);
}

float DriftFifo::at(int c, int i) const noexcept
{
    if (i < 0)
        return prev_[static_cast<std::size_t>(c)];
    if (i >= count_)
        i = count_ - 1; // the last frame repeated (only reached at the very end of a dry FIFO)
    if (i < 0)
        return 0.0f;
    const int k = (head_ + i) % capacity_;
    return data_[static_cast<std::size_t>(c) * static_cast<std::size_t>(capacity_) + static_cast<std::size_t>(k)];
}

void DriftFifo::push(const float* const* in, int n) noexcept
{
    const int room = capacity_ - count_;
    if (n > room)
    {
        ++overflows_;
        n = room;
    }
    for (int c = 0; c < channels_; ++c)
    {
        float* ch = data_.data() + static_cast<std::size_t>(c) * static_cast<std::size_t>(capacity_);
        int k = (head_ + count_) % capacity_;
        for (int i = 0; i < n; ++i)
        {
            ch[k] = in[c][i];
            if (++k == capacity_)
                k = 0;
        }
    }
    count_ += n;
}

void DriftFifo::consume(int frames) noexcept
{
    frames = std::min(frames, count_);
    if (frames <= 0)
        return;
    for (int c = 0; c < channels_; ++c)
        prev_[static_cast<std::size_t>(c)] = at(c, frames - 1);
    head_ = (head_ + frames) % capacity_;
    count_ -= frames;
}

int DriftFifo::pullable(double step) const noexcept
{
    // Hermite needs frames x[0 … 2] around the read position: the last usable position is count_ − 3.
    const double room = static_cast<double>(count_ - 3) - frac_;
    if (room < 0.0 || step <= 0.0)
        return 0;
    return static_cast<int>(room / step) + 1;
}

bool DriftFifo::pull(float* const* out, int n, double step) noexcept
{
    const int can = std::min(n, pullable(step));
    double pos = frac_; // relative to head_
    for (int i = 0; i < can; ++i)
    {
        const int k = static_cast<int>(pos);
        const float t = static_cast<float>(pos - k);
        for (int c = 0; c < channels_; ++c)
        {
            // 4-point, 3rd-order Hermite (Catmull-Rom) between x0 and x1.
            const float xm1 = at(c, k - 1), x0 = at(c, k), x1 = at(c, k + 1), x2 = at(c, k + 2);
            const float c1 = 0.5f * (x1 - xm1);
            const float c2 = xm1 - 2.5f * x0 + 2.0f * x1 - 0.5f * x2;
            const float c3 = 0.5f * (x2 - xm1) + 1.5f * (x0 - x1);
            out[c][i] = ((c3 * t + c2) * t + c1) * t + x0;
        }
        pos += step;
    }
    for (int c = 0; c < channels_; ++c)
        std::fill(out[c] + can, out[c] + n, 0.0f);
    const int whole = static_cast<int>(pos);
    consume(whole);
    frac_ = pos - whole;
    return can == n;
}

void DriftControl::reset(double nominal) noexcept
{
    nominal_ = nominal > 0.0 ? nominal : 1.0;
    step_ = nominal_;
    integral_ = smoothed_ = 0.0;
    primed_ = false;
}

double DriftControl::update(double fill, double target, int periodFrames) noexcept
{
    // The plant: each period the FIFO gains P × (USB rate − step) / nominal frames. A PI loop on the error e
    // (frames / P): correction u = Kp·e + I, I += Ki·e, with Kp = 0.004 and Ki = Kp² / 4 — critically damped, a time
    // constant of ≈ 1 / Kp = 250 periods (≈ 1.5 s at 256 frames). The error is low-passed over ≈ 10 periods first:
    // USB data comes in 1 ms packets, so the fill jumps by up to a packet (45 frames) from period to period, which
    // must not reach the ratio (it would be a pitch wobble).
    const double err = fill - target;
    smoothed_ = primed_ ? smoothed_ + 0.1 * (err - smoothed_) : err;
    primed_ = true;
    const double e = smoothed_ / std::max(1, periodFrames);
    integral_ = std::clamp(integral_ + 4e-6 * e, -2e-3, 2e-3);
    const double correction = std::clamp(0.004 * e + integral_, -2e-3, 2e-3);
    step_ = nominal_ * (1.0 + correction);
    return step_;
}
} // namespace platform::common
