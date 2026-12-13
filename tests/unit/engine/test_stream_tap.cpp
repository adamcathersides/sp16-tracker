// Fork (NETWORK AUDIO, 0.6.0): the engine's StreamTap — written only while on, one block per engine block with
// consecutive frames, MAIN as the device gets it, a playing track's post-fader output on its channels, silent tracks 0.
#include "dsp/SampleBuffer.h"
#include "engine/Engine.h"
#include "engine/bridge/EngineBridge.h"

#include "deck/base/rt/RealtimeContract.h"

#include <catch_amalgamated.hpp>

#include <algorithm>
#include <array>
#include <cmath>
#include <memory>
#include <vector>

namespace
{
float peak(const std::array<float, engine::kBlockFrames>& x)
{
    float p = 0.0f;
    for (const float v : x)
        p = std::max(p, std::abs(v));
    return p;
}
} // namespace

TEST_CASE("stream tap: MAIN and the tracks' outputs, only while on", "[stream]")
{
    auto e = std::make_unique<engine::Engine>();
    e->prepare(engine::EngineConfig {});
    auto b = std::make_unique<engine::bridge::EngineBridge>(*e);
    auto* buf = dsp::allocateSampleBuffer(44100, 2, 44100.0);
    for (int c = 0; c < 2; ++c)
    {
        float* x = dsp::writableChannel(buf, c);
        for (int i = 0; i < 44100; ++i)
            x[i] = 0.5f * std::sin(0.031f * static_cast<float>(i));
    }
    const auto scope = core::Scope::ofTrack(core::SceneIndex {0}, core::TrackIndex {2});
    b->installSample(0, 2, buf);
    b->setParam(params::ParamId::PlaybackLoop, scope, 1.0f);
    std::vector<std::vector<float>> bufs(engine::Engine::kOutputs, std::vector<float>(engine::kBlockFrames));
    std::array<float*, engine::Engine::kOutputs> out {};
    for (int c = 0; c < engine::Engine::kOutputs; ++c)
        out[static_cast<std::size_t>(c)] = bufs[static_cast<std::size_t>(c)].data();
    const auto run = [&](int blocks) {
        for (int k = 0; k < blocks; ++k)
        {
            engine::AudioIO io;
            io.out = out.data();
            io.numOut = engine::Engine::kOutputs;
            io.frames = engine::kBlockFrames;
            base::rt::ScopedRealtimeThread rt;
            e->process(io);
        }
    };
    auto& tap = e->streamTap();
    run(4);
    CHECK(tap.front() == nullptr); // off: nothing written
    engine::notes::LiveNote n;
    n.pad = 2;
    n.track = 2;
    n.velocity = 127;
    b->postNote(n);
    run(40);

    tap.setOn(true, true);
    run(8);
    std::int64_t last = -1;
    int blocks = 0;
    float main = 0.0f, track2 = 0.0f, others = 0.0f;
    while (const auto* s = tap.front())
    {
        if (last >= 0)
            CHECK(s->frame == last + engine::kBlockFrames);
        last = s->frame;
        CHECK(s->tracks);
        main = std::max(main, peak(s->ch[0]));
        track2 = std::max(track2, peak(s->ch[2 + 2 * 2]));
        others = std::max({others, peak(s->ch[2 + 2 * 0]), peak(s->ch[2 + 2 * 15 + 1])});
        if (blocks == 7) // the last block: MAIN as the device got it (here no pot / trim: the master bus as is)
            CHECK(s->ch[0][5] == bufs[0][5]);
        ++blocks;
        tap.pop();
    }
    CHECK(blocks == 8);
    CHECK(main > 0.01f);
    CHECK(track2 > 0.01f);
    CHECK(others == 0.0f);

    tap.setOn(true, false); // MAIN only: the track channels are not written
    run(1);
    REQUIRE(tap.front() != nullptr);
    CHECK_FALSE(tap.front()->tracks);
    tap.pop();
    tap.setOn(false, false);
    run(4);
    CHECK(tap.front() == nullptr);
    b.reset();
    e.reset();
    dsp::freeSampleBuffer(buf);
}
