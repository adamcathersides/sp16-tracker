// Fork (TRACKER scopes, Developer 2026-12-12): engine::TrackScopes — each track's output as heard (post-fader), filled
// only while Engine::setScopes(true), silent tracks flat, the fader scales it, and off again = nothing published.
#include "dsp/SampleBuffer.h"
#include "engine/Engine.h"
#include "engine/bridge/EngineBridge.h"

#include "deck/base/rt/RealtimeContract.h"

#include <catch_amalgamated.hpp>

#include <algorithm>
#include <array>
#include <cmath>
#include <cstdlib>
#include <memory>
#include <vector>

namespace
{
int peakOf(const std::array<std::int8_t, engine::TrackScopes::kPoints>& w)
{
    int p = 0;
    for (const auto x : w)
        p = std::max(p, std::abs(static_cast<int>(x)));
    return p;
}
} // namespace

TEST_CASE("track scopes: a playing track's output, the others flat, only while on", "[scope]")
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
    const auto run = [&](double seconds) {
        const int blocks = static_cast<int>(seconds * 44100.0 / engine::kBlockFrames);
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
    run(0.01);
    engine::notes::LiveNote n;
    n.pad = 2;
    n.track = 2;
    n.velocity = 127;
    b->postNote(n);
    run(0.2);
    CHECK(e->trackScopes().serial == 0); // off: nothing published
    CHECK(peakOf(e->trackScopes().wave[2]) == 0);

    e->setScopes(true);
    run(0.1);
    auto s = e->trackScopes();
    CHECK(s.serial > 0);
    const int loud = peakOf(s.wave[2]);
    CHECK(loud > 20);                 // the tone, as heard (envelope and fader applied)
    CHECK(peakOf(s.wave[0]) == 0);    // silent tracks are flat
    CHECK(peakOf(s.wave[15]) == 0);
    // A waveform, not a level: both signs, many zero crossings over the window.
    const auto& w = s.wave[2];
    CHECK(*std::min_element(w.begin(), w.end()) < 0);
    CHECK(*std::max_element(w.begin(), w.end()) > 0);

    b->setParam(params::ParamId::TrackVolume, scope, 0.0f); // the fader down: what is heard goes flat
    run(0.3);
    CHECK(peakOf(e->trackScopes().wave[2]) < loud / 4);

    e->setScopes(false);
    const auto serial = e->trackScopes().serial;
    run(0.1);
    CHECK(e->trackScopes().serial == serial); // off: no more publishing
    b.reset();
    e.reset();
    dsp::freeSampleBuffer(buf);
}
