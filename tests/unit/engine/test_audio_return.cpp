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
                    const double l = static_cast<double>(blk.l[i]), r = static_cast<double>(blk.r[i]);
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

TEST_CASE("return: removing the MIDI slot fades the whole lane out over ~20 ms (FX tail too, no click)",
          "[return][engine]")
{
    // A delay with feedback on the return: its tail keeps sounding after the input is gone; a cut would step.
    Rig r;
    const int delay = typeOf(r.e->returns().fx().slot(0), "delay");
    REQUIRE(delay >= 0);
    PoolSettings s = midiSlot(kStereo, 3);
    s.fx[0].type = static_cast<std::int8_t>(delay);
    for (auto& p : s.fx[0].params)
        p = 0.6f;
    REQUIRE(r.install(0, s));
    std::vector<float> wave;
    auto capture = [&](int blocks) {
        for (int k = 0; k < blocks; ++k)
        {
            r.run(1);
            const bool on = ((r.e->buffers().activeTracks >> 3) & 1u) != 0;
            for (int i = 0; i < engine::kBlockFrames; ++i)
                wave.push_back(on ? r.e->buffers().track[3].r[i] : 0.0f);
        }
    };
    capture(64);
    float steady = 0.0f; // the largest step of the playing return (the signal's own slope)
    for (std::size_t i = 32 * engine::kBlockFrames; i < wave.size(); ++i)
        steady = std::max(steady, std::fabs(wave[i] - wave[i - 1]));
    REQUIRE(steady > 0.01f);
    const std::size_t cut = wave.size();
    REQUIRE(r.install(0, PoolSettings {})); // no longer a MIDI slot
    capture(40);
    float step = 0.0f;
    for (std::size_t i = cut; i < wave.size(); ++i)
        step = std::max(step, std::fabs(wave[i] - wave[i - 1]));
    CHECK(step <= 1.05f * steady); // no click: never a larger step than the signal itself makes
    double mid = 0.0; // ~10 ms in: still fading, not cut
    for (std::size_t i = cut + 7 * engine::kBlockFrames; i < cut + 8 * engine::kBlockFrames; ++i)
        mid += static_cast<double>(wave[i]) * static_cast<double>(wave[i]);
    CHECK(mid > 0.0);
    r.clearMeasure();
    r.run(4);
    CHECK(r.energy(3) == 0.0);
    CHECK(r.e->returns().trackMask() == 0u);
    CHECK((r.e->buffers().activeTracks & (1u << 3)) == 0u);
    CHECK(r.e->returns().fx().slot(engine::fxbank::insertSlot(0, 0)).pending() == -1);
}

TEST_CASE("return: a lane reused for the same FX type starts clean (no stale delay replays)", "[return][engine]")
{
    Rig r;
    const int delay = typeOf(r.e->returns().fx().slot(0), "delay");
    REQUIRE(delay >= 0);
    PoolSettings s = midiSlot(kStereo, 3);
    s.fx[0].type = static_cast<std::int8_t>(delay);
    for (auto& p : s.fx[0].params)
        p = 0.6f;
    REQUIRE(r.install(0, s));
    r.run(64); // the delay line is full of the sine
    REQUIRE(r.install(0, PoolSettings {}));
    r.run(40);
    r.inputOn = false; // silence on LINE IN: whatever comes out now is a stale buffer
    r.run(2);
    REQUIRE(r.install(0, s));
    r.clearMeasure();
    r.run(200);
    CHECK(r.energy(3) == 0.0);
}

TEST_CASE("return: moving the return to another track crossfades (never doubled), then it plays on the new one",
          "[return][engine]")
{
    Rig r;
    REQUIRE(r.install(0, midiSlot(kStereo, 3)));
    r.run(16);
    r.clearMeasure();
    r.run(8);
    const double perBlock = r.energy(3) / 8.0;
    REQUIRE(perBlock > 0.01);
    REQUIRE(r.install(0, midiSlot(kStereo, 11))); // the free lane fades in on 11 while the old one fades out on 3
    double worst = 0.0;
    for (int k = 0; k < 40; ++k)
    {
        r.clearMeasure();
        r.run(1);
        worst = std::max(worst, (r.energy(3) + r.energy(11)) / perBlock);
    }
    CHECK(worst < 1.2); // linear fades: the two halves never add up to a louder return
    r.clearMeasure();
    r.run(8);
    CHECK(r.energy(3) == 0.0);
    CHECK(r.energy(11) > 0.5);
    CHECK(r.e->returns().trackMask() == 1u << 11);
}

TEST_CASE("return: a live return keeps its lane — adding or removing another return never touches it",
          "[return][engine]")
{
    // A: slot 2 = L on track 3 and slot 5 = R on track 4 (both live), then slot 2 goes, then a new lower slot 1
    // brings L back. Ref: slot 5 alone. Track 4 must stay sample for sample the same (its FX state included).
    Rig a, ref;
    const int comp = typeOf(a.e->returns().fx().slot(0), "compressor");
    REQUIRE(comp >= 0);
    PoolSettings five = midiSlot(kRight, 4);
    five.fx[0].type = static_cast<std::int8_t>(comp);
    for (auto& p : five.fx[0].params)
        p = 0.8f;
    REQUIRE(a.install(2, midiSlot(kLeft, 3)));
    REQUIRE(a.install(5, five));
    REQUIRE(ref.install(5, five));
    float worst = 0.0f;
    auto step = [&](int blocks) {
        for (int k = 0; k < blocks; ++k)
        {
            a.run(1);
            ref.run(1);
            for (int i = 0; i < engine::kBlockFrames; ++i)
                worst = std::max(worst, std::fabs(a.e->buffers().track[4].r[i] - ref.e->buffers().track[4].r[i]));
        }
    };
    step(32);
    REQUIRE(a.e->returns().trackMask() == ((1u << 3) | (1u << 4)));
    REQUIRE(a.install(2, PoolSettings {})); // the lower slot goes
    step(48);
    REQUIRE(a.e->returns().trackMask() == 1u << 4);
    REQUIRE(a.install(1, midiSlot(kLeft, 3))); // a new, lower one comes
    step(48);
    CHECK(a.e->returns().trackMask() == ((1u << 3) | (1u << 4)));
    CHECK(worst == 0.0f);
    float level = 0.0f;
    for (int i = 0; i < engine::kBlockFrames; ++i)
        level = std::max(level, std::fabs(ref.e->buffers().track[4].r[i]));
    CHECK(level > 0.01f);
}

TEST_CASE("return: the shared return's owner goes — fade out, the next slot's FX, fade in (no click)",
          "[return][engine]")
{
    Rig r;
    const int comp = typeOf(r.e->returns().fx().slot(0), "compressor");
    const int filt = typeOf(r.e->returns().fx().slot(0), "filter");
    REQUIRE((comp >= 0 && filt >= 0));
    PoolSettings low = midiSlot(kStereo, 6), high = midiSlot(kStereo, 6);
    low.fx[0].type = static_cast<std::int8_t>(comp);
    for (auto& p : low.fx[0].params)
        p = 0.9f; // loud make-up gain
    high.fx[0].type = static_cast<std::int8_t>(filt);
    for (auto& p : high.fx[0].params)
        p = 0.7f;
    REQUIRE(r.install(1, low));
    REQUIRE(r.install(7, high));
    std::vector<float> wave;
    auto capture = [&](int blocks) {
        for (int k = 0; k < blocks; ++k)
        {
            r.run(1);
            for (int i = 0; i < engine::kBlockFrames; ++i)
                wave.push_back(r.e->buffers().track[6].r[i]);
        }
    };
    capture(64);
    float steady = 0.0f;
    for (std::size_t i = 32 * engine::kBlockFrames; i < wave.size(); ++i)
        steady = std::max(steady, std::fabs(wave[i] - wave[i - 1]));
    const std::size_t cut = wave.size();
    REQUIRE(r.install(1, PoolSettings {}));
    capture(64);
    float stepMax = 0.0f;
    for (std::size_t i = cut; i < wave.size(); ++i)
        stepMax = std::max(stepMax, std::fabs(wave[i] - wave[i - 1]));
    CHECK(stepMax <= 1.05f * steady);
    CHECK(r.e->returns().fx().slot(engine::fxbank::insertSlot(0, 0)).pending() == filt);
    r.clearMeasure();
    r.run(8);
    CHECK(r.energy(6) > 0.1);
}

TEST_CASE("return: a burst of slot changes in one go (a project load) ends in the plan of the last settings",
          "[return][engine]")
{
    Rig r;
    REQUIRE(r.install(0, midiSlot(kStereo, 2)));
    r.run(32);
    // One drain: everything changes at once (old returns go, new ones come, some clash or share).
    REQUIRE(r.install(0, PoolSettings {}));
    REQUIRE(r.install(3, midiSlot(kLeft, 5)));
    REQUIRE(r.install(4, midiSlot(kRight, 9)));
    REQUIRE(r.install(6, midiSlot(kStereo, 12))); // clashes with both
    REQUIRE(r.install(8, midiSlot(kLeft, 5)));    // shares slot 3's
    REQUIRE(r.install(3, midiSlot(kLeft, 5)));    // sent twice
    r.run(64);
    r.clearMeasure();
    r.run(16);
    CHECK(r.energy(5) > 0.01);
    CHECK(r.energy(9) > 0.01);
    CHECK(r.energy(2) == 0.0);
    CHECK(r.energy(12) == 0.0);
    CHECK(r.e->returns().trackMask() == ((1u << 5) | (1u << 9)));
    CHECK(r.e->returns().plan().clashes(6));
    CHECK(r.e->returns().plan().shares(8));
    // A second burst clears everything.
    for (int s : {3, 4, 6, 8})
        REQUIRE(r.install(s, PoolSettings {}));
    r.run(64);
    r.clearMeasure();
    r.run(8);
    CHECK(r.othersEnergy(-1) == 0.0);
    CHECK(r.e->returns().trackMask() == 0u);
}

TEST_CASE("return: a change while the OUTPUT TRACK is muted does not wait for a fade that never runs",
          "[return][engine]")
{
    Rig r;
    REQUIRE(r.install(0, midiSlot(kStereo, 3)));
    r.run(8);
    engine::mix::StripParams p = r.e->mixer().strip(0, 3);
    p.mute = true;
    r.e->mixer().setStrip(0, 3, p, 0);
    r.run(8);
    REQUIRE(r.install(0, midiSlot(kStereo, 10))); // moves while track 3 is muted
    r.run(4);
    CHECK(r.e->returns().trackMask() == 1u << 10);
    r.clearMeasure();
    r.run(32);
    CHECK(r.energy(10) > 0.5);
    p.mute = false; // unmuted: nothing of the return is left on track 3
    r.e->mixer().setStrip(0, 3, p, 0);
    r.clearMeasure();
    r.run(8);
    CHECK(r.energy(3) == 0.0);
    // Removed while muted: gone at once too.
    engine::mix::StripParams q = r.e->mixer().strip(0, 10);
    q.mute = true;
    r.e->mixer().setStrip(0, 10, q, 0);
    r.run(8);
    REQUIRE(r.install(0, PoolSettings {}));
    r.run(2);
    CHECK(r.e->returns().trackMask() == 0u);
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
    r.e->sources().thru(7).setActive(true); // a THRU track is ignored (design §6.2a: unreachable)
    r.run(2);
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

TEST_CASE("return: an FX edit while the lane fades, then the change undone — the lane ends on the new FX",
          "[return][engine][fx]")
{
    Rig r;
    const int comp = typeOf(r.e->returns().fx().slot(0), "compressor");
    const int filt = typeOf(r.e->returns().fx().slot(0), "filter");
    REQUIRE((comp >= 0 && filt >= 0));
    PoolSettings s = midiSlot(kStereo, 3);
    s.fx[0].type = static_cast<std::int8_t>(comp);
    REQUIRE(r.install(0, s));
    r.run(32);
    REQUIRE(r.e->returns().current(0).track == 3);
    s.outputTrack = 5; // the change: lane 0 starts fading out on 3
    REQUIRE(r.install(0, s));
    r.run(1);
    s.fx[0].type = static_cast<std::int8_t>(filt); // the FX edit while it fades
    REQUIRE(r.install(0, s));
    r.run(1);
    s.outputTrack = 3; // the change undone, all within 20 ms
    REQUIRE(r.install(0, s));
    r.run(64);
    REQUIRE(r.e->returns().current(0).track == 3);
    CHECK(r.e->returns().current(0).owner == 0);
    CHECK(r.e->returns().fx().slot(engine::fxbank::insertSlot(0, 0)).pending() == filt);
    CHECK(r.e->returns().trackMask() == 1u << 3);
    r.clearMeasure();
    r.run(8);
    CHECK(r.energy(3) > 0.01);
}

// Developer on the unit (2026-12-22: "the waveform seemed to stop working on the track that was using the
// audio in"): the TRACKER waveform of a return-only track must show the return through everyday events.
TEST_CASE("return: the OUTPUT TRACK's waveform shows the return through edits, PLAY / STOP and scope toggles",
          "[return][engine][scope]")
{
    Rig r;
    PoolSettings s = midiSlot(kStereo, 3);
    REQUIRE(r.install(0, s));
    r.e->setScopes(true);
    const auto peak3 = [&] {
        const auto w = r.e->trackScopes().wave[3];
        int p = 0;
        for (const auto x : w)
            p = std::max(p, std::abs(static_cast<int>(x)));
        return p;
    };
    r.run(32);
    CHECK(peak3() > 20);
    for (int k = 0; k < 50; ++k) // the app resends a slot's settings on any edit
    {
        REQUIRE(r.install(0, s));
        r.run(1);
        INFO("resend " << k);
        CHECK(((r.e->mixer().stripOutputMask() >> 3) & 1u) != 0);
    }
    r.run(4);
    CHECK(peak3() > 20);
    REQUIRE(r.b->transport(engine::TransportCmd::Play));
    r.run(64);
    CHECK(peak3() > 20);
    REQUIRE(r.b->transport(engine::TransportCmd::Stop));
    for (int k = 0; k < 64; ++k)
    {
        r.run(1);
        INFO("after STOP " << k);
        CHECK(((r.e->mixer().stripOutputMask() >> 3) & 1u) != 0);
    }
    CHECK(peak3() > 20);
    r.e->setScopes(false);
    r.run(8);
    r.e->setScopes(true);
    r.run(8);
    CHECK(peak3() > 20);
    for (int track : {3, 5}) // pads / audition playing the MIDI slot, on its OUTPUT TRACK and on another
    {
        engine::notes::LiveNote n;
        n.pad = -1;
        n.track = static_cast<std::uint8_t>(track);
        n.velocity = 100;
        n.instrument = 0;
        REQUIRE(r.b->postNote(n));
        for (int k = 0; k < 32; ++k)
        {
            r.run(1);
            INFO("live note on track " << track << ", block " << k);
            CHECK(((r.e->mixer().stripOutputMask() >> 3) & 1u) != 0);
        }
        CHECK(peak3() > 20);
    }
    PoolSettings other; // an unrelated slot edit
    other.outputTrack = 3;
    REQUIRE(r.install(7, other));
    r.run(8);
    CHECK(peak3() > 20);
}
