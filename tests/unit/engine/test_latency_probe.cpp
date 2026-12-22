// Fork (0.10.0, design §6.4): MEASURE — the latency probe of a MIDI slot. While stopped it pings the external synth
// (C-4 + transpose, velocity 127, 100 ms) 5 times and listens on the slot's return input (LINE IN, before the return's
// FX) for the first sample above max(noise floor + 20 dB, −50 dBFS); the median round trip, in tenths of a ms, comes
// back as EngineEvent::MidiLatency. The loop-back rig: a Note On read from the hub (the wire) at engine frame F starts
// a decaying burst that the engine sees on its input at engine frame F + N — the same timeline the return lane and the
// song player use, so SEND EARLY = the measured value.
#include "engine/Engine.h"
#include "engine/bridge/EngineBridge.h"
#include "engine/voice/PoolSettings.h"

#include <catch_amalgamated.hpp>

#include <array>
#include <cmath>
#include <memory>
#include <vector>

namespace
{
using engine::EngineEvent;
using engine::voice::PoolSettings;

constexpr int kSlot = 3, kChannel = 2, kTranspose = 3;
constexpr int kKey = 60 + kTranspose;
constexpr std::uint8_t kStereo = 1, kLeft = 2, kRight = 3, kOff = 0;
constexpr double kRate = 44100.0;

struct Rig
{
    std::unique_ptr<engine::Engine> e = std::make_unique<engine::Engine>();
    std::unique_ptr<engine::bridge::EngineBridge> b;
    std::vector<std::vector<float>> outBufs;
    std::vector<float*> out;
    std::array<std::vector<float>, 2> in;
    std::array<const float*, engine::Engine::kInputs> inPtr {};
    // What the engine sees on LINE IN at engine frame f (L, R); the rig feeds it one block ahead (the engine's inputs
    // are one block late: the samples handed in with call k are block k + 1's).
    std::array<std::vector<float>, 2> seen;
    std::int64_t block = 0;
    int roundTrip = -1;         // frames from a Note On to its burst (< 0: no burst)
    float burstLevel = 0.5f;
    double burstTauS = 0.02;    // the burst's decay
    float noise = 0.0f;         // a noise floor on both sides (peak)
    int burstSide = 3;          // bit 0 = L, bit 1 = R
    std::uint32_t lcg = 12345u;
    int ons = 0, offs = 0, others = 0, otherOns = 0;
    std::vector<int> wire; // 1 = the probe's On, 2 = an Off, 3 = another On
    std::vector<std::int64_t> onFrames;
    std::vector<EngineEvent> latency;

    Rig()
    {
        engine::EngineConfig cfg;
        e->prepare(cfg);
        b = std::make_unique<engine::bridge::EngineBridge>(*e);
        e->midi().hub().setOutputMask(0x3);
        outBufs.assign(engine::Engine::kOutputs, std::vector<float>(engine::kBlockFrames));
        for (auto& o : outBufs)
            out.push_back(o.data());
        for (auto& c : in)
            c.assign(engine::kBlockFrames, 0.0f);
        for (auto& s : seen)
            s.assign(static_cast<std::size_t>(12 * kRate), 0.0f);
    }
    void slot(std::uint8_t audioIn = kStereo, std::uint8_t portMask = 1)
    {
        PoolSettings s;
        s.midi.on = true;
        s.midi.portMask = portMask;
        s.midi.channel = kChannel;
        s.midi.transpose = kTranspose;
        s.midi.audioIn = audioIn;
        s.outputTrack = 4;
        REQUIRE(b->install(engine::bridge::InstallKind::PoolSettings, 0, kSlot, std::make_unique<PoolSettings>(s)));
    }
    void measure(int instrument = kSlot) { REQUIRE(b->control(engine::bridge::ControlId::MidiMeasure, static_cast<float>(instrument))); }
    float noiseSample()
    {
        lcg = lcg * 1664525u + 1013904223u;
        return noise * (static_cast<float>(lcg >> 8) / static_cast<float>(1u << 24) * 2.0f - 1.0f);
    }
    void burst(std::int64_t at)
    {
        for (std::int64_t f = at, i = 0; f < static_cast<std::int64_t>(seen[0].size()); ++f, ++i)
        {
            const double t = static_cast<double>(i) / kRate;
            const double env = static_cast<double>(burstLevel) * std::exp(-t / burstTauS);
            if (env < 1.0e-6)
                break;
            const auto v = static_cast<float>(env * std::cos(2.0 * M_PI * 220.0 * t));
            for (int c = 0; c < 2; ++c)
                if (burstSide >> c & 1)
                    seen[static_cast<std::size_t>(c)][static_cast<std::size_t>(f)] += v;
        }
    }
    void run(int blocks)
    {
        for (int k = 0; k < blocks; ++k)
        {
            const std::int64_t next = (block + 1) * engine::kBlockFrames; // the engine sees these samples next block
            for (int c = 0; c < 2; ++c)
                for (int i = 0; i < engine::kBlockFrames; ++i)
                {
                    const auto f = static_cast<std::size_t>(next + i);
                    in[static_cast<std::size_t>(c)][static_cast<std::size_t>(i)] =
                        (f < seen[0].size() ? seen[static_cast<std::size_t>(c)][f] : 0.0f) + noiseSample();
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
            ++block;
            engine::midi_rt::MidiOutEvent m;
            while (e->midi().hub().popOut(0, m))
            {
                const int status = m.bytes[0] & 0xF0, ch = m.bytes[0] & 0x0F;
                if (status == 0x90 && m.bytes[2] > 0)
                {
                    CHECK(ch == kChannel);
                    CHECK(m.bytes[1] == kKey);
                    if (m.bytes[2] != 127) // not the probe's (a pad)
                    {
                        ++otherOns;
                        wire.push_back(3);
                        continue;
                    }
                    ++ons;
                    wire.push_back(1);
                    onFrames.push_back(m.frame);
                    if (roundTrip >= 0)
                        burst(m.frame + roundTrip);
                }
                else if (status == 0x80 || (status == 0x90 && m.bytes[2] == 0))
                {
                    CHECK(ch == kChannel);
                    CHECK(m.bytes[1] == kKey);
                    ++offs;
                    wire.push_back(2);
                }
                else
                    ++others;
            }
            EngineEvent ev;
            while (e->events().pop(ev))
                if (ev.kind == EngineEvent::Kind::MidiLatency)
                    latency.push_back(ev);
        }
    }
    // Runs until the result arrives (or `maxSeconds` of blocks); the seconds it took.
    double runUntilResult(double maxSeconds)
    {
        const auto start = block;
        const auto limit = static_cast<std::int64_t>(maxSeconds * kRate / engine::kBlockFrames);
        while (latency.empty() && block - start < limit)
            run(1);
        return static_cast<double>(block - start) * engine::kBlockFrames / kRate;
    }
};
} // namespace

TEST_CASE("measure: a 7.4 ms round trip", "[measure]")
{
    Rig r;
    r.slot();
    r.roundTrip = 326; // 7.39 ms at 44.1 kHz
    r.measure();
    const double took = r.runUntilResult(8.0);
    REQUIRE(r.latency.size() == 1);
    CHECK(r.latency[0].instrument == kSlot);
    CHECK(r.latency[0].hits == 5);
    CHECK(std::abs(r.latency[0].tenthsMs - 74) <= 1);
    CHECK(r.ons == 5);
    CHECK(r.offs == 5);
    CHECK(r.others == 0); // no program set: no PROGRAM message
    CHECK(took < 5.5);
    SECTION("each Off 100 ms after its On; pings at least 500 ms apart")
    {
        REQUIRE(r.onFrames.size() == 5);
        for (std::size_t i = 1; i < r.onFrames.size(); ++i)
            CHECK(r.onFrames[i] - r.onFrames[i - 1] >= static_cast<std::int64_t>(0.5 * kRate));
    }
    // The probe's notes never enter the pool sender's held table.
    CHECK(r.e->midi().poolOut().heldCount() == 0);
    // Nothing more after the result.
    r.run(200);
    CHECK(r.ons == 5);
    CHECK(r.latency.size() == 1);
}

TEST_CASE("measure: the noise floor is ignored", "[measure]")
{
    Rig r;
    r.slot();
    r.noise = 0.001f; // −60 dBFS
    r.roundTrip = 326;
    r.measure();
    r.runUntilResult(8.0);
    REQUIRE(r.latency.size() == 1);
    CHECK(r.latency[0].hits == 5);
    CHECK(std::abs(r.latency[0].tenthsMs - 74) <= 1);
}

TEST_CASE("measure: a loud noise floor raises the threshold above it (floor + 20 dB)", "[measure]")
{
    Rig r;
    r.slot();
    r.noise = 0.02f; // −34 dBFS: above the −50 dBFS minimum
    r.roundTrip = 1000;
    r.measure();
    r.runUntilResult(8.0);
    REQUIRE(r.latency.size() == 1);
    CHECK(r.latency[0].hits == 5);
    CHECK(std::abs(r.latency[0].tenthsMs - 227) <= 1); // 1000 frames = 22.7 ms, not an early noise peak
}

TEST_CASE("measure: no sound — hits 0 within 6 s, every Note On got its Off", "[measure]")
{
    Rig r;
    r.slot();
    r.measure();
    const double took = r.runUntilResult(6.0);
    REQUIRE(r.latency.size() == 1);
    CHECK(r.latency[0].hits == 0);
    CHECK(took <= 6.0);
    CHECK(r.ons == 5);
    CHECK(r.offs == r.ons);
}

TEST_CASE("measure: a ringing tail is not measured again (UNSTEADY, not five bogus hits)", "[measure]")
{
    Rig r;
    r.slot();
    r.roundTrip = 326;
    r.burstTauS = 1.5; // still above −50 dBFS seconds later
    r.measure();
    const double took = r.runUntilResult(7.0);
    REQUIRE(r.latency.size() == 1);
    CHECK(r.latency[0].hits >= 1);
    CHECK(r.latency[0].hits < 3);
    CHECK(took <= 6.0);
    CHECK(r.offs == r.ons);
}

TEST_CASE("measure: listens on the slot's side only (LEFT / RIGHT)", "[measure]")
{
    SECTION("RIGHT slot, burst on the left only: no sound")
    {
        Rig r;
        r.slot(kRight);
        r.roundTrip = 326;
        r.burstSide = 1;
        r.measure();
        r.runUntilResult(7.0);
        REQUIRE(r.latency.size() == 1);
        CHECK(r.latency[0].hits == 0);
    }
    SECTION("LEFT slot, burst on the left: measured")
    {
        Rig r;
        r.slot(kLeft);
        r.roundTrip = 500;
        r.burstSide = 1;
        r.measure();
        r.runUntilResult(7.0);
        REQUIRE(r.latency.size() == 1);
        CHECK(r.latency[0].hits == 5);
        CHECK(std::abs(r.latency[0].tenthsMs - 113) <= 1);
    }
}

TEST_CASE("measure: refused while playing, with AUDIO IN OFF, or on a slot that is not MIDI", "[measure]")
{
    SECTION("playing")
    {
        Rig r;
        r.slot();
        REQUIRE(r.b->transport(engine::TransportCmd::Play));
        r.run(4);
        r.measure();
        r.run(4);
        REQUIRE(r.latency.size() == 1);
        CHECK(r.latency[0].instrument == kSlot);
        CHECK(r.latency[0].hits == EngineEvent::kLatencyRefused);
        r.run(200);
        CHECK(r.ons == 0);
    }
    SECTION("AUDIO IN OFF")
    {
        Rig r;
        r.slot(kOff);
        r.measure();
        r.run(4);
        REQUIRE(r.latency.size() == 1);
        CHECK(r.latency[0].hits == EngineEvent::kLatencyRefused);
        r.run(200);
        CHECK(r.ons == 0);
    }
    SECTION("a sample slot")
    {
        Rig r;
        r.measure(9);
        r.run(4);
        REQUIRE(r.latency.size() == 1);
        CHECK(r.latency[0].instrument == 9);
        CHECK(r.latency[0].hits == EngineEvent::kLatencyRefused);
    }
}

TEST_CASE("measure: cancelled — the Off goes out at once, hits = cancelled", "[measure]")
{
    auto startPing = [](Rig& r) {
        r.slot();
        r.measure();
        while (r.ons == 0 && r.block < 400)
            r.run(1);
        REQUIRE(r.ons == 1);
        REQUIRE(r.offs == 0); // inside the ping's 100 ms
    };
    auto cancelled = [](Rig& r) {
        REQUIRE(r.latency.size() == 1);
        CHECK(r.latency[0].instrument == kSlot);
        CHECK(r.latency[0].hits == EngineEvent::kLatencyCancelled);
        CHECK(r.offs == 1);
        r.run(400);
        CHECK(r.ons == 1);
        CHECK(r.offs == 1);
        CHECK(r.latency.size() == 1);
    };
    SECTION("PLAY")
    {
        Rig r;
        startPing(r);
        REQUIRE(r.b->transport(engine::TransportCmd::Play));
        r.run(2);
        cancelled(r);
    }
    SECTION("STOP (pressed while stopped)")
    {
        Rig r;
        startPing(r);
        REQUIRE(r.b->transport(engine::TransportCmd::Stop, 1.0));
        r.run(2);
        cancelled(r);
    }
    SECTION("the app cancels (another slot selected, the page left): MidiMeasure −1")
    {
        Rig r;
        startPing(r);
        r.measure(-1);
        r.run(2);
        cancelled(r);
    }
    SECTION("the slot's settings change (channel)")
    {
        Rig r;
        startPing(r);
        PoolSettings s;
        s.midi.on = true;
        s.midi.channel = 5;
        s.midi.audioIn = kStereo;
        REQUIRE(r.b->install(engine::bridge::InstallKind::PoolSettings, 0, kSlot, std::make_unique<PoolSettings>(s)));
        r.run(2);
        cancelled(r);
    }
    SECTION("a project load (every pool note off)")
    {
        Rig r;
        startPing(r);
        REQUIRE(r.b->control(engine::bridge::ControlId::MidiPoolAllOff, 0.0f));
        r.run(2);
        cancelled(r);
    }
    SECTION("a pad plays the slot")
    {
        Rig r;
        startPing(r);
        engine::notes::LiveNote n;
        n.pad = -1; // a MIDI-style live note (as the tracker's audition)
        n.track = 4;
        n.velocity = 100;
        n.instrument = kSlot;
        REQUIRE(r.b->postNote(n));
        r.run(2);
        cancelled(r);
        // The probe's Off reaches the wire before the pad's On (same key): the pad's note is not cut by it.
        REQUIRE(r.otherOns == 1);
        CHECK(r.wire == std::vector<int> {1, 2, 3});
    }
}

TEST_CASE("measure: a cancel sends the Off once and reports kLatencyCancelled", "[measure]")
{
    Rig r;
    r.slot();
    r.measure();
    while (r.ons == 0 && r.block < 400)
        r.run(1);
    REQUIRE(r.ons == 1);
    REQUIRE(r.b->transport(engine::TransportCmd::Stop, 1.0));
    r.run(2);
    REQUIRE(r.latency.size() == 1);
    CHECK(r.latency[0].hits == EngineEvent::kLatencyCancelled);
    CHECK(r.offs == 1);
    r.run(400);
    CHECK(r.ons == 1);
    CHECK(r.offs == 1);
    CHECK(r.latency.size() == 1);
}

TEST_CASE("measure: both ports (DIN + USB) get the ping and its Off", "[measure]")
{
    Rig r;
    r.slot(kStereo, 3);
    r.roundTrip = 326;
    r.measure();
    int usbOns = 0, usbOffs = 0;
    while (r.latency.empty() && r.block < 8 * 690)
    {
        r.run(1);
        engine::midi_rt::MidiOutEvent m;
        while (r.e->midi().hub().popOut(1, m))
        {
            if ((m.bytes[0] & 0xF0) == 0x90)
                ++usbOns;
            if ((m.bytes[0] & 0xF0) == 0x80)
                ++usbOffs;
        }
    }
    REQUIRE(r.latency.size() == 1);
    CHECK(r.latency[0].hits == 5);
    CHECK(usbOns == 5);
    CHECK(usbOffs == 5);
}
