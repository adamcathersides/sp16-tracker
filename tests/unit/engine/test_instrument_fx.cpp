// Fork (DESIGN-v2 §2b): instrument FX — the FX1 / FX2 of the instrument a track plays run in that track's lane of the
// instrument FX bank, before the track's own inserts (the mixer channel's). A note start with another instrument
// loads its FX; the same instrument keeps them (and their tails); an edit of its FX reaches the lanes that hold it.
#include "VoiceHarness.h"

#include "engine/Engine.h"
#include "engine/bridge/EngineBridge.h"
#include "engine/notes/NoteRouter.h"
#include "engine/voice/PoolSettings.h"

#include <catch_amalgamated.hpp>

#include <algorithm>
#include <cmath>
#include <memory>
#include <string_view>
#include <vector>

namespace
{
int typeOf(const ::fx::FxProcessor& p, std::string_view id)
{
    for (int t = 0; t < p.typeCount(); ++t)
        if (p.descriptor(t)->id == id)
            return t;
    return -1;
}

void run(engine::Engine& e, int blocks)
{
    std::vector<std::vector<float>> bufs(engine::Engine::kOutputs, std::vector<float>(engine::kBlockFrames));
    std::vector<float*> out;
    for (auto& b : bufs)
        out.push_back(b.data());
    for (int k = 0; k < blocks; ++k)
    {
        engine::AudioIO io;
        io.out = out.data();
        io.numOut = engine::Engine::kOutputs;
        io.frames = engine::kBlockFrames;
        e.process(io);
    }
}

engine::notes::LiveNote note(int track, int instrument, int velocity = 100)
{
    engine::notes::LiveNote n;
    n.track = static_cast<std::uint8_t>(track);
    n.velocity = static_cast<std::uint8_t>(velocity);
    n.key = 60;
    n.instrument = static_cast<std::int16_t>(instrument);
    return n;
}
} // namespace

TEST_CASE("engine: a note loads its instrument's FX into its track's lane; the track's own sound empties it",
          "[engine][fx][tracker]")
{
    voicetest::TestBuffer buf(voicetest::sine(44100, 220.0, voicetest::kRate, 0.5f));
    auto e = std::make_unique<engine::Engine>();
    e->prepare(engine::EngineConfig {});
    engine::bridge::EngineBridge b(*e);
    const int lane0 = engine::fxbank::insertSlot(2, 0), lane1 = engine::fxbank::insertSlot(2, 1);
    const int dist = typeOf(e->instrumentFx().slot(lane0), "distortion");
    const int chorus = typeOf(e->instrumentFx().slot(lane0), "chorus");
    REQUIRE((dist >= 0 && chorus >= 0));

    engine::voice::PoolSettings ps;
    ps.fx[0].type = static_cast<std::int8_t>(dist); // FX1 = DISTORTION, FX2 Off
    REQUIRE(b.installPoolSample(0, buf.get()));
    REQUIRE(b.install(engine::bridge::InstallKind::PoolSettings, 0, 0, std::make_unique<engine::voice::PoolSettings>(ps)));
    run(*e, 2);
    CHECK(e->instrumentFxOwner(2) == -1);
    CHECK(e->instrumentFx().slot(lane0).pending() == -1);

    REQUIRE(b.postNote(note(2, 0)));
    run(*e, 2);
    CHECK(e->instrumentFxOwner(2) == 0);
    CHECK(e->instrumentFx().slot(lane0).pending() == dist);
    CHECK(e->instrumentFx().slot(lane1).pending() == -1);
    CHECK(e->instrumentFxOwner(3) == -1); // other tracks untouched
    CHECK(e->fx().slot(lane0).pending() == -1); // the track's own FX1 (the channel's) stays as it was

    // An edit of the instrument's FX reaches the lane that holds it.
    ps.fx[1].type = static_cast<std::int8_t>(chorus);
    REQUIRE(b.install(engine::bridge::InstallKind::PoolSettings, 0, 0, std::make_unique<engine::voice::PoolSettings>(ps)));
    run(*e, 2);
    CHECK(e->instrumentFx().slot(lane1).pending() == chorus);

    // A note of the track's own sound (no instrument): the lane goes Off.
    REQUIRE(b.postNote(note(2, 0, 0))); // release first
    REQUIRE(b.installSample(0, 2, buf.get()));
    REQUIRE(b.postNote(note(2, -1)));
    run(*e, 2);
    CHECK(e->instrumentFxOwner(2) == -1);
    CHECK(e->instrumentFx().slot(lane0).pending() == -1);
}

TEST_CASE("engine: on demand (the SP-16), an instrument lane gets its effect's instance through the bridge",
          "[engine][fx][tracker][d7]")
{
    voicetest::TestBuffer buf(voicetest::sine(44100, 220.0, voicetest::kRate, 0.5f));
    auto e = std::make_unique<engine::Engine>();
    engine::EngineConfig cfg;
    cfg.fxInstances = ::fx::Instances::OnDemand;
    e->prepare(cfg);
    engine::bridge::EngineBridge b(*e);
    const int lane = engine::fxbank::insertSlot(5, 0);
    const int dist = typeOf(e->instrumentFx().slot(lane), "distortion");
    REQUIRE(dist >= 0);
    engine::voice::PoolSettings ps;
    ps.fx[0].type = static_cast<std::int8_t>(dist);
    REQUIRE(b.installPoolSample(1, buf.get()));
    REQUIRE(b.install(engine::bridge::InstallKind::PoolSettings, 0, 1, std::make_unique<engine::voice::PoolSettings>(ps)));
    run(*e, 1);
    REQUIRE(b.postNote(note(5, 1)));
    run(*e, 1);
    CHECK(e->instrumentFxOwner(5) == 1);
    CHECK(e->instrumentFx().slot(lane).missing() == dist); // no instance yet: the note plays dry
    CHECK(b.serviceFx() >= 1);
    run(*e, 2);
    CHECK(e->instrumentFx().slot(lane).hasInstance(dist));
    CHECK(e->instrumentFx().slot(lane).missing() == -1);
}

TEST_CASE("engine: an instrument's LFO runs on the track that plays it; FX1 destinations reach its FX lane",
          "[engine][fx][tracker][lfo]")
{
    voicetest::TestBuffer buf(voicetest::sine(44100, 220.0, voicetest::kRate, 0.5f));
    auto e = std::make_unique<engine::Engine>();
    e->prepare(engine::EngineConfig {});
    engine::bridge::EngineBridge b(*e);
    const int lane = engine::fxbank::insertSlot(4, 0);
    const int dist = typeOf(e->instrumentFx().slot(lane), "distortion");
    REQUIRE(dist >= 0);
    engine::voice::PoolSettings ps;
    ps.fx[0].type = static_cast<std::int8_t>(dist);
    ps.lfo.destination = params::ParamId::Fx1P1; // FX1's first knob: the instrument's FX1
    ps.lfo.depth = 127;
    ps.lfo.mode = model::LfoTriggerMode::Free;
    REQUIRE(b.installPoolSample(2, buf.get()));
    REQUIRE(b.install(engine::bridge::InstallKind::PoolSettings, 0, 2, std::make_unique<engine::voice::PoolSettings>(ps)));
    run(*e, 1);
    REQUIRE(b.postNote(note(4, 2)));
    run(*e, 64); // ~93 ms: the LFO has moved
    CHECK(e->lfos().appliedDestination(4) == params::ParamId::Fx1P1);
    CHECK(e->lfos().appliedToInstrument(4));
    float moved = 0.0f;
    for (int k = 0; k < core::kKnobs; ++k)
        moved = std::max(moved, std::fabs(e->instrumentFx().modulation(lane, k)));
    CHECK(moved > 0.0f);                                          // the instrument's FX1 moves
    CHECK(e->fx().modulation(engine::fxbank::insertSlot(4, 0), 0) == 0.0f); // the track's own FX1 does not

    // The track's own sound: its (scene's) LFO again, none here — the instrument's goes.
    REQUIRE(b.postNote(note(4, 2, 0)));
    REQUIRE(b.installSample(0, 4, buf.get()));
    REQUIRE(b.postNote(note(4, -1)));
    run(*e, 4);
    CHECK_FALSE(e->lfos().appliedToInstrument(4));
    CHECK(e->lfos().appliedDestination(4) == engine::mod::kNoDest);
}
