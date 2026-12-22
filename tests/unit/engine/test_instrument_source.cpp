// PLUGIN track instruments in the engine (engine/sources/InstrumentSource.h, plan §5.2 / §10.2): installed per
// (scene, track) through the bridge, taking the track's notes only while the track is PLUGIN, rendering into the
// track, the release tail after a type change, the fade of the outgoing scene's instrument at a scene switch, and the
// retirement of a replaced instrument (≥ 2 blocks, freed by collect, never on the audio thread).
#include "deck/base/rt/RealtimeContract.h"
#include "engine/Engine.h"
#include "engine/bridge/EngineBridge.h"
#include "VoiceHarness.h"
#include "engine/seq/PhrasePlayer.h"
#include "engine/seq/TrackerPlayer.h"
#include "model/TrackerSong.h"
#include "engine/sources/InstrumentSource.h"

#include <catch_amalgamated.hpp>

#include <algorithm>
#include <array>
#include <cmath>
#include <memory>
#include <vector>

using engine::Engine;
using engine::bridge::EngineBridge;
using engine::bridge::InstallKind;

namespace
{
// A test instrument: a constant level while a note is held, then `tailBlocks` blocks of half that level.
class MockInstrument final : public engine::sources::InstrumentSource
{
public:
    explicit MockInstrument(float level, int* destroyed = nullptr) : level_(level), destroyed_(destroyed) {}
    ~MockInstrument() override
    {
        if (destroyed_ != nullptr)
            ++*destroyed_;
    }
    void push(const engine::notes::NoteEvent& e) noexcept override
    {
        if (e.kind == engine::notes::NoteKind::On)
        {
            ++ons;
            held = true;
            lastKey = e.key;
            noteId = e.noteId;
        }
        else if (e.kind == engine::notes::NoteKind::Off && e.noteId == noteId)
        {
            ++offs;
            release();
        }
    }
    void allNotesOff(int) noexcept override
    {
        ++allOffs;
        if (held)
            release();
    }
    bool render(const engine::BlockContext& ctx, float* l, float* r) noexcept override
    {
        ++renders;
        lastBpm = ctx.bpm;
        if (! held && tail_ == 0)
            return false;
        const float v = held ? level_ : 0.5f * level_;
        for (int i = 0; i < engine::kBlockFrames; ++i)
            l[i] = r[i] = v;
        if (! held)
            --tail_;
        return true;
    }
    bool sounding() const noexcept override { return held || tail_ > 0; }
    void drop(const engine::BlockContext&) noexcept override
    {
        ++drops;
        held = false;
        tail_ = 0;
    }

    int drops = 0;
    int ons = 0, offs = 0, allOffs = 0, renders = 0, lastKey = -1, tailBlocks = 4;
    std::int32_t noteId = 0;
    bool held = false;
    double lastBpm = 0.0;

private:
    void release() noexcept
    {
        held = false;
        tail_ = tailBlocks;
    }
    float level_;
    int tail_ = 0;
    int* destroyed_;
};

void destroyMock(const void* p) noexcept { delete static_cast<const MockInstrument*>(p); }

struct Rig
{
    std::unique_ptr<Engine> e = std::make_unique<Engine>();
    std::unique_ptr<EngineBridge> bridge;
    std::vector<float> l = std::vector<float>(engine::kBlockFrames), r = std::vector<float>(engine::kBlockFrames);

    Rig()
    {
        e->prepare(engine::EngineConfig {});
        bridge = std::make_unique<EngineBridge>(*e);
    }
    // One block; the peak of MAIN L.
    float block()
    {
        std::array<float*, Engine::kOutputs> out {};
        out[0] = l.data();
        out[1] = r.data();
        engine::AudioIO io;
        io.out = out.data();
        io.numOut = Engine::kOutputs;
        io.frames = engine::kBlockFrames;
        {
            base::rt::ScopedRealtimeThread rt;
            e->process(io);
        }
        float p = 0.0f;
        for (float v : l)
            p = std::max(p, std::fabs(v));
        return p;
    }
    void plugin(int track)
    {
        e->router().setTrackParam(0, track, engine::notes::TrackField::Type,
                                  static_cast<float>(model::TrackType::Plugin));
    }
    void note(int track, int velocity, int key = 60)
    {
        engine::notes::LiveNote n;
        n.track = static_cast<std::uint8_t>(track);
        n.velocity = static_cast<std::uint8_t>(velocity);
        n.key = static_cast<std::uint8_t>(key);
        REQUIRE(bridge->postNote(n));
    }
};
} // namespace

TEST_CASE("instrument: a PLUGIN track's instrument takes its notes and renders into the track", "[engine][plugin]")
{
    Rig rig;
    int destroyed = 0;
    auto* inst = new MockInstrument(0.25f, &destroyed);
    REQUIRE(rig.bridge->installRaw(InstallKind::Instrument, 0, 3, inst, &destroyMock));
    rig.block();
    CHECK(rig.e->instrument(0, 3) == inst);
    CHECK(rig.e->sources().instrument(3) == inst);

    // Not a PLUGIN track yet: the notes go elsewhere and the instrument is not rendered.
    rig.note(3, 100);
    CHECK(rig.block() == 0.0f);
    CHECK(inst->ons == 0);
    CHECK(inst->renders == 0);
    rig.note(3, 0);
    rig.block();

    rig.plugin(3);
    rig.note(3, 100, 64);
    rig.block();
    CHECK(inst->ons == 1);
    CHECK(inst->lastKey == 64);
    CHECK(inst->lastBpm > 0.0);
    CHECK(rig.block() > 0.01f);
    CHECK((rig.e->buffers().activeTracks & (1u << 3)) != 0);

    // A type change: all notes off, the release tail still renders, then the track is silent.
    rig.e->router().setTrackParam(0, 3, engine::notes::TrackField::Type, static_cast<float>(model::TrackType::Sample));
    rig.block();
    CHECK(inst->allOffs >= 1);
    CHECK_FALSE(inst->held);
    for (int k = 0; k < 8; ++k)
        rig.block();
    CHECK_FALSE(rig.e->sources().sounding(3));
    CHECK(rig.block() == 0.0f);
    const int renders = inst->renders;
    rig.block();
    CHECK(inst->renders == renders); // idle and not PLUGIN: no render call at all

    rig.bridge.reset(); // engine stopped: the bridge frees what it holds
    CHECK(destroyed == 1);
    CHECK(rig.e->instrument(0, 3) == nullptr);
}

TEST_CASE("instrument: a replaced instrument is retired, freed by collect ≥ 2 blocks later", "[engine][plugin]")
{
    Rig rig;
    int destroyed = 0;
    rig.plugin(0);
    auto* a = new MockInstrument(0.25f, &destroyed);
    auto* b = new MockInstrument(0.5f, &destroyed);
    REQUIRE(rig.bridge->installRaw(InstallKind::Instrument, 0, 0, a, &destroyMock));
    rig.note(0, 100);
    rig.block();
    CHECK(a->held);
    REQUIRE(rig.bridge->installRaw(InstallKind::Instrument, 0, 0, b, &destroyMock));
    rig.block();
    CHECK(rig.e->sources().instrument(0) == b);
    CHECK(rig.e->sources().fadingInstruments(0) == 0); // retired at once: it may not render again
    CHECK(rig.bridge->collect() == 0);                // the grace period
    rig.block();
    rig.block();
    CHECK(rig.bridge->collect() == 1);
    CHECK(destroyed == 1);

    // Invalid targets are retired, not installed.
    REQUIRE(rig.bridge->installRaw(InstallKind::Instrument, 0, 200, new MockInstrument(1.0f, &destroyed), &destroyMock));
    for (int k = 0; k < 3; ++k)
        rig.block();
    rig.bridge->collect();
    CHECK(destroyed == 2);
}

TEST_CASE("instrument: at a scene switch the outgoing scene's instrument fades instead of choking",
          "[engine][plugin][scene]")
{
    Rig rig;
    rig.plugin(0);
    rig.e->router().setTrackParam(1, 0, engine::notes::TrackField::Type, static_cast<float>(model::TrackType::Plugin));
    auto* a = new MockInstrument(0.25f);
    auto* b = new MockInstrument(0.5f);
    a->tailBlocks = 6;
    REQUIRE(rig.bridge->installRaw(InstallKind::Instrument, 0, 0, a, &destroyMock));
    REQUIRE(rig.bridge->installRaw(InstallKind::Instrument, 1, 0, b, &destroyMock));
    rig.note(0, 100);
    rig.block();
    CHECK(rig.e->sources().instrument(0) == a);
    CHECK(a->held);

    REQUIRE(rig.bridge->post(engine::bridge::SwitchMsg {engine::bridge::SwitchOp::Request, 1, 0}));
    for (int k = 0; k < 4 && rig.e->currentScene() != 1; ++k)
        rig.block();
    REQUIRE(rig.e->currentScene() == 1);
    CHECK(rig.e->sources().instrument(0) == b);
    CHECK(a->allOffs == 1);
    CHECK_FALSE(a->held);
    CHECK(rig.e->sources().fadingInstruments(0) == 1);
    CHECK(rig.block() > 0.0f); // the tail of `a` still sounds
    for (int k = 0; k < 8; ++k)
        rig.block();
    CHECK(rig.e->sources().fadingInstruments(0) == 0);
    CHECK(rig.block() == 0.0f);

    // Back to scene 1 with a note on `b`, then replace scene 1's `a` slot: removed from the fades too.
    rig.note(0, 100);
    rig.block();
    CHECK(b->held);
    CHECK(a->ons == 1);
}

TEST_CASE("instrument: a fade pushed out by newer ones is told it is dropped", "[engine][plugin][scene]")
{
    Rig rig;
    rig.plugin(0);
    std::array<MockInstrument*, 4> inst{};
    for (int s = 0; s < 4; ++s)
    {
        rig.e->router().setTrackParam(s, 0, engine::notes::TrackField::Type,
                                      static_cast<float>(model::TrackType::Plugin));
        inst[static_cast<std::size_t>(s)] = new MockInstrument(0.25f);
        inst[static_cast<std::size_t>(s)]->tailBlocks = 1000; // still ringing at every switch below
        REQUIRE(rig.bridge->installRaw(InstallKind::Instrument, s, 0, inst[static_cast<std::size_t>(s)], &destroyMock));
    }
    for (int s = 0; s < 4; ++s)
    {
        if (s > 0)
        {
            REQUIRE(rig.bridge->post(
                engine::bridge::SwitchMsg{engine::bridge::SwitchOp::Request, static_cast<std::uint8_t>(s), 0}));
            for (int k = 0; k < 4 && rig.e->currentScene() != s; ++k)
                rig.block();
            REQUIRE(rig.e->currentScene() == s);
        }
        rig.note(0, 100);
        rig.block();
        REQUIRE(inst[static_cast<std::size_t>(s)]->held);
    }
    // Scenes 1 and 2 still fade; scene 0's instrument, pushed out by the third switch, was told and renders no more.
    CHECK(rig.e->sources().fadingInstruments(0) == 2);
    CHECK(inst[0]->drops == 1);
    CHECK(inst[1]->drops == 0);
    CHECK(inst[2]->drops == 0);
    CHECK(inst[3]->drops == 0);
    const int renders = inst[0]->renders;
    for (int k = 0; k < 4; ++k)
        rig.block();
    CHECK(inst[0]->renders == renders);
}

// Fork, tracker-first M3 (DESIGN-v2 §2): the instrument pool's PLUGIN instruments. Installed per pool slot through the
// bridge; a note on any track whose INSTRUMENT lock names the slot plays it; its audio is heard on its OUTPUT TRACK;
// each track stays one channel for the tracker's notes (a new one releases the last); live notes keep their own Off.
TEST_CASE("instrument: a pool PLUGIN instrument takes notes from any track and plays on its OUTPUT TRACK",
          "[engine][plugin][trk]")
{
    using engine::notes::NoteEvent;
    using engine::notes::NoteKind;
    Rig rig;
    int destroyed = 0;
    auto* inst = new MockInstrument(0.25f, &destroyed);
    REQUIRE(rig.bridge->installRaw(InstallKind::PoolPlugin, 0, 5, inst, &destroyMock));
    auto settings = std::make_unique<engine::voice::PoolSettings>();
    settings->outputTrack = 7;
    REQUIRE(rig.bridge->install(InstallKind::PoolSettings, 0, 5, std::move(settings)));
    rig.block();
    auto& bank = rig.e->sources();
    REQUIRE(bank.poolPlugin(5) == inst);

    std::array<float, model::kLockSlotCount> values {};
    values[static_cast<std::size_t>(model::LockSlot::Instrument)] = 5.0f;
    engine::notes::LockSet locks;
    locks.mask = std::uint64_t {1} << static_cast<int>(model::LockSlot::Instrument);
    locks.values = values.data();
    auto on = [&](int track, int semis, std::int32_t id = engine::notes::kNoNote) {
        NoteEvent n;
        n.track = static_cast<std::uint8_t>(track);
        n.kind = NoteKind::On;
        n.velocity = 100;
        n.semitones = static_cast<std::int8_t>(semis);
        n.noteId = id;
        n.source = id == engine::notes::kNoNote ? engine::notes::NoteSource::Sequencer : engine::notes::NoteSource::Pad;
        n.locks = &locks;
        bank.push(n);
    };

    // A tracker note on track 3 (a SAMPLE track) plays the plug-in; it is heard on track 8 (index 7), not track 4.
    on(3, 4);
    CHECK(inst->ons == 1);
    CHECK(inst->held);
    const std::int32_t first = inst->noteId;
    CHECK(first != engine::notes::kNoNote);
    std::array<float, engine::kBlockFrames> l {}, r {};
    CHECK(bank.render(7, nullptr, 0, l.data(), r.data()));
    CHECK(l[0] == Catch::Approx(0.25f));
    CHECK(bank.sounding(7));
    CHECK_FALSE(bank.render(3, nullptr, 0, l.data(), r.data()));

    // The next tracker note on track 3 releases the one before (one channel per track), then plays.
    on(3, 7);
    CHECK(inst->offs == 1);
    CHECK(inst->ons == 2);
    CHECK(inst->noteId != first);
    // OFF on the track ends it.
    NoteEvent off;
    off.track = 3;
    off.kind = NoteKind::AllOff;
    bank.push(off);
    CHECK(inst->offs == 2);
    CHECK_FALSE(inst->held);

    // A live pad note (paired by noteId) on another track: its own Off reaches the plug-in.
    on(10, 0, 42);
    CHECK(inst->noteId == 42);
    NoteEvent padOff;
    padOff.track = 10;
    padOff.kind = NoteKind::Off;
    padOff.noteId = 42;
    bank.push(padOff);
    CHECK(inst->offs == 3);

    // A note without the lock (or naming a slot with no plug-in) does not reach it.
    NoteEvent plain;
    plain.track = 3;
    plain.kind = NoteKind::On;
    plain.velocity = 100;
    bank.push(plain);
    values[static_cast<std::size_t>(model::LockSlot::Instrument)] = 6.0f;
    on(3, 0);
    CHECK(inst->ons == 3);

    // Removed through the bridge: the engine lets go, collect frees it.
    REQUIRE(rig.bridge->installRaw(InstallKind::PoolPlugin, 0, 5, nullptr, nullptr));
    rig.block();
    CHECK(bank.poolPlugin(5) == nullptr);
    rig.block();
    rig.block();
    rig.bridge->collect();
    CHECK(destroyed == 1);
}

TEST_CASE("instrument: chord voices reach a pool PLUGIN as separate notes; a voice's Off ends only it",
          "[engine][plugin][trk][chord]")
{
    using engine::notes::NoteEvent;
    using engine::notes::NoteKind;
    struct Chord final : engine::sources::InstrumentSource
    {
        void push(const NoteEvent& e) noexcept override
        {
            if (e.kind == NoteKind::On)
                ons.push_back(e.noteId);
            else if (e.kind == NoteKind::Off)
                offs.push_back(e.noteId);
        }
        void allNotesOff(int) noexcept override {}
        bool render(const engine::BlockContext&, float*, float*) noexcept override { return false; }
        bool sounding() const noexcept override { return false; }
        void drop(const engine::BlockContext&) noexcept override {}
        std::vector<std::int32_t> ons, offs;
    };
    Rig rig;
    auto* inst = new Chord;
    REQUIRE(rig.bridge->installRaw(InstallKind::PoolPlugin, 0, 5, inst, [](const void* p) noexcept { delete static_cast<const Chord*>(p); }));
    rig.block();
    auto& bank = rig.e->sources();
    std::array<float, model::kLockSlotCount> values {};
    values[static_cast<std::size_t>(model::LockSlot::Instrument)] = 5.0f;
    engine::notes::LockSet locks;
    locks.mask = std::uint64_t {1} << static_cast<int>(model::LockSlot::Instrument);
    locks.values = values.data();
    auto on = [&](int voice, int semis) {
        NoteEvent n;
        n.track = 3;
        n.kind = NoteKind::On;
        n.velocity = 100;
        n.semitones = static_cast<std::int8_t>(semis);
        n.voice = static_cast<std::uint8_t>(voice);
        n.source = engine::notes::NoteSource::Sequencer;
        n.locks = &locks;
        bank.push(n);
    };
    on(0, 0);
    on(1, 4);
    on(2, 7);
    REQUIRE(inst->ons.size() == 3);
    CHECK(inst->offs.empty()); // a chord: no voice ends another
    CHECK(inst->ons[0] != inst->ons[1]);
    CHECK(inst->ons[1] != inst->ons[2]);

    NoteEvent off;
    off.track = 3;
    off.kind = NoteKind::Off;
    off.voice = 1;
    off.source = engine::notes::NoteSource::Sequencer;
    bank.push(off);
    REQUIRE(inst->offs.size() == 1);
    CHECK(inst->offs[0] == inst->ons[1]);

    on(2, 9); // a new note in column 3 ends only its own earlier note
    REQUIRE(inst->offs.size() == 2);
    CHECK(inst->offs[1] == inst->ons[2]);

    NoteEvent all;
    all.track = 3;
    all.kind = NoteKind::AllOff;
    bank.push(all);
    CHECK(inst->offs.size() == 4); // voice 0 and the new voice 2 note
}

TEST_CASE("instrument: a song note on a PLUGIN slot whose phrase has 3 columns reaches the plug-in as 3 notes, key-tracked, "
          "and a song OFF ends them all (B5)",
          "[engine][plugin][trk][chord][phrase]")
{
    using engine::notes::NoteEvent;
    using engine::notes::NoteKind;
    struct Chord final : engine::sources::InstrumentSource
    {
        void push(const NoteEvent& e) noexcept override
        {
            if (e.kind == NoteKind::On)
            {
                ons.push_back(e.semitones);
                held.push_back(e.noteId);
            }
            else if (e.kind == NoteKind::Off)
                held.erase(std::remove(held.begin(), held.end(), e.noteId), held.end());
        }
        void allNotesOff(int) noexcept override { held.clear(); }
        bool render(const engine::BlockContext&, float*, float*) noexcept override { return false; }
        bool sounding() const noexcept override { return false; }
        void drop(const engine::BlockContext&) noexcept override { held.clear(); }
        Chord()
        {
            ons.reserve(64);
            held.reserve(64);
        }
        std::vector<int> ons;
        std::vector<std::int32_t> held;
    };
    Rig rig;
    auto* inst = new Chord;
    REQUIRE(rig.bridge->installRaw(InstallKind::PoolPlugin, 0, 5, inst, [](const void* p) noexcept { delete static_cast<const Chord*>(p); }));
    // The phrase of slot 6 (index 5): one line, a major triad, played once, written around BASE C-4.
    auto ph = std::make_unique<engine::seq::PhraseImage>();
    ph->lines = 1;
    ph->lpb = 4;
    ph->loop = false;
    ph->columns = 3;
    ph->note[0][0] = 60;
    ph->note[1][0] = 64;
    ph->note[2][0] = 67;
    REQUIRE(rig.bridge->install(InstallKind::Phrase, 0, 5, std::move(ph)));
    model::TrackerSong song;
    song.patterns.resize(1);
    song.patterns[0].rows = 8;
    model::TrkCell on;
    on.track = 3;
    on.row = 0;
    on.note = 62; // D-4: the phrase transposes up two semitones
    on.instrument = 5;
    model::TrkCell off;
    off.track = 3;
    off.row = 4;
    off.note = model::trk::kNoteOff;
    song.patterns[0].cells = {on, off};
    song.order = {0};
    REQUIRE(rig.bridge->install(InstallKind::Song, 0, 0, engine::seq::buildSong(song)));
    for (int k = 0; k < 16; ++k)
        rig.block();
    REQUIRE(rig.bridge->transport(engine::TransportCmd::Play));
    for (int k = 0; k < 150 && inst->ons.size() < 3; ++k) // before the OFF row
        rig.block();
    REQUIRE(inst->ons.size() == 3);
    CHECK(inst->ons[0] == 2);
    CHECK(inst->ons[1] == 6);
    CHECK(inst->ons[2] == 9);
    CHECK(inst->held.size() == 3);
    for (int k = 0; k < 600; ++k) // past row 4: the song's OFF
        rig.block();
    CHECK(inst->ons.size() == 3);
    CHECK(inst->held.empty());
}

TEST_CASE("instrument: a sample instrument plays column 0 only (voice 1 starts no voice)", "[engine][trk][chord]")
{
    using engine::notes::NoteEvent;
    using engine::notes::NoteKind;
    voicetest::TestBuffer buf(voicetest::sine(44100, 220.0, voicetest::kRate, 0.5f));
    Rig rig;
    REQUIRE(rig.bridge->installPoolSample(0, buf.get()));
    rig.block();
    auto& bank = rig.e->sources();
    std::array<float, model::kLockSlotCount> values {};
    values[static_cast<std::size_t>(model::LockSlot::Instrument)] = 0.0f;
    engine::notes::LockSet locks;
    locks.mask = std::uint64_t {1} << static_cast<int>(model::LockSlot::Instrument);
    locks.values = values.data();
    NoteEvent n;
    n.track = 4;
    n.kind = NoteKind::On;
    n.velocity = 127;
    n.voice = 1;
    n.source = engine::notes::NoteSource::Sequencer;
    n.locks = &locks;
    bank.push(n);
    float peak = 0.0f;
    for (int i = 0; i < 4; ++i)
        peak = std::max(peak, rig.block());
    CHECK(peak == 0.0f);
    n.voice = 0;
    bank.push(n);
    peak = 0.0f;
    for (int i = 0; i < 4; ++i)
        peak = std::max(peak, rig.block());
    CHECK(peak > 0.0f);
}

namespace
{
// Counts the notes a pool plug-in holds: an On adds its id, an Off by id removes it.
struct HeldSynth final : engine::sources::InstrumentSource
{
    static constexpr int kMax = 64; // fixed: push runs on the audio thread (no allocation)
    void push(const engine::notes::NoteEvent& e) noexcept override
    {
        if (e.kind == engine::notes::NoteKind::On && n < kMax)
            ids[static_cast<std::size_t>(n++)] = e.noteId, ++ons;
        else if (e.kind == engine::notes::NoteKind::Off)
            for (int i = 0; i < n; ++i)
                if (ids[static_cast<std::size_t>(i)] == e.noteId)
                {
                    ids[static_cast<std::size_t>(i)] = ids[static_cast<std::size_t>(--n)];
                    break;
                }
    }
    void allNotesOff(int) noexcept override { n = 0; }
    bool render(const engine::BlockContext&, float*, float*) noexcept override { return false; }
    bool sounding() const noexcept override { return false; }
    void drop(const engine::BlockContext&) noexcept override {}
    std::array<std::int32_t, kMax> ids {};
    int n = 0; // held notes
    int ons = 0;
};

struct RouterSink
{
    engine::notes::NoteRouter& r;
    bool push(const engine::notes::NoteEvent& e) { return r.push(e); }
};
} // namespace

TEST_CASE("instrument: a looping 4-column phrase through the router holds at most one note per column on a pool PLUGIN",
          "[engine][plugin][trk][chord]")
{
    Rig rig;
    auto* synth = new HeldSynth;
    REQUIRE(rig.bridge->installRaw(InstallKind::PoolPlugin, 0, 5, synth,
                                   [](const void* p) noexcept { delete static_cast<const HeldSynth*>(p); }));
    rig.block();
    engine::seq::PhraseImage img;
    img.lines = 2;
    img.lpb = 4;
    img.columns = 4;
    for (int c = 0; c < 4; ++c)
        for (int l = 0; l < 2; ++l)
            img.note[static_cast<std::size_t>(c)][static_cast<std::size_t>(l)] = static_cast<std::int8_t>(60 + c * 3 + l);
    engine::seq::PhrasePlayer pp;
    pp.start(3, &img, 5, 60, 127, 0.0);
    RouterSink sink {rig.e->router()};
    const double perBlock = 0.125; // 64 frames; a line every 2 blocks
    for (int b = 0; b < 32; ++b)   // 16 lines = 8 passes
    {
        pp.process(b * perBlock, (b + 1) * perBlock, perBlock / engine::kBlockFrames, sink);
        rig.block();
        CHECK(synth->n <= 4);
    }
    CHECK(synth->ons == 64); // 4 columns x 16 lines
    CHECK(synth->n == 4);
    engine::notes::NoteEvent all;
    all.track = 3;
    all.kind = engine::notes::NoteKind::AllOff;
    all.source = engine::notes::NoteSource::Sequencer;
    rig.e->router().push(all);
    rig.block();
    CHECK(synth->n == 0); // nothing left hanging
}

TEST_CASE("instrument: a full live-note table ends the evicted note instead of dropping it", "[engine][plugin][trk]")
{
    Rig rig;
    auto* synth = new HeldSynth;
    REQUIRE(rig.bridge->installRaw(InstallKind::PoolPlugin, 0, 5, synth,
                                   [](const void* p) noexcept { delete static_cast<const HeldSynth*>(p); }));
    rig.block();
    auto& bank = rig.e->sources();
    std::array<float, model::kLockSlotCount> values {};
    values[static_cast<std::size_t>(model::LockSlot::Instrument)] = 5.0f;
    engine::notes::LockSet locks;
    locks.mask = std::uint64_t {1} << static_cast<int>(model::LockSlot::Instrument);
    locks.values = values.data();
    for (int i = 1; i <= 9; ++i) // 9 held pad notes on one track: the table holds 8
    {
        engine::notes::NoteEvent n;
        n.track = 2;
        n.kind = engine::notes::NoteKind::On;
        n.velocity = 100;
        n.noteId = i;
        n.source = engine::notes::NoteSource::Pad;
        n.locks = &locks;
        bank.push(n);
    }
    CHECK(synth->ons == 9);
    CHECK(synth->n == 8); // the evicted one got its Off
}

// Final review B, item 1: chord columns 2–4 must not hang on a pool plug-in when the phrase ends any other way than
// through its own OFF / a song OFF / STOP. The player keeps the voices > 0 it holds and ends them (Off per voice) when
// its run is replaced, stopped or reduced; a phrase that ends by itself keeps its last chord, like its last single
// note, until the next note / release ends it.
namespace
{
std::unique_ptr<engine::seq::PhraseImage> chordPhrase(int columns, bool loop)
{
    auto ph = std::make_unique<engine::seq::PhraseImage>();
    ph->lines = 1;
    ph->lpb = 4;
    ph->loop = loop;
    ph->columns = columns;
    for (int c = 0; c < columns; ++c)
        ph->note[static_cast<std::size_t>(c)][0] = static_cast<std::int8_t>(60 + 4 * c);
    return ph;
}

model::TrkCell songCell(int row, int note, int instrument, char fx = 0, int param = 0)
{
    model::TrkCell c;
    c.track = 3;
    c.row = static_cast<decltype(c.row)>(row);
    c.note = static_cast<decltype(c.note)>(note);
    c.instrument = static_cast<decltype(c.instrument)>(instrument);
    if (fx != 0)
    {
        c.fx1.command = static_cast<decltype(c.fx1.command)>(fx);
        c.fx1.param = static_cast<decltype(c.fx1.param)>(param);
    }
    return c;
}

// A pool plug-in on slot 6 (index 5) counting its held notes, the song (16 rows, track 3) installed and playing.
struct ChordSong
{
    Rig rig;
    HeldSynth* synth = new HeldSynth;
    ChordSong()
    {
        REQUIRE(rig.bridge->installRaw(InstallKind::PoolPlugin, 0, 5, synth,
                                       [](const void* p) noexcept { delete static_cast<const HeldSynth*>(p); }));
        rig.block();
    }
    void phrase(std::unique_ptr<engine::seq::PhraseImage> ph, int scene = 0)
    {
        REQUIRE(rig.bridge->install(InstallKind::Phrase, scene, 5, std::move(ph)));
        rig.block();
    }
    void play(std::vector<model::TrkCell> cells)
    {
        model::TrackerSong song;
        song.patterns.resize(1);
        song.patterns[0].rows = 16;
        song.patterns[0].cells = std::move(cells);
        song.order = {0};
        REQUIRE(rig.bridge->install(InstallKind::Song, 0, 0, engine::seq::buildSong(song)));
        for (int k = 0; k < 16; ++k)
            rig.block();
        REQUIRE(rig.bridge->transport(engine::TransportCmd::Play));
    }
    void blocks(int n)
    {
        for (int k = 0; k < n; ++k)
            rig.block();
    }
    // A row is ≈ 86 blocks (LPB 4, 120 BPM, 64 frames): past row r, before row r + 1.
    void toRow(int r) { blocks(86 * r + 43 - played_), played_ = 86 * r + 43; }
    // The column-1 note's own end (what the next note on voice 0 would do): a sequenced Off of voice 0.
    void endVoice0()
    {
        engine::notes::NoteEvent off;
        off.track = 3;
        off.kind = engine::notes::NoteKind::Off;
        off.source = engine::notes::NoteSource::Sequencer;
        REQUIRE(rig.e->router().push(off));
        rig.block();
    }
    int played_ = 0;
};
} // namespace

TEST_CASE("chord hang: the next song note on another slot ends a plug-in chord's columns 2-4", "[engine][plugin][trk][chord][hang]")
{
    ChordSong s;
    s.phrase(chordPhrase(3, true));
    s.play({songCell(0, 60, 5), songCell(4, 60, 6)}); // slot 7: empty, a plain hit
    s.toRow(2);
    CHECK(s.synth->n == 3);
    s.toRow(5);
    CHECK(s.synth->n == 0);
}

TEST_CASE("chord hang: a Z00 hit after a chord phrase leaves only its own note", "[engine][plugin][trk][chord][hang]")
{
    ChordSong s;
    s.phrase(chordPhrase(3, true));
    s.play({songCell(0, 60, 5), songCell(4, 62, 5, 'Z', 0)});
    s.toRow(2);
    CHECK(s.synth->n == 3);
    s.toRow(5);
    CHECK(s.synth->n == 1);
    s.endVoice0();
    CHECK(s.synth->n == 0);
}

TEST_CASE("chord hang: another phrase with fewer columns ends the old phrase's extra columns",
          "[engine][plugin][trk][chord][hang]")
{
    ChordSong s;
    s.phrase(chordPhrase(3, true));
    s.phrase(chordPhrase(1, true), 2); // Z02 = phrase 2 of the slot: one column
    s.play({songCell(0, 60, 5), songCell(4, 62, 5, 'Z', 2)});
    s.toRow(2);
    CHECK(s.synth->n == 3);
    s.toRow(5);
    CHECK(s.synth->n == 1);
    s.endVoice0();
    CHECK(s.synth->n == 0);
}

TEST_CASE("chord hang: a one-shot chord phrase keeps its last chord until the next song note ends it",
          "[engine][plugin][trk][chord][hang]")
{
    ChordSong s;
    s.phrase(chordPhrase(3, false));
    s.play({songCell(0, 60, 5), songCell(4, 62, 5, 'Z', 0)});
    s.toRow(2); // the phrase ended after its one line: the chord rings, as a single last note does
    CHECK(s.synth->n == 3);
    s.toRow(5);
    CHECK(s.synth->n == 1);
    s.endVoice0();
    CHECK(s.synth->n == 0);
}

TEST_CASE("chord hang: COLS reduced while the phrase plays ends the columns that went", "[engine][plugin][trk][chord][hang]")
{
    ChordSong s;
    s.phrase(chordPhrase(4, true));
    s.play({songCell(0, 60, 5)});
    s.toRow(2);
    CHECK(s.synth->n == 4);
    s.phrase(chordPhrase(2, true)); // the edit: a new image of the same phrase, 2 columns
    s.toRow(4);
    CHECK(s.synth->n == 2);
    s.endVoice0();
    CHECK(s.synth->n == 1); // column 2 is still a sounding column of the phrase
}

TEST_CASE("chord hang: PhrasePlayer replaced, stopped or retargeted to nothing ends columns 2-4",
          "[engine][plugin][trk][chord][hang]")
{
    Rig rig;
    auto* synth = new HeldSynth;
    REQUIRE(rig.bridge->installRaw(InstallKind::PoolPlugin, 0, 5, synth,
                                   [](const void* p) noexcept { delete static_cast<const HeldSynth*>(p); }));
    rig.block();
    const auto three = chordPhrase(3, true);
    const auto one = chordPhrase(1, true);
    RouterSink sink {rig.e->router()};
    const double perBlock = 0.125;
    double p = 0.0;
    engine::seq::PhrasePlayer pp;
    auto step = [&] {
        pp.process(p, p + perBlock, perBlock / engine::kBlockFrames, sink);
        p += perBlock;
        rig.block();
    };
    auto endVoice0 = [&] {
        engine::notes::NoteEvent off;
        off.track = 3;
        off.kind = engine::notes::NoteKind::Off;
        off.source = engine::notes::NoteSource::Sequencer;
        REQUIRE(rig.e->router().push(off));
        rig.block();
    };

    SECTION("replaced by a one-column phrase")
    {
        pp.start(3, three.get(), 5, 60, 127, p);
        step();
        CHECK(synth->n == 3);
        pp.start(3, one.get(), 5, 60, 127, p);
        step();
        CHECK(synth->n == 1);
    }
    SECTION("stopped")
    {
        pp.start(3, three.get(), 5, 60, 127, p);
        step();
        CHECK(synth->n == 3);
        pp.stop(3);
        step();
        CHECK(synth->n == 1); // column 1 is the caller's to end (its next note), as with one column
    }
    SECTION("retargeted to no image (the phrase went)")
    {
        pp.start(3, three.get(), 5, 60, 127, p);
        step();
        CHECK(synth->n == 3);
        pp.retarget(three.get(), nullptr);
        step();
        CHECK(synth->n == 1);
    }
    endVoice0();
    CHECK(synth->n == 0);
}

TEST_CASE("chord hang: a one-shot chord audition that ended by itself is ended by its release",
          "[engine][plugin][trk][chord][hang]")
{
    ChordSong s;
    s.phrase(chordPhrase(3, false));
    engine::notes::LiveNote n;
    n.track = 3;
    n.key = 60;
    n.velocity = 100;
    n.instrument = 5;
    n.phrase = engine::notes::LiveNote::kInstrumentPhrase;
    REQUIRE(s.rig.bridge->postNote(n));
    s.blocks(200); // the one line played, then the phrase ended (no loop)
    CHECK(s.synth->n == 3);
    n.velocity = 0; // the release
    REQUIRE(s.rig.bridge->postNote(n));
    s.blocks(4);
    CHECK(s.synth->n == 0);
}
