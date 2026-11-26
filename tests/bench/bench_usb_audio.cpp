// External USB audio interface benchmarks (Cortex-A9 performance budget; plan docs/plans/external-audio-interface.md
// §3.3, §11). Host numbers are ns at 1 GHz (harness convention).
//   bench_clock_bridge       HYBRID's resampling of one 256-frame codec period for a Scarlett 8i6-sized interface:
//                            10 inputs pulled out of the capture FIFO + 4 output pairs pushed and pulled (the PI loop
//                            included). Budget: 3 % of one A9 core = 3 % of 5.8 ms = 174 000 cycles per period.
//   bench_input_stage_usb    the input stage on 2 LINE IN + 10 USB channels per 64-frame block, the soft limiter on
//                            and every channel above its knee (the worst case: every channel copied and shaped).
//                            Budget: half of bench_sampling's per-block budget (2 500, which covers one stereo pair
//                            limited plus the sampler) per stereo pair × 6 pairs = 7 500.
#include "tests/bench/harness/Bench.h"

#include "core/audio/InputChannels.h"
#include "engine/sampling/InputStage.h"
#include "engine/stages/BlockBuffers.h"
#include "platform/common/audio/ClockBridge.h"

#include <array>
#include <cmath>
#include <memory>
#include <vector>

namespace
{
constexpr int kPeriod = 256, kInputs = 10, kOutputs = 8;

struct BridgeRig
{
    platform::common::DriftFifo capture, playback;
    platform::common::DriftControl control;
    std::vector<std::vector<float>> in, out, ports, usb;
    std::vector<float*> inPtrs, outPtrs, usbPtrs;
    std::vector<const float*> inConst, portConst;

    BridgeRig()
    {
        capture.prepare(kInputs, 8 * kPeriod + 16);
        playback.prepare(kOutputs, 8 * kPeriod + 16);
        control.reset(1.0);
        const auto planes = [](int n, int frames, std::vector<std::vector<float>>& v) {
            v.assign(static_cast<std::size_t>(n), std::vector<float>(static_cast<std::size_t>(frames)));
            for (int c = 0; c < n; ++c)
                for (int i = 0; i < frames; ++i)
                    v[static_cast<std::size_t>(c)][static_cast<std::size_t>(i)] =
                        0.5f * std::sin(0.01f * static_cast<float>(i + 7 * c));
        };
        planes(kInputs, kPeriod + 1, in);
        planes(kInputs, kPeriod, out);
        planes(kOutputs, kPeriod, ports);
        planes(kOutputs, kPeriod + 8, usb);
        for (auto& v : in)
            inConst.push_back(v.data());
        for (auto& v : out)
            outPtrs.push_back(v.data());
        for (auto& v : ports)
            portConst.push_back(v.data());
        for (auto& v : usb)
            usbPtrs.push_back(v.data());
        capture.push(inConst.data(), kPeriod + 128); // primed at its target
    }

    void period() noexcept
    {
        capture.push(inConst.data(), kPeriod);                       // what the interface delivered
        const double step = control.update(capture.fill(), 1.5 * kPeriod, kPeriod);
        if (! capture.pull(outPtrs.data(), kPeriod, step))           // → the engine's inputs 4 …
            capture.reset();
        playback.push(portConst.data(), kPeriod);                    // the mirrored ports
        if (! playback.pull(usbPtrs.data(), kPeriod, 1.0 / step))    // → the interface's outputs
            playback.reset();
    }
};

struct StageRig
{
    engine::sampling::InputStage stage;
    engine::stages::BlockBuffers b {};
    std::array<std::array<float, engine::kBlockFrames>, core::audio::kMaxInputs> raw {};

    StageRig()
    {
        stage.setLimiter(true);
        for (auto& ch : raw)
            for (int i = 0; i < engine::kBlockFrames; ++i)
                ch[static_cast<std::size_t>(i)] = (i % 2 ? 0.95f : -0.95f); // above the −3 dBFS knee
    }
    void block() noexcept
    {
        b.inputs.fill(nullptr);
        b.inputs[core::audio::kInLineL] = raw[0].data();
        b.inputs[core::audio::kInLineR] = raw[1].data();
        for (int c = 0; c < kInputs; ++c)
            b.inputs[static_cast<std::size_t>(core::audio::kInUsbFirst + c)] =
                raw[static_cast<std::size_t>(core::audio::kInUsbFirst + c)].data();
        stage.process(b);
    }
};
} // namespace

BENCH(bench_clock_bridge, 174000)
{
    auto rig = std::make_unique<BridgeRig>();
    for (int i = 0; i < 64; ++i)
        rig->period();
    state.run(
        [&]
        {
            rig->period();
            bench::doNotOptimize(rig->out[3][17]);
        });
}

BENCH(bench_input_stage_usb, 7500)
{
    auto rig = std::make_unique<StageRig>();
    state.run(
        [&]
        {
            rig->block();
            bench::doNotOptimize(rig->b.inputs[5]);
        });
}
