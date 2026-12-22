// Fork (0.10.0, design §6.2 / §6.2a / §6.6): a MIDI slot's audio return — the external synth comes back on LINE IN,
// runs through the slot's own FX1 / FX2 (+ its LFO) on a dedicated return lane, then into its OUTPUT TRACK's strip
// before the track's own inserts (track FX → fader → out). At most 2 returns; slots naming the same input and track
// share one (the lowest slot's FX); the same input on two tracks: the lowest slot's track only, the others clash.
#include "VoiceHarness.h"

#include "engine/Engine.h"
#include "engine/bridge/EngineBridge.h"
#include "engine/sources/ReturnLanes.h"
#include "engine/voice/PoolSettings.h"

#include <catch_amalgamated.hpp>

#include <array>
#include <cmath>
#include <memory>
#include <string_view>
#include <vector>

namespace
{
using engine::sources::planReturns;
using engine::sources::ReturnPlans;
using engine::voice::PoolSettings;

constexpr std::uint8_t kOff = 0, kStereo = 1, kLeft = 2, kRight = 3; // model::AudioReturn

int typeOf(const ::fx::FxProcessor& p, std::string_view id)
{
    for (int t = 0; t < p.typeCount(); ++t)
        if (p.descriptor(t)->id == id)
            return t;
    return -1;
}

PoolSettings midiSlot(std::uint8_t audioIn, int track)
{
    PoolSettings s;
    s.midi.on = true;
    s.midi.audioIn = audioIn;
    s.outputTrack = track;
    return s;
}

// One engine with a LINE IN signal (L and R different), run block by block; per track the sum of squares of each side
// over the blocks measured.
struct Rig
{
    std::unique_ptr<engine::Engine> e = std::make_unique<engine::Engine>();
    std::unique_ptr<engine::bridge::EngineBridge> b;
    std::vector<std::vector<float>> outBufs;
    std::vector<float*> out;
    std::array<std::vector<float>, 2> in;
    std::array<const float*, engine::Engine::kInputs> inPtr {};
    std::int64_t frame = 0;
    std::array<double, engine::kTracks> energyL {}, energyR {};
    std::array<double, engine::kTracks> crossLR {};          // Σ l·r (left only on both sides: l == r)
    std::array<float, engine::kTracks> peak {};
    bool inputOn = true;

    explicit Rig(::fx::Instances instances = ::fx::Instances::AllTypes)
    {
        engine::EngineConfig cfg;
        cfg.fxInstances = instances;
        e->prepare(cfg);
        b = std::make_unique<engine::bridge::EngineBridge>(*e);
        outBufs.assign(engine::Engine::kOutputs, std::vector<float>(engine::kBlockFrames));
        for (auto& o : outBufs)
            out.push_back(o.data());
        for (auto& c : in)
            c.assign(engine::kBlockFrames, 0.0f);
    }
    bool install(int slot, const PoolSettings& s)
    {
        return b->install(engine::bridge::InstallKind::PoolSettings, 0, static_cast<std::uint8_t>(slot),
                          std::make_unique<PoolSettings>(s));
    }
    void clearMeasure()
    {
        energyL = {};
        energyR = {};
        crossLR = {};
        peak = {};
    }
    void run(int blocks)
    {
        for (int k = 0; k < blocks; ++k)
        {
            for (int i = 0; i < engine::kBlockFrames; ++i, ++frame)
            {
                const double t = static_cast<double>(frame) / 44100.0;
                in[0][static_cast<std::size_t>(i)] = inputOn ? static_cast<float>(0.25 * std::sin(2.0 * M_PI * 441.0 * t)) : 0.0f;
                in[1][static_cast<std::size_t>(i)] = inputOn ? static_cast<float>(0.5 * std::sin(2.0 * M_PI * 882.0 * t)) : 0.0f;
            }
            inPtr[0] = in[0].data();
            inPtr[1] = in[1].data();
            engine::AudioIO io;
            io.in = inPtr.data();
            io.numIn = 2;
            io.out = out.data();
            io.numOut = engine::Engine::kOutputs;
            io.frames = engine::kBlockFrames;
            e->process(io);
            const auto& bb = e->buffers();
            for (int t = 0; t < engine::kTracks; ++t)
            {
                const bool on = ((bb.activeTracks >> t) & 1u) != 0 && ((e->mixer().stripOutputMask() >> t) & 1u) != 0;
                if (! on)
                    continue;
                const auto& blk = bb.track[static_cast<std::size_t>(t)];
                for (int i = 0; i < engine::kBlockFrames; ++i)
                {
                    const double l = blk.l[i], r = blk.r[i];
                    energyL[static_cast<std::size_t>(t)] += l * l;
                    energyR[static_cast<std::size_t>(t)] += r * r;
                    crossLR[static_cast<std::size_t>(t)] += l * r;
                    peak[static_cast<std::size_t>(t)] =
                        std::max(peak[static_cast<std::size_t>(t)], static_cast<float>(std::max(std::fabs(l), std::fabs(r))));
                }
            }
        }
    }
    double energy(int t) const { return energyL[static_cast<std::size_t>(t)] + energyR[static_cast<std::size_t>(t)]; }
    double othersEnergy(int except) const
    {
        double sum = 0.0;
        for (int t = 0; t < engine::kTracks; ++t)
            if (t != except)
                sum += energy(t);
        return sum;
    }
};
} // namespace

// ---- the plan (pure; the app reads the same function for the UI's clash / shared notes) ----

TEST_CASE("return plan: MIDI slots with an AUDIO IN become returns; the lowest slot owns a shared one",
          "[return][plan]")
{
    std::array<PoolSettings, 128> pool {};
    SECTION("no MIDI slot, or AUDIO IN OFF: no return")
    {
        pool[3] = midiSlot(kOff, 4);
        pool[5].outputTrack = 2; // a sample slot
        const ReturnPlans p = planReturns(pool.data(), 128);
        CHECK(p.lane[0].input == -1);
        CHECK(p.lane[1].input == -1);
        CHECK_FALSE(p.live());
    }
    SECTION("STEREO on track 5")
    {
        pool[7] = midiSlot(kStereo, 5);
        const ReturnPlans p = planReturns(pool.data(), 128);
        CHECK(p.lane[0].input == 0);
        CHECK(p.lane[0].track == 5);
        CHECK(p.lane[0].owner == 7);
        CHECK(p.lane[1].input == -1);
        CHECK(p.live());
    }
    SECTION("two slots on the same input and track share one return (the lowest owns it)")
    {
        pool[9] = midiSlot(kStereo, 2);
        pool[4] = midiSlot(kStereo, 2);
        const ReturnPlans p = planReturns(pool.data(), 128);
        CHECK(p.lane[0].owner == 4);
        CHECK(p.lane[1].input == -1);
        CHECK(p.shares(9));
        CHECK_FALSE(p.shares(4));
        CHECK_FALSE(p.clashes(9));
    }
    SECTION("the same input on two tracks: the lowest slot's track, the other clashes")
    {
        pool[2] = midiSlot(kLeft, 3);
        pool[1] = midiSlot(kLeft, 8);
        const ReturnPlans p = planReturns(pool.data(), 128);
        CHECK(p.lane[0].track == 8);
        CHECK(p.lane[0].owner == 1);
        CHECK(p.lane[1].input == -1);
        CHECK(p.clashes(2));
        CHECK_FALSE(p.clashes(1));
    }
    SECTION("L and R on two tracks: two returns; STEREO overlapping either side clashes")
    {
        pool[0] = midiSlot(kLeft, 3);
        pool[1] = midiSlot(kRight, 4);
        pool[2] = midiSlot(kStereo, 3);
        const ReturnPlans p = planReturns(pool.data(), 128);
        CHECK(p.lane[0].input == 1);
        CHECK(p.lane[1].input == 2);
        CHECK(p.lane[1].track == 4);
        CHECK(p.clashes(2));
    }
    SECTION("a null pointer list entry is no slot")
    {
        std::array<const PoolSettings*, 128> ptrs {};
        pool[6] = midiSlot(kRight, 1);
        ptrs[6] = &pool[6];
        const ReturnPlans p = planReturns(ptrs.data(), 128);
        CHECK(p.lane[0].owner == 6);
        CHECK(p.lane[0].input == 2);
    }
}

// ---- the engine ----

TEST_CASE("return: a STEREO return reaches its OUTPUT TRACK only, L and R kept", "[return][engine]")
{
    Rig r;
    REQUIRE(r.install(3, midiSlot(kStereo, 5)));
    r.run(8);
    r.clearMeasure();
    r.run(16);
    CHECK(r.energy(5) > 1.0);
    CHECK(r.othersEnergy(5) == 0.0);
    // The input's R is twice its L (energy × 4); the centred strip keeps the ratio.
    CHECK(r.energyR[5] / r.energyL[5] == Catch::Approx(4.0).epsilon(0.05));
    CHECK(r.e->returns().trackMask() == 1u << 5);
}

TEST_CASE("return: LEFT only is heard on both sides of the channel", "[return][engine]")
{
    Rig r;
    REQUIRE(r.install(0, midiSlot(kLeft, 2)));
    r.run(8);
    r.clearMeasure();
    r.run(16);
    CHECK(r.energy(2) > 0.1);
    CHECK(r.energyL[2] == Catch::Approx(r.energyR[2]).epsilon(1e-4));
    CHECK(r.crossLR[2] == Catch::Approx(r.energyL[2]).epsilon(1e-4)); // l == r: the same signal
}

TEST_CASE("return: two slots sharing a return are not doubled", "[return][engine]")
{
    Rig one, two;
    REQUIRE(one.install(3, midiSlot(kStereo, 6)));
    REQUIRE(two.install(3, midiSlot(kStereo, 6)));
    REQUIRE(two.install(10, midiSlot(kStereo, 6)));
    one.run(8);
    two.run(8);
    one.clearMeasure();
    two.clearMeasure();
    one.run(16);
    two.run(16);
    CHECK(one.energy(6) > 1.0);
    CHECK(two.energy(6) == Catch::Approx(one.energy(6)).epsilon(1e-6));
}

TEST_CASE("return: the same input on two tracks — the lowest slot's track plays, the other clashes",
          "[return][engine]")
{
    Rig r;
    REQUIRE(r.install(8, midiSlot(kStereo, 9)));
    REQUIRE(r.install(5, midiSlot(kStereo, 1)));
    r.run(8);
    r.clearMeasure();
    r.run(16);
    CHECK(r.energy(1) > 1.0);
    CHECK(r.energy(9) == 0.0);
    CHECK(r.e->returns().plan().clashes(8));
    CHECK_FALSE(r.e->returns().plan().clashes(5));
}

TEST_CASE("return: the slot's FX run on the return before the OUTPUT TRACK's own FX", "[return][engine][fx]")
{
    // A: return FX1 = COMPRESSOR, track FX1 = FILTER. B: no return FX, track FX1 = COMPRESSOR, FX2 = FILTER (the same
    // chain). C: the order swapped (return FILTER, track COMPRESSOR): must differ, or the check proves nothing. (The
    // compressor: nonlinear, and deterministic per instance — the distortion's instances differ slightly.)
    Rig a, b, c;
    const int dist = typeOf(a.e->fx().slot(engine::fxbank::insertSlot(4, 0)), "compressor");
    const int filt = typeOf(a.e->fx().slot(engine::fxbank::insertSlot(4, 0)), "filter");
    REQUIRE((dist >= 0 && filt >= 0));
    auto settings = [](int type, float v) {
        engine::fxbank::FxSlotSettings s;
        s.type = static_cast<std::int8_t>(type);
        for (auto& p : s.params)
            p = v;
        return s;
    };
    const auto distS = settings(dist, 0.8f);
    auto filtS = settings(filt, 1.0f); // a resonant low cut-off, fully wet: the compressor sees another level
    filtS.params[0] = 0.15f;
    filtS.params[2] = 0.9f;
    filtS.params[3] = 0.0f;
    auto trackFx = [](engine::Engine& e, int unit, const engine::fxbank::FxSlotSettings& s) {
        e.fx().applySlot(engine::fxbank::insertSlot(4, unit), s); // as the return lane loads its FX
    };
    PoolSettings pa = midiSlot(kStereo, 4);
    pa.fx[0] = distS;
    REQUIRE(a.install(0, pa));
    trackFx(*a.e, 0, filtS);
    REQUIRE(b.install(0, midiSlot(kStereo, 4)));
    trackFx(*b.e, 0, distS);
    trackFx(*b.e, 1, filtS);
    PoolSettings pc = midiSlot(kStereo, 4);
    pc.fx[0] = filtS;
    REQUIRE(c.install(0, pc));
    trackFx(*c.e, 0, distS);
    // ≈ 0.75 s: the filter's start differs by its parameter smoothing (the lane loads in the first block); the
    // compressor's slow release carries that difference for a while.
    a.run(512);
    b.run(512);
    c.run(512);
    const auto& ta = a.e->buffers().track[4];
    const auto& tb = b.e->buffers().track[4];
    const auto& tc = c.e->buffers().track[4];
    float diffAB = 0.0f, diffAC = 0.0f, level = 0.0f;
    for (int i = 0; i < engine::kBlockFrames; ++i)
    {
        diffAB = std::max(diffAB, std::fabs(ta.l[i] - tb.l[i]));
        diffAC = std::max(diffAC, std::fabs(ta.l[i] - tc.l[i]));
        level = std::max(level, std::fabs(ta.l[i]));
    }
    CHECK(level > 0.01f);
    CHECK(diffAB < 1e-4f * level);
    CHECK(diffAC > 0.05f * level);
    CHECK(a.e->returns().fx().slot(engine::fxbank::insertSlot(0, 0)).pending() == dist);
}

TEST_CASE("return: a sample instrument's FX lane on the OUTPUT TRACK leaves the return alone", "[return][engine][fx]")
{
    voicetest::TestBuffer silent(std::vector<float>(44100, 0.0f));
    Rig a, ref;
    const int dist = typeOf(a.e->instrumentFx().slot(engine::fxbank::insertSlot(7, 0)), "distortion");
    REQUIRE(dist >= 0);
    REQUIRE(a.install(2, midiSlot(kStereo, 7)));
    REQUIRE(ref.install(2, midiSlot(kStereo, 7)));
    PoolSettings sample; // slot 1: a (silent) sample with FX1 = DISTORTION, played on track 7
    sample.fx[0].type = static_cast<std::int8_t>(dist);
    for (auto& p : sample.fx[0].params)
        p = 0.9f;
    REQUIRE(a.b->installPoolSample(1, silent.get()));
    REQUIRE(a.install(1, sample));
    a.run(2);
    engine::notes::LiveNote n;
    n.track = 7;
    n.velocity = 100;
    n.key = 60;
    n.instrument = 1;
    REQUIRE(a.b->postNote(n));
    ref.run(2);
    a.run(16);
    ref.run(16);
    REQUIRE(a.e->instrumentFxOwner(7) == 1);
    const auto& ta = a.e->buffers().track[7];
    const auto& tr = ref.e->buffers().track[7];
    float diff = 0.0f;
    for (int i = 0; i < engine::kBlockFrames; ++i)
        diff = std::max(diff, std::fabs(ta.l[i] - tr.l[i]));
    CHECK(diff < 1e-6f);
}

TEST_CASE("return: muting the OUTPUT TRACK mutes the return", "[return][engine]")
{
    Rig r;
    REQUIRE(r.install(0, midiSlot(kStereo, 3)));
    r.run(8);
    engine::mix::StripParams p = r.e->mixer().strip(0, 3);
    p.mute = true;
    r.e->mixer().setStrip(0, 3, p, 0);
    r.run(8); // the mute ramp
    r.clearMeasure();
    r.run(8);
    CHECK(r.energy(3) == 0.0);
    CHECK(r.othersEnergy(3) == 0.0);
}

TEST_CASE("return: removing the MIDI slot fades the return out (no click), then the lane costs nothing",
          "[return][engine]")
{
    Rig r;
    r.inputOn = true;
    REQUIRE(r.install(0, midiSlot(kStereo, 3)));
    r.run(8);
    r.clearMeasure();
    r.run(4);
    const double fullBlock = r.energy(3) / 4.0;
    REQUIRE(fullBlock > 0.1);
    REQUIRE(r.install(0, PoolSettings {})); // no longer a MIDI slot
    r.clearMeasure();
    r.run(1); // the drain applies the settings, then the 2 ms fade (88 frames) starts
    const double first = r.energy(3);
    r.clearMeasure();
    r.run(1);
    const double second = r.energy(3);
    // A fade, not a cut: the first block keeps part of the level (mean gain² ≈ 0.5), the second the last 24 frames.
    CHECK(first > 0.2 * fullBlock);
    CHECK(first < 0.8 * fullBlock);
    CHECK(second > 0.0);
    CHECK(second < 0.1 * fullBlock);
    r.run(4);
    r.clearMeasure();
    r.run(4);
    CHECK(r.energy(3) == 0.0);
    CHECK(r.e->returns().trackMask() == 0u);
    CHECK((r.e->buffers().activeTracks & (1u << 3)) == 0u);
}

TEST_CASE("return: moving the return to another track fades out on the old one, then plays on the new",
          "[return][engine]")
{
    Rig r;
    REQUIRE(r.install(0, midiSlot(kStereo, 3)));
    r.run(8);
    REQUIRE(r.install(0, midiSlot(kStereo, 11)));
    r.run(8);
    r.clearMeasure();
    r.run(8);
    CHECK(r.energy(3) == 0.0);
    CHECK(r.energy(11) > 0.5);
    CHECK(r.e->returns().trackMask() == 1u << 11);
}

TEST_CASE("return: the owner's LFO moves the return lane's FX, not the track's", "[return][engine][lfo]")
{
    Rig r;
    const int dist = typeOf(r.e->fx().slot(0), "distortion");
    REQUIRE(dist >= 0);
    PoolSettings s = midiSlot(kStereo, 4);
    s.fx[0].type = static_cast<std::int8_t>(dist);
    s.lfo.destination = params::ParamId::Fx1P1;
    s.lfo.depth = 127;
    s.lfo.mode = model::LfoTriggerMode::Free;
    REQUIRE(r.install(0, s));
    r.run(64);
    float moved = 0.0f;
    for (int k = 0; k < core::kKnobs; ++k)
        moved = std::max(moved, std::fabs(r.e->returns().fx().modulation(engine::fxbank::insertSlot(0, 0), k)));
    CHECK(moved > 0.0f);
    CHECK(r.e->fx().modulation(engine::fxbank::insertSlot(4, 0), 0) == 0.0f);
    CHECK(r.e->instrumentFx().modulation(engine::fxbank::insertSlot(4, 0), 0) == 0.0f);
}

TEST_CASE("return: the input monitor also passing LINE IN raises the feed's warning flag", "[return][engine]")
{
    Rig r;
    r.run(2);
    CHECK_FALSE(r.e->uiFeed().returnMonitored);
    r.e->outputs().input().setOn(true);
    r.run(2);
    CHECK_FALSE(r.e->uiFeed().returnMonitored); // no return live
    REQUIRE(r.install(0, midiSlot(kStereo, 3)));
    r.run(2);
    CHECK(r.e->uiFeed().returnMonitored);
    r.e->outputs().input().setOn(false);
    r.run(4);
    CHECK_FALSE(r.e->uiFeed().returnMonitored);
}

TEST_CASE("return: on demand (the SP-16), a return lane gets its effect's instance through the bridge",
          "[return][engine][fx][d7]")
{
    Rig r(::fx::Instances::OnDemand);
    const int dist = typeOf(r.e->returns().fx().slot(engine::fxbank::insertSlot(0, 0)), "distortion");
    REQUIRE(dist >= 0);
    PoolSettings s = midiSlot(kStereo, 4);
    s.fx[0].type = static_cast<std::int8_t>(dist);
    REQUIRE(r.install(0, s));
    r.run(2);
    CHECK(r.e->returns().fx().slot(engine::fxbank::insertSlot(0, 0)).missing() == dist);
    CHECK(r.b->serviceFx() >= 1);
    r.run(2);
    CHECK(r.e->returns().fx().slot(engine::fxbank::insertSlot(0, 0)).hasInstance(dist));
    CHECK(r.e->returns().fx().slot(engine::fxbank::insertSlot(0, 0)).missing() == -1);
}

TEST_CASE("return: no MIDI slot with an input — no lane, no track kept alive", "[return][engine]")
{
    Rig r;
    PoolSettings s = midiSlot(kOff, 3);
    REQUIRE(r.install(0, s));
    r.run(4);
    CHECK(r.e->returns().trackMask() == 0u);
    CHECK(r.e->buffers().activeTracks == 0u);
    CHECK_FALSE(r.e->returns().plan().live());
}
