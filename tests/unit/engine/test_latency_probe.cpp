// Fork (0.10.0, design §6.4): MEASURE — the latency probe of a MIDI slot. While stopped it pings the external synth
// (C-4 + transpose, velocity 127, 100 ms) 5 times and listens on the slot's return input (LINE IN, before the return's
// FX) for the first sample above max(noise floor + 20 dB, −50 dBFS); the median round trip, in tenths of a ms, comes
// back as EngineEvent::MidiLatency. The loop-back rig: a Note On read from the hub (the wire) at engine frame F starts
// a decaying burst that the engine sees on its input at engine frame F + N — the same timeline the return lane and the
// song player use, so SEND EARLY = the measured value.
#include "VoiceHarness.h"

#include "engine/Engine.h"
#include "engine/bridge/EngineBridge.h"
#include "engine/midi_rt/LatencyProbe.h"
#include "engine/seq/TrackerPlayer.h"
#include "engine/voice/PoolSettings.h"
#include "model/TrackerSong.h"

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
    std::vector<int> wire; // 1 = the probe's On, 2 = an Off, 3 = another On, 4 = another message (PROGRAM, CC)
    std::vector<std::int64_t> onFrames;
    std::vector<EngineEvent> latency;
    int otherChannel = 0;   // messages on other channels (other slots)
    int spikeAt = -1;       // ≥ 0: a one-sample spike that many frames after each Note On (a transient, not a reply)
    bool drain = true;      // false: the engine's events stay queued (a full queue)
    bool watch = false;     // record each track's first frame above kOnset (onset[])
    static constexpr float kOnset = 0.01f;
    std::array<std::int64_t, engine::kTracks> onset {};
    int wirePort = 0;       // the hub port the loop-back synth listens on (A7b: a host device's slot)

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
            s.assign(static_cast<std::size_t>(16 * kRate), 0.0f);
        onset.fill(-1);
    }
    static PoolSettings midiSlot(std::uint8_t audioIn = kStereo, std::uint8_t portMask = 1, int channel = kChannel)
    {
        PoolSettings s;
        s.midi.on = true;
        s.midi.portMask = portMask;
        s.midi.channel = static_cast<std::uint8_t>(channel);
        s.midi.transpose = kTranspose;
        s.midi.audioIn = audioIn;
        s.outputTrack = 4;
        return s;
    }
    void install(int index, const PoolSettings& s)
    {
        REQUIRE(b->install(engine::bridge::InstallKind::PoolSettings, 0, index, std::make_unique<PoolSettings>(s)));
    }
    void slot(std::uint8_t audioIn = kStereo, std::uint8_t portMask = 1) { install(kSlot, midiSlot(audioIn, portMask)); }
    void liveNote(int instrument, int velocity = 100)
    {
        engine::notes::LiveNote n;
        n.pad = -1; // a MIDI-style live note (as the tracker's audition)
        n.track = 4;
        n.velocity = static_cast<std::uint8_t>(velocity);
        n.instrument = static_cast<std::int16_t>(instrument);
        REQUIRE(b->postNote(n));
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
            if (watch)
                for (int t = 0; t < engine::kTracks; ++t)
                {
                    const auto& blk = e->buffers().track[static_cast<std::size_t>(t)];
                    const bool on = ((e->buffers().activeTracks >> t) & 1u) != 0;
                    for (int i = 0; on && onset[static_cast<std::size_t>(t)] < 0 && i < engine::kBlockFrames; ++i)
                        if (std::fabs(blk.l[i]) > kOnset || std::fabs(blk.r[i]) > kOnset)
                            onset[static_cast<std::size_t>(t)] = block * engine::kBlockFrames + i;
                }
            ++block;
            engine::midi_rt::MidiOutEvent m;
            while (e->midi().hub().popOut(wirePort, m))
            {
                const int status = m.bytes[0] & 0xF0, ch = m.bytes[0] & 0x0F;
                if (ch != kChannel)
                {
                    ++otherChannel;
                    continue;
                }
                if (status == 0x90 && m.bytes[2] > 0)
                {
                    CHECK(m.bytes[1] == kKey);
                    if (roundTrip >= 0) // the loop-back synth answers every note on its channel
                        burst(m.frame + roundTrip);
                    if (spikeAt >= 0)
                        for (int c = 0; c < 2; ++c)
                            seen[static_cast<std::size_t>(c)][static_cast<std::size_t>(m.frame + spikeAt)] += 0.5f;
                    if (m.bytes[2] != 127) // not the probe's (a pad)
                    {
                        ++otherOns;
                        wire.push_back(3);
                        continue;
                    }
                    ++ons;
                    wire.push_back(1);
                    onFrames.push_back(m.frame);
                }
                else if (status == 0x80 || (status == 0x90 && m.bytes[2] == 0))
                {
                    CHECK(m.bytes[1] == kKey);
                    ++offs;
                    wire.push_back(2);
                }
                else
                {
                    ++others;
                    wire.push_back(4);
                }
            }
            EngineEvent ev;
            while (drain && e->events().pop(ev))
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
    CHECK(took < 5.5);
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
        r.liveNote(kSlot);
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

TEST_CASE("measure: the slot's PROGRAM goes out before the first ping", "[measure]")
{
    Rig r;
    auto s = Rig::midiSlot();
    s.midi.program = 12;
    s.midi.bankMsb = 1;
    r.install(kSlot, s);
    r.roundTrip = 326;
    r.measure();
    r.runUntilResult(8.0);
    REQUIRE(r.latency.size() == 1);
    CHECK(r.latency[0].hits == 5);
    CHECK(r.others == 2); // BANK MSB + PROGRAM, once
    REQUIRE(r.wire.size() >= 3);
    CHECK(r.wire[0] == 4);
    CHECK(r.wire[1] == 4);
    CHECK(r.wire[2] == 1);
}

TEST_CASE("measure: a note held on the slot's address (a pad) ends before the pings", "[measure]")
{
    Rig r;
    r.slot();
    r.run(2);
    r.liveNote(kSlot);
    r.run(2);
    REQUIRE(r.otherOns == 1);
    REQUIRE(r.e->midi().poolOut().heldCount() == 1);
    r.roundTrip = 326;
    r.measure();
    r.run(2);
    CHECK(r.e->midi().poolOut().heldCount() == 0);
    CHECK(r.wire == std::vector<int> {3, 2}); // its Off, before any ping
    r.runUntilResult(8.0);
    REQUIRE(r.latency.size() == 1);
    CHECK(r.latency[0].hits == 5);
    CHECK(r.offs == 6);
}

TEST_CASE("measure: MEASURE again on the slot being measured goes on (one result)", "[measure]")
{
    Rig r;
    r.slot();
    r.roundTrip = 326;
    r.measure();
    while (r.ons < 2 && r.block < 4000)
        r.run(1);
    r.measure();
    r.runUntilResult(8.0);
    REQUIRE(r.latency.size() == 1);
    CHECK(r.latency[0].hits == 5);
    CHECK(r.ons == 5);
    CHECK(r.offs == 5);
}

TEST_CASE("measure: MEASURE of another slot cancels the running one, then measures the new one", "[measure]")
{
    Rig r;
    r.slot();
    r.install(5, Rig::midiSlot());
    r.roundTrip = 326;
    r.measure();
    while (r.ons < 1 && r.block < 4000)
        r.run(1);
    r.measure(5);
    r.runUntilResult(1.0);
    REQUIRE(r.latency.size() == 1);
    CHECK(r.latency[0].instrument == kSlot);
    CHECK(r.latency[0].hits == EngineEvent::kLatencyCancelled);
    CHECK(r.offs == 1);
    r.latency.clear();
    r.runUntilResult(8.0);
    REQUIRE(r.latency.size() == 1);
    CHECK(r.latency[0].instrument == 5);
    CHECK(r.latency[0].hits == 5);
    CHECK(r.offs == r.ons);
}

TEST_CASE("measure: one of its ports reconnecting cancels it", "[measure]")
{
    Rig r;
    r.slot();
    r.measure();
    while (r.ons < 1 && r.block < 4000)
        r.run(1);
    r.e->midi().hub().bumpGeneration(0);
    r.run(2);
    REQUIRE(r.latency.size() == 1);
    CHECK(r.latency[0].hits == EngineEvent::kLatencyCancelled);
    CHECK(r.offs == 1);
}

TEST_CASE("measure: a live note of another MIDI slot that could be heard as the reply cancels it", "[measure]")
{
    auto startPing = [](Rig& r) {
        r.slot();
        r.measure();
        while (r.ons == 0 && r.block < 4000)
            r.run(1);
        REQUIRE(r.ons == 1);
    };
    SECTION("same port and channel")
    {
        Rig r;
        r.install(5, Rig::midiSlot(kOff));
        startPing(r);
        r.liveNote(5);
        r.run(2);
        REQUIRE(r.latency.size() == 1);
        CHECK(r.latency[0].hits == EngineEvent::kLatencyCancelled);
        CHECK(r.offs == 1);
        CHECK(r.wire == std::vector<int> {1, 2, 3}); // the probe's Off before the other slot's On (same key)
    }
    SECTION("another channel, but its return listens on the same LINE IN side")
    {
        Rig r;
        r.install(6, Rig::midiSlot(kLeft, 1, 7));
        startPing(r);
        r.liveNote(6);
        r.run(2);
        REQUIRE(r.latency.size() == 1);
        CHECK(r.latency[0].hits == EngineEvent::kLatencyCancelled);
        CHECK(r.offs == 1);
    }
    SECTION("another channel and no return: it goes on")
    {
        Rig r;
        r.install(7, Rig::midiSlot(kOff, 1, 7));
        r.roundTrip = 326;
        startPing(r);
        r.liveNote(7);
        r.runUntilResult(8.0);
        REQUIRE(r.latency.size() == 1);
        CHECK(r.latency[0].hits == 5);
        CHECK(r.otherChannel == 1);
    }
}

TEST_CASE("measure: a transient sooner than the output lead + 1 block is not a reply", "[measure]")
{
    Rig r;
    r.slot();
    r.spikeAt = 150;    // 3.4 ms: under the output lead (2 periods) + 1 block, impossible as a reply (the rig shows
                        // nothing sooner than 2 blocks: it feeds the input one block ahead)
    r.roundTrip = 326;
    r.measure();
    r.runUntilResult(8.0);
    REQUIRE(r.latency.size() == 1);
    CHECK(r.latency[0].hits == 5);
    CHECK(std::abs(r.latency[0].tenthsMs - 74) <= 1);
}

TEST_CASE("measure: a result that finds the event queue full goes out once there is room", "[measure]")
{
    Rig r;
    r.slot();
    r.roundTrip = 326;
    r.measure();
    r.run(4);
    r.drain = false;
    engine::EngineEvent filler;
    while (r.e->events().pushEvent(filler))
    {
    }
    r.run(static_cast<int>(6.0 * kRate / engine::kBlockFrames)); // the result is made while the queue is full
    CHECK(r.ons == 5);
    engine::EngineEvent ev;
    while (r.e->events().pop(ev)) // the UI drains: only the fillers were queued
        CHECK(ev.kind != EngineEvent::Kind::MidiLatency);
    r.drain = true;
    r.run(2);
    REQUIRE(r.latency.size() == 1);
    CHECK(r.latency[0].hits == 5);
    CHECK(std::abs(r.latency[0].tenthsMs - 74) <= 1);
}

TEST_CASE("measure: app quit mid-ping sends its Off (MidiStage::endPoolNotes)", "[measure]")
{
    Rig r;
    r.slot();
    r.measure();
    while (r.ons < 1 && r.block < 4000)
        r.run(1);
    REQUIRE(r.e->midi().probe().sounding());
    r.e->midi().endPoolNotes();
    engine::midi_rt::MidiOutEvent m;
    int offs = 0;
    while (r.e->midi().hub().popOut(0, m))
        offs += (m.bytes[0] & 0xF0) == 0x80 ? 1 : 0;
    CHECK(offs == 1);
    CHECK_FALSE(r.e->midi().probe().sounding());
}

TEST_CASE("measure: at quit a refused Off stays owed and goes out with the next flush", "[measure]")
{
    using engine::midi_rt::LatencyProbe;
    using engine::midi_rt::OutScheduler;
    std::array<PoolSettings, 4> pool {};
    pool[0] = Rig::midiSlot();
    const engine::midi_rt::PoolMidiLookup lookup {pool.data(), static_cast<int>(pool.size())};
    engine::midi_rt::PoolMidiOut sender;
    OutScheduler sched;
    LatencyProbe probe;
    probe.prepare(kRate);
    probe.request(0);
    LatencyProbe::Result res;
    std::int64_t at = 0;
    for (int k = 0; k < 200 && ! probe.sounding(); ++k, at += engine::kBlockFrames)
    {
        sched.beginBlock(at);
        LatencyProbe::Block blk;
        blk.start = at;
        blk.lookup = &lookup;
        probe.process(blk, sender, sched, res);
        sched.endBlock();
    }
    REQUIRE(probe.sounding());
    sched.beginBlock(at);
    for (int i = 0; i < OutScheduler::kMaxBlockEvents; ++i) // the block is full
        sched.cc(0, 0, 1, 0, at);
    probe.end(at, sched);
    CHECK(probe.sounding()); // refused: still owed
    sched.endBlock();
    at += engine::kBlockFrames;
    sched.beginBlock(at);
    probe.end(at, sched);
    CHECK_FALSE(probe.sounding());
    REQUIRE(sched.pendingCount() == 1);
    CHECK((sched.pendingBegin()[0].bytes[0] & 0xF0) == 0x80);
    sched.endBlock();
}

TEST_CASE("measure: end to end — SEND EARLY = the measured value puts the return on its row's frame",
          "[measure][early][return]")
{
    constexpr int kN = 2000; // 45.4 ms through the loop-back synth
    auto play = [](bool useMeasured) {
        Rig r;
        r.slot();
        voicetest::TestBuffer click(std::vector<float>(8000, 0.5f));
        REQUIRE(r.b->installPoolSample(1, click.get()));
        r.install(1, PoolSettings {}); // slot 02: a sample
        r.roundTrip = kN;
        r.measure();
        r.runUntilResult(8.0);
        REQUIRE(r.latency.size() == 1);
        REQUIRE(r.latency[0].hits == 5);
        const int measured = r.latency[0].tenthsMs;
        CHECK(std::abs(measured - 454) <= 1);
        auto s = Rig::midiSlot();
        s.midi.sendEarlyTenthsMs = static_cast<std::uint16_t>(useMeasured ? measured : 0);
        r.install(kSlot, s);
        model::TrackerSong song;
        song.lpb = 4;
        song.patterns.resize(1);
        song.patterns[0].rows = 16;
        auto cell = [](int track, int row, int instrument) {
            model::TrkCell c;
            c.track = static_cast<std::uint8_t>(track);
            c.row = static_cast<std::uint16_t>(row);
            c.note = 60;
            c.instrument = static_cast<std::int16_t>(instrument);
            return c;
        };
        song.patterns[0].cells = {cell(0, 8, 1), cell(1, 8, kSlot)}; // row 8: the sample on track 1, the MIDI slot on 2
        song.order = {0};
        REQUIRE(r.b->install(engine::bridge::InstallKind::Song, 0, 0, engine::seq::buildSong(song)));
        r.run(static_cast<int>(0.5 * kRate / engine::kBlockFrames)); // the pings' bursts have died away
        r.onset.fill(-1);
        r.watch = true;
        REQUIRE(r.b->transport(engine::TransportCmd::Play));
        r.run(static_cast<int>(3.0 * kRate / engine::kBlockFrames));
        REQUIRE(r.onset[0] >= 0); // the sample's track
        REQUIRE(r.onset[4] >= 0); // the MIDI slot's OUTPUT TRACK (its return)
        return r.onset[4] - r.onset[0];
    };
    SECTION("SEND EARLY = MEASURE's value: within one block of the sample")
    {
        CHECK(std::abs(play(true)) <= engine::kBlockFrames);
    }
    SECTION("SEND EARLY 0: N frames late (the test measures something)")
    {
        CHECK(std::abs(play(false) - kN) <= engine::kBlockFrames);
    }
}

TEST_CASE("measure: a slot on a USB host device (hostMask only) pings its hub slot; unplugged it is refused (A7b)",
          "[measure]")
{
    SECTION("attached")
    {
        Rig r;
        r.e->midi().hub().setOutputMask(0x7);
        r.wirePort = 2;
        auto s = Rig::midiSlot(kStereo, 0);
        s.midi.hostMask = 1u << 2;
        r.install(kSlot, s);
        r.roundTrip = 326;
        r.measure();
        r.runUntilResult(8.0);
        REQUIRE(r.latency.size() == 1);
        CHECK(r.latency[0].hits == 5);
        CHECK(std::abs(r.latency[0].tenthsMs - 74) <= 1);
        CHECK(r.ons == 5);
        CHECK(r.offs == 5);
        engine::midi_rt::MidiOutEvent m;
        CHECK_FALSE(r.e->midi().hub().popOut(0, m)); // nothing on DIN / USB
        CHECK_FALSE(r.e->midi().hub().popOut(1, m));
    }
    SECTION("unplugged")
    {
        Rig r;
        auto s = Rig::midiSlot(kStereo, 0); // no port at all
        r.install(kSlot, s);
        r.measure();
        r.run(4);
        REQUIRE(r.latency.size() == 1);
        CHECK(r.latency[0].hits == EngineEvent::kLatencyRefused);
        r.run(200);
        CHECK(r.ons == 0);
    }
}

TEST_CASE("measure: a re-prepare mid-ping sends its Off (final review A)", "[measure]")
{
    Rig r;
    r.slot();
    r.measure();
    while (r.ons < 1 && r.block < 4000)
        r.run(1);
    REQUIRE(r.e->midi().probe().sounding());
    r.e->midi().prepare(kRate);
    engine::midi_rt::MidiOutEvent m;
    int offs = 0;
    while (r.e->midi().hub().popOut(0, m))
        offs += (m.bytes[0] & 0xF0) == 0x80 ? 1 : 0;
    CHECK(offs == 1);
    CHECK_FALSE(r.e->midi().probe().sounding());
}

TEST_CASE("measure: a re-prepare whose ping Off is refused keeps it owed; the next block sends it", "[measure]")
{
    using engine::midi_rt::LatencyProbe;
    using engine::midi_rt::OutScheduler;
    std::array<PoolSettings, 4> pool {};
    pool[0] = Rig::midiSlot();
    const engine::midi_rt::PoolMidiLookup lookup {pool.data(), static_cast<int>(pool.size())};
    engine::midi_rt::PoolMidiOut sender;
    OutScheduler sched;
    LatencyProbe probe;
    probe.prepare(kRate);
    probe.request(0);
    LatencyProbe::Result res;
    std::int64_t at = 0;
    for (int k = 0; k < 200 && ! probe.sounding(); ++k, at += engine::kBlockFrames)
    {
        sched.beginBlock(at);
        LatencyProbe::Block blk;
        blk.start = at;
        blk.lookup = &lookup;
        probe.process(blk, sender, sched, res);
        sched.endBlock();
    }
    REQUIRE(probe.sounding());
    sched.beginBlock(at);
    for (int i = 0; i < OutScheduler::kMaxBlockEvents; ++i) // the block is full
        sched.cc(0, 0, 1, 0, at);
    probe.end(at, sched);
    sched.endBlock();
    probe.prepare(kRate); // (MidiStage::prepare after its endPoolNotes)
    CHECK(probe.sounding()); // still owed
    at += engine::kBlockFrames;
    sched.beginBlock(at);
    LatencyProbe::Block blk;
    blk.start = at;
    blk.lookup = &lookup;
    CHECK(probe.process(blk, sender, sched, res));
    CHECK(res.hits == LatencyProbe::kCancelled);
    CHECK_FALSE(probe.sounding());
    REQUIRE(sched.pendingCount() == 1);
    CHECK((sched.pendingBegin()[0].bytes[0] & 0xF0) == 0x80);
    sched.endBlock();
}
