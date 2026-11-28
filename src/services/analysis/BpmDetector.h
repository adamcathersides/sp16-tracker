// AUDIO INPUT BPM (manual A p.16; plan §14.1 P2, services/analysis): the tempo of the signal at the audio inputs,
// 70–180 BPM, shown on the BPM / QUANTIZE screen and taken over as the project tempo on request.
//
// Not real-time: the audio thread's capture taps hand blocks to a worker, which push()es them here; estimate() is cheap
// enough to call a few times per second from that worker (or the UI). No allocation after construction.
//
// Method (an onset-strength autocorrelation, the classic tempo estimator):
//   1. onset envelope at ~200 Hz: every 5 ms hop, the RMS level of two bands (below / above 150 Hz: kicks and bass, the
//      rest; the high band 12 dB/oct), from smoothed energies (two 10 ms one-poles for the low band, so a sustained
//      40 Hz tone does not ripple; two of 3 ms for the high band); the envelope value is the sum of their rises beyond 5 % of the previous total level
//      (transients count, decays, the residual ripple of tones and the jitter of noise do not; a hit counts by its
//      level, so quiet hats weigh less than the kick and snare);
//   2. the last `windowSeconds` of that envelope, smoothed (a 5-tap binomial: a beat's correlation peak spans several
//      lags instead of falling between two), mean removed, autocorrelated over the beat periods of minBpm–maxBpm;
//   3. the beat period = the shortest lag whose correlation reaches kOctaveShare of the best one (a click at 160 BPM
//      also correlates at the 80 BPM lag; the faster reading wins only when its own evidence is nearly as strong),
//      refined with a parabola on the peak and on its multiples (2T, 3T, 4T: the period measured over a longer span);
//   4. the confidence is the peak's normalised correlation; an estimate is valid when it is above kMinConfidence and
//      the envelope holds at least four beats.
#pragma once

#include <cstddef>
#include <vector>

namespace services::analysis
{
class BpmDetector
{
public:
    struct Options
    {
        double sampleRate = 44100.0;
        double minBpm = 70.0; // lint-ok: the manual's range
        double maxBpm = 180.0;
        double windowSeconds = 8.0;
    };
    struct Estimate
    {
        bool valid = false;
        double bpm = 0;        // one decimal (the BPM field's resolution)
        double confidence = 0; // 0..1
    };

    static constexpr double kEnvelopeHz = 200.0;
    static constexpr double kOctaveShare = 0.7;
    static constexpr double kMinConfidence = 0.2;

    BpmDetector();
    explicit BpmDetector(Options options);

    void push(const float* mono, std::size_t frames) noexcept;
    // Stereo (either pointer may be null): the mid signal.
    void pushStereo(const float* left, const float* right, std::size_t frames) noexcept;
    Estimate estimate() const noexcept;
    void reset() noexcept;

    const Options& options() const noexcept { return options_; }
    double secondsHeard() const noexcept { return static_cast<double>(filled_) / envHz_; }

private:
    void sample(float x) noexcept;
    void endHop() noexcept;
    double acf(const std::vector<float>& env, int lag) const noexcept;
    double peak(const std::vector<float>& env, int lag) const noexcept; // the best of lag-1, lag, lag+1
    double refinedLag(const std::vector<float>& env, int lag) const noexcept;

    Options options_;
    int hop_ = 0;           // input frames per envelope value
    double envHz_ = 0;      // sampleRate / hop_ (≈ kEnvelopeHz)
    int minLag_ = 0, maxLag_ = 0;
    std::vector<float> ring_; // envelope history
    std::size_t write_ = 0, filled_ = 0;
    mutable std::vector<float> linear_; // estimate()'s scratch: the window in time order, mean removed
    // per-hop state
    double low1_ = 0, low2_ = 0, high1_ = 0, high_ = 0; // smoothed band energies
    float hp2PrevIn_ = 0, hp2PrevOut_ = 0;
    double lowCoeff_ = 0, highCoeff_ = 0;
    int count_ = 0;
    float hpPrevIn_ = 0, hpPrevOut_ = 0, hpCoeff_ = 0;
    double prevLow_ = 0, prevHigh_ = 0;
    bool havePrev_ = false;
};
} // namespace services::analysis
