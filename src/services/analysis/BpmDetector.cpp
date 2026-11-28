#include "services/analysis/BpmDetector.h"

#include <algorithm>
#include <cmath>
#include <numbers>

namespace services::analysis
{
BpmDetector::BpmDetector() : BpmDetector(Options {}) {}

BpmDetector::BpmDetector(Options options) : options_(options)
{
    options_.sampleRate = std::max(options_.sampleRate, 8000.0);
    options_.minBpm = std::clamp(options_.minBpm, 20.0, 400.0);
    options_.maxBpm = std::clamp(options_.maxBpm, options_.minBpm + 1.0, 600.0);
    options_.windowSeconds = std::clamp(options_.windowSeconds, 2.0, 30.0);
    hop_ = std::max(1, static_cast<int>(std::lround(options_.sampleRate / kEnvelopeHz)));
    envHz_ = options_.sampleRate / hop_;
    minLag_ = static_cast<int>(std::floor(60.0 * envHz_ / options_.maxBpm));
    maxLag_ = static_cast<int>(std::ceil(60.0 * envHz_ / options_.minBpm));
    const auto size = static_cast<std::size_t>(std::lround(options_.windowSeconds * envHz_));
    ring_.assign(std::max(size, static_cast<std::size_t>(maxLag_) * 5), 0.0f);
    linear_.assign(ring_.size(), 0.0f);
    // One-pole high-pass at ~150 Hz: transients of hats and snares, and kicks' attacks, over the bass's steady energy.
    hpCoeff_ = static_cast<float>(std::exp(-2.0 * std::numbers::pi * 150.0 / options_.sampleRate));
    lowCoeff_ = 1.0 - std::exp(-1.0 / (0.010 * options_.sampleRate));
    highCoeff_ = 1.0 - std::exp(-1.0 / (0.003 * options_.sampleRate));
}

void BpmDetector::reset() noexcept
{
    std::fill(ring_.begin(), ring_.end(), 0.0f);
    write_ = filled_ = 0;
    low1_ = low2_ = high1_ = high_ = 0;
    hp2PrevIn_ = hp2PrevOut_ = 0;
    count_ = 0;
    hpPrevIn_ = hpPrevOut_ = 0;
    prevLow_ = prevHigh_ = 0;
    havePrev_ = false;
}

void BpmDetector::push(const float* mono, std::size_t frames) noexcept
{
    if (mono == nullptr)
        return;
    for (std::size_t i = 0; i < frames; ++i)
        sample(mono[i]);
}

void BpmDetector::pushStereo(const float* left, const float* right, std::size_t frames) noexcept
{
    if (left == nullptr && right == nullptr)
        return;
    for (std::size_t i = 0; i < frames; ++i)
    {
        const float l = left != nullptr ? left[i] : 0.0f, r = right != nullptr ? right[i] : 0.0f;
        sample(left != nullptr && right != nullptr ? 0.5f * (l + r) : l + r);
    }
}

void BpmDetector::sample(float x) noexcept
{
    if (! std::isfinite(x))
        x = 0.0f;
    // Two one-pole high-passes: the first splits off the low band (x - y1), both make the high band (12 dB/oct, so a
    // sustained bass tone barely reaches it).
    const float y1 = hpCoeff_ * (hpPrevOut_ + x - hpPrevIn_);
    hpPrevIn_ = x;
    hpPrevOut_ = std::abs(y1) < 1e-20f ? 0.0f : y1; // no denormals
    const float y = hpCoeff_ * (hp2PrevOut_ + y1 - hp2PrevIn_);
    hp2PrevIn_ = y1;
    hp2PrevOut_ = std::abs(y) < 1e-20f ? 0.0f : y;
    const double low = static_cast<double>(x) - static_cast<double>(y1);
    high1_ += highCoeff_ * (static_cast<double>(y) * static_cast<double>(y) - high1_);
    high_ += highCoeff_ * (high1_ - high_);
    low1_ += lowCoeff_ * (low * low - low1_);
    low2_ += lowCoeff_ * (low1_ - low2_);
    if (++count_ >= hop_)
        endHop();
}

void BpmDetector::endHop() noexcept
{
    const double low = std::sqrt(low2_), high = std::sqrt(high_);
    // A rise counts beyond 5 % of the whole level (both bands): residual ripple and noise jitter are not onsets.
    const double dead = 0.05 * (prevLow_ + prevHigh_);
    const double rise =
        havePrev_ ? std::max(0.0, low - prevLow_ - dead) + std::max(0.0, high - prevHigh_ - dead) : 0.0;
    prevLow_ = low;
    prevHigh_ = high;
    havePrev_ = true;
    count_ = 0;
    ring_[write_] = static_cast<float>(rise);
    write_ = (write_ + 1) % ring_.size();
    filled_ = std::min(filled_ + 1, ring_.size());
}

double BpmDetector::acf(const std::vector<float>& env, int lag) const noexcept
{
    const std::size_t n = filled_, l = static_cast<std::size_t>(lag);
    if (l >= n)
        return 0;
    double s = 0;
    for (std::size_t i = l; i < n; ++i)
        s += static_cast<double>(env[i]) * static_cast<double>(env[i - l]);
    return s / static_cast<double>(n - l); // unbiased: long lags are not penalised for their shorter overlap
}

double BpmDetector::peak(const std::vector<float>& env, int lag) const noexcept
{
    return std::max({acf(env, lag - 1), acf(env, lag), acf(env, lag + 1)});
}

// The lag of the correlation peak near `lag`, to a fraction of a hop (a parabola through the three samples).
double BpmDetector::refinedLag(const std::vector<float>& env, int lag) const noexcept
{
    // The exact peak within ±1 of the expected position first.
    int best = lag;
    double bestV = acf(env, lag);
    for (int d : {-1, 1})
        if (const double v = acf(env, lag + d); v > bestV)
        {
            bestV = v;
            best = lag + d;
        }
    const double a = acf(env, best - 1), b = bestV, c = acf(env, best + 1);
    const double den = a - 2 * b + c;
    const double off = den < 0 ? std::clamp(0.5 * (a - c) / den, -0.5, 0.5) : 0.0;
    return best + off;
}

BpmDetector::Estimate BpmDetector::estimate() const noexcept
{
    Estimate e;
    const std::size_t n = filled_;
    if (n < static_cast<std::size_t>(maxLag_) * 4)
        return e;
    // The window in time order, smoothed (1 4 6 4 1) / 16, mean removed.
    const std::size_t start = (write_ + ring_.size() - n) % ring_.size();
    auto at = [&](std::size_t i) noexcept
    {
        const std::size_t j = std::min(i, n - 1);
        return ring_[(start + j) % ring_.size()];
    };
    double mean = 0;
    for (std::size_t i = 0; i < n; ++i)
    {
        const float a = i >= 2 ? at(i - 2) : at(0), b = i >= 1 ? at(i - 1) : at(0);
        linear_[i] = (a + 4 * b + 6 * at(i) + 4 * at(i + 1) + at(i + 2)) / 16.0f;
        mean += static_cast<double>(linear_[i]);
    }
    mean /= static_cast<double>(n);
    for (std::size_t i = 0; i < n; ++i)
        linear_[i] = static_cast<float>(static_cast<double>(linear_[i]) - mean);
    const double zero = acf(linear_, 0);
    if (zero <= 1e-12)
        return e;

    double best = 0;
    int bestLag = 0;
    for (int lag = minLag_; lag <= maxLag_; ++lag)
        if (const double v = acf(linear_, lag); v > best)
        {
            best = v;
            bestLag = lag;
        }
    if (bestLag == 0)
        return e;
    // The shortest lag (fastest tempo) that is a local peak nearly as strong as the best.
    int lag = bestLag;
    for (int l = minLag_; l < bestLag; ++l)
    {
        const double v = acf(linear_, l);
        if (v >= kOctaveShare * best && v >= acf(linear_, l - 1) && v >= acf(linear_, l + 1))
        {
            lag = l;
            break;
        }
    }
    // Refine on the multiples the window holds (the longest span measures the period best).
    double period = refinedLag(linear_, lag);
    for (int k = 2; k <= 4; ++k)
    {
        const int lagK = static_cast<int>(std::lround(period * k));
        if (static_cast<std::size_t>(lagK + 2) * 2 > n)
            break;
        const double v = peak(linear_, lagK);
        if (v < 0.5 * best)
            break; // the multiple is not a clear peak (swing, tempo drift): keep the shorter measurement
        period = refinedLag(linear_, lagK) / k;
    }
    const double bpm = 60.0 * envHz_ / period;
    e.confidence = std::clamp(peak(linear_, lag) / zero, 0.0, 1.0);
    e.bpm = std::round(bpm * 10.0) / 10.0;
    e.valid = e.confidence >= kMinConfidence && e.bpm >= options_.minBpm - 0.05 && e.bpm <= options_.maxBpm + 0.05;
    return e;
}
} // namespace services::analysis
