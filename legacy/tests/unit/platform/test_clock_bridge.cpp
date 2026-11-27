// platform/common/audio/ClockBridge.h: the HYBRID mode's drift-tracking resampler between the codec's clock and a USB
// interface's (plan §3.3). Simulated clocks: the USB side delivers its frames in 1 ms packets at ±300 ppm.
#include "platform/common/audio/ClockBridge.h"

#include <catch2/catch_approx.hpp>
#include <catch2/catch_test_macros.hpp>

#include <cmath>
#include <vector>

using platform::common::DriftControl;
using platform::common::DriftFifo;

namespace
{
constexpr double kPi = 3.14159265358979323846;

struct Run
{
    int dry = 0;                // codec periods that could not be filled after the lock
    double minFill = 1e9, maxFill = -1e9;
    double ppm = 0.0;           // the loop's estimate of the other clock at the end
    double meanPpm = 0.0;       // the mean correction over the last 10 s
    double rms = 0.0;           // of the output sine over the last second
    double maxJump = 0.0;       // largest sample-to-sample step of the output (a click shows up here)
};

// `ppm` = how much faster the USB clock runs than the codec's; `seconds` of simulated time.
Run simulate(double ppm, double seconds, int period = 256)
{
    const double fs = 44100.0, usbRate = fs * (1.0 + ppm * 1e-6), freq = 997.0;
    DriftFifo fifo;
    fifo.prepare(1, 8 * period);
    DriftControl control;
    control.reset(1.0);
    const double target = 1.5 * period;
    std::vector<float> packet(64), out(static_cast<std::size_t>(period));
    float* outs[1] = {out.data()};
    double usbClock = 0.0; // USB frames due so far
    long long usbSent = 0;
    Run r;
    const long periods = static_cast<long>(seconds * fs / period);
    double sum = 0.0, prev = 0.0, stepSum = 0.0;
    long sumN = 0, stepN = 0;
    bool primed = false;
    for (long p = 0; p < periods; ++p)
    {
        // The USB side's frames of this codec period, in 1 ms packets (44 or 45 frames).
        usbClock += period * usbRate / fs;
        while (usbSent + 44 <= static_cast<long long>(usbClock))
        {
            const int n = static_cast<int>(std::min<long long>(45, static_cast<long long>(usbClock) - usbSent));
            for (int i = 0; i < n; ++i)
                packet[static_cast<std::size_t>(i)] =
                    static_cast<float>(std::sin(2.0 * kPi * freq * static_cast<double>(usbSent + i) / usbRate));
            const float* in[1] = {packet.data()};
            fifo.push(in, n);
            usbSent += n;
        }
        if (! primed) // wait for the target before the first read (like the device's start)
        {
            if (fifo.fill() < target)
                continue;
            primed = true;
        }
        const double step = control.update(fifo.fill(), target, period);
        if (p >= periods - static_cast<long>(10.0 * fs / period))
        {
            stepSum += step;
            ++stepN;
        }
        const bool full = fifo.pull(outs, period, step);
        const bool locked = p * period > 5 * fs; // after 5 s
        if (locked)
        {
            r.dry += full ? 0 : 1;
            r.minFill = std::min(r.minFill, fifo.fill());
            r.maxFill = std::max(r.maxFill, fifo.fill());
            for (int i = 0; i < period; ++i)
            {
                const double v = static_cast<double>(out[static_cast<std::size_t>(i)]);
                r.maxJump = std::max(r.maxJump, std::fabs(v - prev));
                prev = v;
            }
        }
        else
            prev = static_cast<double>(out[static_cast<std::size_t>(period - 1)]);
        if (p >= periods - static_cast<long>(fs / period))
            for (int i = 0; i < period; ++i, ++sumN)
                sum += static_cast<double>(out[static_cast<std::size_t>(i)] * out[static_cast<std::size_t>(i)]);
    }
    r.ppm = control.ppm();
    r.meanPpm = (stepSum / static_cast<double>(std::max(1L, stepN)) - 1.0) * 1e6;
    r.rms = std::sqrt(sum / static_cast<double>(std::max(1L, sumN)));
    return r;
}
} // namespace

TEST_CASE("clock.bridge: a FIFO read at step 1 returns its input (one frame of Hermite latency aside)", "[platform][hybrid]")
{
    DriftFifo f;
    f.prepare(2, 64);
    float a[16], b[16];
    for (int i = 0; i < 16; ++i)
    {
        a[i] = static_cast<float>(i);
        b[i] = -static_cast<float>(i);
    }
    const float* in[2] = {a, b};
    f.push(in, 16);
    CHECK(f.fill() == 16.0);
    CHECK(f.pullable(1.0) == 14);
    float x[8], y[8];
    float* out[2] = {x, y};
    REQUIRE(f.pull(out, 8, 1.0));
    for (int i = 0; i < 8; ++i)
    {
        CHECK(x[i] == Catch::Approx(static_cast<float>(i)));
        CHECK(y[i] == Catch::Approx(-static_cast<float>(i)));
    }
    CHECK(f.fill() == 8.0);
    CHECK_FALSE(f.pull(out, 8, 1.0)); // 8 left, 6 usable: the rest is silence
    CHECK(x[7] == 0.0f);
    // Overflow: what does not fit is dropped and counted.
    f.reset();
    float big[100] {};
    const float* bigIn[2] = {big, big};
    f.push(bigIn, 100);
    CHECK(f.fill() == 64.0);
    CHECK(f.overflows() == 1);
}

TEST_CASE("clock.bridge: a linear ramp at step 0.5 interpolates exactly", "[platform][hybrid]")
{
    DriftFifo f;
    f.prepare(1, 64);
    float a[32];
    for (int i = 0; i < 32; ++i)
        a[i] = 2.0f * static_cast<float>(i);
    const float* in[1] = {a};
    f.push(in, 32);
    float x[20];
    float* out[1] = {x};
    REQUIRE(f.pull(out, 20, 0.5));
    // From the second source frame on (the first has no frame before it), cubic Hermite reproduces a line.
    for (int i = 2; i < 20; ++i)
        CHECK(x[i] == Catch::Approx(static_cast<float>(i)).margin(1e-5));
}

TEST_CASE("clock.bridge: two crystals ±300 ppm apart stay locked for 10 minutes without a drop or a click",
          "[platform][hybrid]")
{
    for (const double ppm : {300.0, -300.0, 0.0})
    {
        INFO("ppm " << ppm);
        const auto r = simulate(ppm, 600.0);
        CHECK(r.dry == 0);
        CHECK(r.minFill > 3.0);              // never close to running dry
        CHECK(r.maxFill < 8 * 256 - 64);     // never close to overflowing
        CHECK(r.ppm == Catch::Approx(ppm).margin(15.0));     // the loop found the other clock
        CHECK(r.meanPpm == Catch::Approx(ppm).margin(5.0));  // and runs at its rate on average
        CHECK(r.rms == Catch::Approx(std::sqrt(0.5)).epsilon(0.01));
        CHECK(r.maxJump < 2.0 * std::sin(kPi * 997.0 / 44100.0) * 1.05); // a 997 Hz sine's own steepest step
    }
}

TEST_CASE("clock.bridge: the loop locks within 5 s at the 2000 ppm limit's edge", "[platform][hybrid]")
{
    const auto r = simulate(1500.0, 20.0);
    CHECK(r.dry == 0);
    CHECK(r.ppm == Catch::Approx(1500.0).margin(40.0));
}
