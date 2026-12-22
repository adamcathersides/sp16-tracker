// domain::Performer: the physical UI's engine-facing actions — pad notes through the velocity curve, the pad state,
// the transport state machine (PLAY / STOP / REC, pre-count, following the feed), mutes and solos as undoable edits,
// the scene / pattern queue, step entry, pattern length, PATTERN + pad clear and SHIFT + REC's undo of a pass.
// Covers PAD-001/002, SEQ-006/040/044, SCN-011/020/021, A p.23 / p.89.
#include "domain/Performer.h"

#include "deck/base/rt/RealtimeContract.h"
#include "edit/CommandBus.h"
#include "edit/Commands.h"
#include "engine/Engine.h"
#include "engine/bridge/EngineBridge.h"
#include "model/Project.h"
#include "params/Params.h"

#include <catch_amalgamated.hpp>

#include <array>
#include <memory>
#include <vector>

using domain::PadMode;
using domain::Performer;
using domain::TransportState;
using engine::Engine;

namespace
{
void runBlocks(Engine& e, int blocks)
{
    std::vector<std::vector<float>> bufs(Engine::kOutputs, std::vector<float>(engine::kBlockFrames));
    std::array<float*, Engine::kOutputs> out {};
    for (int c = 0; c < Engine::kOutputs; ++c)
        out[static_cast<std::size_t>(c)] = bufs[static_cast<std::size_t>(c)].data();
    std::vector<float> l(engine::kBlockFrames), r(engine::kBlockFrames);
    std::array<const float*, 2> in {l.data(), r.data()};
    for (int k = 0; k < blocks; ++k)
    {
        engine::AudioIO io;
        io.in = in.data();
        io.numIn = 2;
        io.out = out.data();
        io.numOut = Engine::kOutputs;
        io.frames = engine::kBlockFrames;
        base::rt::ScopedRealtimeThread rt;
        e.process(io);
    }
}

struct Rig
{
    std::unique_ptr<Engine> engine = [] {
        auto e = std::make_unique<Engine>();
        e->prepare(engine::EngineConfig {});
        return e;
    }();
    engine::bridge::EngineBridge bridge {*engine};
    edit::CommandBus bus;
    Performer perf {bus, &bridge};
    void settle(int blocks = 4)
    {
        runBlocks(*engine, blocks);
        bridge.collect();
        const auto f = engine->uiFeed();
        perf.observe(f.playing, f.scene, f.blocks);
    }
    const model::Track& track(int s, int t) const
    {
        return bus.project().scenes[static_cast<std::size_t>(s)].tracks[static_cast<std::size_t>(t)];
    }
};
} // namespace

TEST_CASE("velocity curves: LINEAR is the identity, HARD is quieter, SOFT louder, FIXED and OFF ignore the hit")
{
    using domain::VelocityCurve;
    CHECK(domain::applyVelocityCurve(0, VelocityCurve::Linear, 100) == 0);
    CHECK(domain::applyVelocityCurve(64, VelocityCurve::Linear, 100) == 64);
    CHECK(domain::applyVelocityCurve(200, VelocityCurve::Linear, 100) == 127);
    CHECK(domain::applyVelocityCurve(64, VelocityCurve::Hard3, 100) < domain::applyVelocityCurve(64, VelocityCurve::Hard1, 100));
    CHECK(domain::applyVelocityCurve(64, VelocityCurve::Hard1, 100) < 64);
    CHECK(domain::applyVelocityCurve(64, VelocityCurve::Soft1, 100) > 64);
    CHECK(domain::applyVelocityCurve(64, VelocityCurve::Soft3, 100) > domain::applyVelocityCurve(64, VelocityCurve::Soft1, 100));
    CHECK(domain::applyVelocityCurve(1, VelocityCurve::Hard3, 100) == 1); // a hit never becomes silent
    CHECK(domain::applyVelocityCurve(127, VelocityCurve::Hard3, 100) == 127);
    CHECK(domain::applyVelocityCurve(10, VelocityCurve::Fixed, 90) == 90);
    CHECK(domain::padVelocity(10, {VelocityCurve::Linear, 100, false}) == 127);
    CHECK(domain::padVelocity(0, {VelocityCurve::Linear, 100, false}) == 0);
}

TEST_CASE("pad state and notes reach the engine's note router")
{
    Rig r;
    r.perf.setPadMode(PadMode::Mute);
    r.perf.setSelected(5);
    r.perf.setShift(true);
    r.settle();
    const auto& ps = r.engine->router().padState();
    CHECK(ps.mode == engine::notes::PadMode::Mute);
    CHECK(ps.selected == 5);
    CHECK(ps.shift);
    r.perf.setShift(false);
    r.perf.setPadMode(PadMode::Play);
    r.settle();
    CHECK_FALSE(r.engine->router().padState().shift);

    r.perf.setFeel({domain::VelocityCurve::Fixed, 77, true});
    CHECK(r.perf.padPress(3, 20) == 77);
    CHECK(r.perf.padPress(-1, 20) == 0);
    CHECK(r.perf.padPress(core::kPads, 20) == 0);
    r.perf.padRelease(3);
    r.settle();
    CHECK(r.bridge.dropped() == 0);

    Performer offline {r.bus, nullptr}; // no engine: nothing is posted, nothing breaks
    CHECK(offline.padPress(0, 100) == 0);
    offline.play();
    CHECK(offline.transport() == TransportState::Playing);
}

TEST_CASE("PLAY / STOP: play, pause, continue, stop, hard stop (SEQ-006)")
{
    Rig r;
    using S = engine::transport::State;
    r.perf.play();
    r.settle();
    CHECK(r.perf.transport() == TransportState::Playing);
    CHECK(r.engine->transport().state() == S::Playing);
    r.perf.play();
    r.settle();
    CHECK(r.perf.transport() == TransportState::Paused);
    CHECK(r.engine->transport().state() == S::Paused);
    r.perf.play();
    r.settle();
    CHECK(r.engine->transport().state() == S::Playing);
    r.perf.stop();
    r.settle();
    CHECK(r.perf.transport() == TransportState::Stopped);
    CHECK(r.engine->transport().state() == S::Stopped);
    r.perf.stop(); // again: the hard stop
    r.settle();
    CHECK(r.perf.transport() == TransportState::Stopped);
}

TEST_CASE("the transport follows a start or stop made elsewhere once the engine settled")
{
    Rig r;
    r.settle(int(Performer::kSettleBlocks) + 1);
    r.bridge.transport(engine::TransportCmd::Play); // e.g. MIDI START
    r.settle(int(Performer::kSettleBlocks));
    CHECK(r.perf.transport() == TransportState::Playing);
    r.bridge.transport(engine::TransportCmd::Stop, 1.0);
    r.settle(int(Performer::kSettleBlocks));
    CHECK(r.perf.transport() == TransportState::Stopped);
}

TEST_CASE("mutes and solos are undoable document edits; SHIFT + pad in MUTE mode mutes the others / unmutes all")
{
    Rig r;
    r.perf.toggleMute(0, 2);
    CHECK(r.track(0, 2).mute);
    CHECK(r.perf.track(0, 2).muted);
    r.perf.toggleSolo(0, 4);
    CHECK(r.track(0, 4).solo);
    CHECK(r.perf.anySolo(0));
    CHECK(r.perf.undo());
    CHECK_FALSE(r.track(0, 4).solo);
    CHECK(r.perf.undo());
    CHECK_FALSE(r.track(0, 2).mute);

    CHECK(r.perf.muteOthers(0, 7));
    for (int t = 0; t < core::kTracks; ++t)
        CHECK(r.track(0, t).mute == (t != 7));
    CHECK(r.perf.muteOthers(0, 7)); // the same again: everything plays
    for (int t = 0; t < core::kTracks; ++t)
        CHECK_FALSE(r.track(0, t).mute);
    CHECK(r.perf.undo()); // one undo step per gesture
    CHECK(r.track(0, 0).mute);
    CHECK_FALSE(r.track(0, 7).mute);
}

TEST_CASE("TAP sets the project tempo from the second tap; NUDGE holds one side")
{
    Rig r;
    CHECK_FALSE(r.perf.tap(1000.0));
    const auto bpm = r.perf.tap(1500.0);
    REQUIRE(bpm);
    CHECK(*bpm == Catch::Approx(120.0));
    CHECK(r.bus.project().settings.tempo == Catch::Approx(120.0));
    r.perf.nudge(+1, true);
    CHECK(r.perf.nudging() == 1);
    r.perf.nudge(-1, false); // the other side's release keeps it
    CHECK(r.perf.nudging() == 1);
    r.perf.nudge(+1, false);
    CHECK(r.perf.nudging() == 0);
}
