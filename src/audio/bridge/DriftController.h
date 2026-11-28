// The drift controller of one secondary device (plan §8.3): keeps the capture ring's fill at its target by steering
// the converter's ratio (device frames per master frame) — a two-stage PI loop on a low-passed fill error.
//
//   target   P_master + B_burst + J: B_burst = max(largest commit seen, 45 frames), learned during the first second
//            (USB delivers in URB bursts of 1–8 ms), J = 3 ms of scheduling jitter (132 frames at 44.1 kHz).
//   error    e = (fill − target) / P_master, sampled once per master period, low-passed by an EMA α = 1/32.
//   acquire  Kp 4e-3, Ki 4e-6 (critically damped, Ki = Kp² / 4; τ ≈ 2.9 s) for 9 s (≈ 3 τ); seeded with a stored
//            offset, until the error is below P/4 and the integrator has moved < 10 ppm for 1 s (a re-plug: ~1 s).
//   track    Kp 5e-4, Ki 6.25e-8 (τ ≈ 23 s); the integrator carries over.
//   gains    stated for P = 256 and scaled with the period (Kp · P/256, Ki · (P/256)²), so the time constants are the
//            same at every BUFFER SIZE.
//   priming  the owner starts (and re-primes) with the ring at exactly the target, discarding the excess: a start-up
//            error of a whole burst would wind the integrator up by hundreds of ppm.
//
// Deviations from the plan's §8.3 sketch, found in tests/unit/audio/test_drift_controller.cpp: acquisition ends on a
// settled integrator or after 9 s, not after 3 s (which left 30–50 ppm of bias for the slow track loop); no dead zone on the
// P term (with it the loop is integral-only near the target and oscillates with a 25 s period); gains scaled with P.
//   clamp    ±1000 ppm on the correction; a loop held at the clamp for 2 s is "pinned" (a fault the GUI reports).
//   seed     the integrator starts from the device's stored ppm, so a re-plug locks in well under a second.
//
// The playback direction reuses this ratio; its own trim (PlaybackTrim) is a P-only correction on the play ring.
// Plain arithmetic, no state shared between threads: the owner (the master side of the bridge) calls update().
#pragma once

#include <cstdint>

namespace audio::bridge
{
struct DriftTuning
{
    double alpha = 1.0 / 32.0;
    double acquireSeconds = 9.0;  // at most (≈ 3 τ of the acquire loop)
    double lockSeconds = 1.0;     // |m| < P/4 with the integrator settled for this long ends acquisition early
    double settledPpm = 10.0;     // "settled": the integrator moved less than this over the calm window
    double kpAcquire = 4e-3, kiAcquire = 4e-6;
    double kpTrack = 5e-4, kiTrack = 6.25e-8;
    double clamp = 1e-3;          // ±1000 ppm
    double pinnedSeconds = 2.0;
    double minBurst = 45.0;       // frames: one 1 ms URB at 44.1 kHz
    double jitterSeconds = 0.003; // J
    double learnSeconds = 1.0;    // B_burst learning window
    double deadZone = 0.0;        // P-term dead zone as a fraction of B_burst (0: see the note above)
    double referencePeriod = 256.0; // the period the gains are stated for
};

class DriftController
{
public:
    enum class Stage : std::uint8_t
    {
        Acquire,
        Track,
    };

    // `masterPeriod` frames per master period at `masterRate`; `seeded`: `seedPpm` is the device's stored offset.
    void reset(int masterPeriod, double masterRate, bool seeded = false, double seedPpm = 0.0,
               const DriftTuning& tuning = {}) noexcept;
    // Restarts the error filter after a re-prime (the integrator, stage and learned burst are kept).
    void rearm() noexcept { primed_ = false; }

    // Reports the largest burst (frames) seen since the last call; only used during the learning window.
    void observeBurst(double frames) noexcept;
    double target() const noexcept { return target_; }
    double burst() const noexcept { return burst_; }

    // One master period: `fill` frames in the ring (signed sense: more fill than target = raise the ratio). Returns the
    // correction u; the ratio is nominal · (1 + u).
    double update(double fill) noexcept;

    double correction() const noexcept { return u_; }
    double ppm() const noexcept { return integral_ * 1e6; } // the other clock's offset as the loop has found it
    Stage stage() const noexcept { return stage_; }
    bool locked() const noexcept { return stage_ == Stage::Track; }
    bool pinned() const noexcept { return pinnedPeriods_ >= pinnedLimit_; }
    double filteredError() const noexcept { return m_; } // frames

private:
    DriftTuning t_ {};
    int period_ = 256;
    double rate_ = 44100.0;
    double target_ = 433.0, burst_ = 45.0;
    double m_ = 0.0, integral_ = 0.0, u_ = 0.0, calmRef_ = 0.0;
    bool primed_ = false, seeded_ = false;
    Stage stage_ = Stage::Acquire;
    std::int64_t periods_ = 0, calmPeriods_ = 0, pinnedPeriods_ = 0;
    std::int64_t acquirePeriods_ = 0, lockPeriods_ = 0, learnPeriods_ = 0, pinnedLimit_ = 0;
};

// The playback ring's trim (plan §8.3): P-only on its low-passed fill error, ±50 ppm, on top of the capture ratio.
class PlaybackTrim
{
public:
    void reset(double target, double scale, double kp = 2e-4, double clamp = 50e-6) noexcept
    {
        target_ = target;
        scale_ = scale > 1.0 ? scale : 1.0;
        kp_ = kp;
        clamp_ = clamp;
        m_ = 0.0;
        primed_ = false;
    }
    void setTarget(double target) noexcept { target_ = target; }
    double target() const noexcept { return target_; }
    // More fill than target = the device should consume faster: positive trim.
    double update(double fill) noexcept
    {
        const double e = fill - target_;
        m_ = primed_ ? m_ + (e - m_) * (1.0 / 32.0) : e;
        primed_ = true;
        const double u = kp_ * m_ / scale_;
        return u > clamp_ ? clamp_ : (u < -clamp_ ? -clamp_ : u);
    }

private:
    double target_ = 0.0, scale_ = 256.0, kp_ = 2e-4, clamp_ = 50e-6, m_ = 0.0;
    bool primed_ = false;
};
} // namespace audio::bridge
