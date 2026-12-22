// Fork (0.10.0): the pool MIDI sender (engine/midi_rt/PoolMidiOut, design §6.2 / §6.2a): a MIDI slot's notes as wire
// messages — POLY per track, MONO per port / channel, the same key never twice, PROGRAM only when it differs, mutes,
// and no hanging note on any end path. The scheduler's collected messages (before endBlock) are the "wire".
#include "engine/midi_rt/OutScheduler.h"
#include "engine/midi_rt/PoolMidiOut.h"
#include "engine/seq/TrackerPlayer.h"
#include "model/TrackerSong.h"
#include "model/Enums.h"

#include <catch_amalgamated.hpp>

#include <algorithm>
#include <array>
#include <cmath>
#include <map>
#include <memory>
#include <tuple>
#include <vector>

using engine::midi_rt::OutScheduler;
using engine::midi_rt::PoolMidiLookup;
using engine::midi_rt::PoolMidiOut;
using engine::notes::LockSet;
using engine::notes::NoteEvent;
using engine::notes::NoteKind;
using engine::notes::NoteSource;

namespace
{
struct Msg
{
    int port = 0, frame = 0;
    std::uint8_t b0 = 0, b1 = 0, b2 = 0;
    bool operator== (const Msg&) const = default;
};

constexpr int kInstr = static_cast<int>(model::LockSlot::Instrument);

struct Rig
{
    std::array<engine::voice::PoolSettings, 8> pool {};
    std::array<std::array<float, 64>, 8> values {};
    std::array<LockSet, 8> locks {};
    OutScheduler sched;
    PoolMidiOut out;
    std::int64_t block = 0;
    std::uint16_t muted = 0;
    std::vector<NoteEvent> events;
    std::vector<Msg> wire;
    int ons = 0, offs = 0;

    Rig()
    {
        for (int i = 0; i < 8; ++i)
        {
            values[static_cast<std::size_t>(i)][kInstr] = static_cast<float>(i);
            locks[static_cast<std::size_t>(i)] = LockSet {std::uint64_t {1} << kInstr, values[static_cast<std::size_t>(i)].data(), nullptr};
        }
    }
    engine::voice::PoolMidi& midi(int i, int channel = 0, bool mono = false)
    {
        auto& m = pool[static_cast<std::size_t>(i)].midi;
        m.on = true;
        m.portMask = 1;
        m.channel = static_cast<std::uint8_t>(channel);
        m.mono = mono;
        return m;
    }
    PoolMidiLookup lookup() const { return PoolMidiLookup {pool.data(), static_cast<int>(pool.size())}; }
    NoteEvent on(int track, int instrument, int note, int vel = 100, int frame = 0,
                 NoteSource src = NoteSource::Sequencer)
    {
        NoteEvent e {};
        e.track = static_cast<std::uint8_t>(track);
        e.kind = NoteKind::On;
        e.source = src;
        e.velocity = static_cast<std::uint8_t>(vel);
        e.semitones = static_cast<std::int8_t>(note - 60);
        e.key = static_cast<std::uint8_t>(note);
        e.frame = static_cast<std::uint8_t>(frame);
        e.noteId = ++nextId;
        e.locks = &locks[static_cast<std::size_t>(instrument)];
        events.push_back(e);
        return e;
    }
    void kind(int track, NoteKind k, std::int32_t noteId = engine::notes::kNoNote, int frame = 0)
    {
        NoteEvent e {};
        e.track = static_cast<std::uint8_t>(track);
        e.kind = k;
        e.noteId = noteId;
        e.frame = static_cast<std::uint8_t>(frame);
        e.source = NoteSource::Sequencer;
        events.push_back(e);
    }
    // One block: the queued events through the sender; the messages collected → wire (counted).
    void run()
    {
        sched.beginBlock(block);
        out.process(events, lookup(), muted, block, sched);
        collect();
    }
    // One block whose scheduler is already full (1024 messages on port 1): every message the sender tries is refused.
    void runFull()
    {
        sched.beginBlock(block);
        for (int i = 0; i < OutScheduler::kMaxBlockEvents; ++i)
            sched.cc(1, 0, 1, 0, block);
        out.process(events, lookup(), muted, block, sched);
        collect();
    }
    void collect()
    {
        wire.clear();
        for (int i = 0; i < sched.pendingCount(); ++i)
        {
            const auto& e = sched.pendingBegin()[i];
            Msg m {e.port, static_cast<int>(e.frame - block), e.bytes[0], e.bytes[1], e.bytes[2]};
            if (e.port == 1 && (m.b0 & 0xF0) == 0xB0)
                continue; // runFull's filler
            wire.push_back(m);
            if ((m.b0 & 0xF0) == 0x90)
                ++ons;
            if ((m.b0 & 0xF0) == 0x80)
                ++offs;
        }
        sched.endBlock();
        events.clear();
        block += engine::kBlockFrames;
    }
    std::int32_t nextId = 0;
};

Msg noteOn(int ch, int key, int vel, int frame = 0) { return {0, frame, static_cast<std::uint8_t>(0x90 | ch), static_cast<std::uint8_t>(key), static_cast<std::uint8_t>(vel)}; }
Msg noteOff(int ch, int key, int frame = 0) { return {0, frame, static_cast<std::uint8_t>(0x80 | ch), static_cast<std::uint8_t>(key), 0}; }
} // namespace

TEST_CASE("poolmidi: poly notes on two tracks overlap", "[poolmidi]")
{
    Rig r;
    r.midi(1);
    r.on(0, 1, 60);
    r.on(1, 1, 64);
    r.run();
    CHECK(r.wire == std::vector<Msg> {noteOn(0, 60, 100), noteOn(0, 64, 100)});
    CHECK(r.out.heldCount() == 2);
}

TEST_CASE("poolmidi: poly: the next note on the same track offs the previous one", "[poolmidi]")
{
    Rig r;
    r.midi(1);
    r.on(0, 1, 60);
    r.run();
    r.on(0, 1, 62, 90, 5);
    r.run();
    CHECK(r.wire == std::vector<Msg> {noteOff(0, 60, 5), noteOn(0, 62, 90, 5)});
    CHECK(r.out.heldCount() == 1);
}

TEST_CASE("poolmidi: mono slot: second note offs the first", "[poolmidi]")
{
    Rig r;
    r.midi(1, 0, true);
    r.on(0, 1, 60);
    r.on(1, 1, 67, 100, 10);
    r.run();
    CHECK(r.wire == std::vector<Msg> {noteOn(0, 60, 100), noteOff(0, 60, 10), noteOn(0, 67, 100, 10)});
    CHECK(r.out.heldCount() == 1);
}

TEST_CASE("poolmidi: mono shares a channel across slots", "[poolmidi]")
{
    Rig r;
    r.midi(1, 3);           // POLY slot on channel 4
    r.midi(2, 3, true);     // MONO slot on the same channel: one voice on that port / channel
    r.on(0, 1, 60);
    r.run();
    r.on(1, 2, 48, 80, 3);
    r.run();
    CHECK(r.wire == std::vector<Msg> {noteOff(3, 60, 3), noteOn(3, 48, 80, 3)});
    CHECK(r.out.heldCount() == 1);
}

TEST_CASE("poolmidi: same key re-sent gets an Off first", "[poolmidi]")
{
    Rig r;
    r.midi(1);
    r.on(0, 1, 60);
    r.on(1, 1, 60, 70, 2);
    r.run();
    CHECK(r.wire == std::vector<Msg> {noteOn(0, 60, 100), noteOff(0, 60, 2), noteOn(0, 60, 70, 2)});
    CHECK(r.out.heldCount() == 1);
}

TEST_CASE("poolmidi: transpose and channel", "[poolmidi]")
{
    Rig r;
    r.midi(1, 9).transpose = 12; // CH 10
    r.on(0, 1, 60, 99);
    r.run();
    CHECK(r.wire == std::vector<Msg> {{0, 0, 0x99, 72, 99}});
    r.midi(2, 0).transpose = 48; // clamped to 127
    r.on(1, 2, 100);
    r.run();
    CHECK(r.wire == std::vector<Msg> {noteOn(0, 127, 100)});
}

TEST_CASE("poolmidi: ports follow the slot's mask (DIN, USB, BOTH)", "[poolmidi]")
{
    Rig r;
    r.out.setPorts(1u << 0, 1u << 3); // DIN = hub port 0, USB = hub port 3
    r.midi(1).portMask = 3;
    r.on(0, 1, 60);
    r.run();
    REQUIRE(r.wire.size() == 2);
    CHECK(r.wire[0].port == 0);
    CHECK(r.wire[1].port == 3);
    r.kind(0, NoteKind::AllOff);
    r.run();
    REQUIRE(r.wire.size() == 2);
    CHECK(r.wire[0].port + r.wire[1].port == 3);
    CHECK(r.out.heldCount() == 0);
}

TEST_CASE("poolmidi: a host-port slot (0.10.0 A7b) sends to its hostMask only, beside DIN / USB when both are set",
          "[poolmidi]")
{
    Rig r;
    r.out.setPorts(1u << 0, 1u << 1);
    auto& m = r.midi(1);
    m.portMask = 0;
    m.hostMask = 1u << 6;
    CHECK(r.out.ports(m) == 1u << 6);
    r.on(0, 1, 60);
    r.run();
    REQUIRE(r.wire.size() == 1);
    CHECK(r.wire[0].port == 6);
    m.hostMask = 0; // unplugged: no port at all
    CHECK(r.out.ports(m) == 0u);
    r.on(0, 1, 62);
    r.run();
    CHECK(r.wire == std::vector<Msg> {{6, 0, 0x80, 60, 0}}); // only the Off of what it held (at its stored port)
    CHECK(r.out.heldCount() == 0);
    m.portMask = 1;
    m.hostMask = 1u << 2;
    CHECK(r.out.ports(m) == ((1u << 0) | (1u << 2)));
}

TEST_CASE("poolmidi: program only when it differs", "[poolmidi]")
{
    Rig r;
    r.midi(1).program = 5;
    r.midi(2).program = 9;
    r.midi(3).program = -1; // never sends a program
    auto& b = r.pool[1].midi;
    b.bankMsb = 2;
    r.on(0, 1, 60);
    r.run();
    CHECK(r.wire == std::vector<Msg> {{0, 0, 0xB0, 0, 2}, {0, 0, 0xC0, 5, 0}, noteOn(0, 60, 100)});
    r.on(0, 1, 61);
    r.run();
    CHECK(r.wire == std::vector<Msg> {noteOff(0, 60), noteOn(0, 61, 100)}); // same program: none
    r.on(0, 2, 62);
    r.run();
    CHECK(r.wire == std::vector<Msg> {noteOff(0, 61), {0, 0, 0xC0, 9, 0}, noteOn(0, 62, 100)});
    r.on(0, 3, 63);
    r.run();
    CHECK(r.wire == std::vector<Msg> {noteOff(0, 62), noteOn(0, 63, 100)});
    r.on(0, 1, 64);
    r.run();
    CHECK(r.wire == std::vector<Msg> {noteOff(0, 63), {0, 0, 0xB0, 0, 2}, {0, 0, 0xC0, 5, 0}, noteOn(0, 64, 100)});
}

TEST_CASE("poolmidi: PLAY start sends every slot's program, bank first", "[poolmidi]")
{
    Rig r;
    r.midi(1, 0).program = 5;
    r.pool[1].midi.bankLsb = 7;
    r.midi(2, 1).program = 9;
    r.midi(3, 2); // no program
    r.sched.beginBlock(r.block);
    r.out.playStarted(r.lookup(), r.block, r.sched);
    r.collect();
    CHECK(r.wire == std::vector<Msg> {{0, 0, 0xB0, 32, 7}, {0, 0, 0xC0, 5, 0}, {0, 0, 0xC1, 9, 0}});
    r.on(0, 1, 60); // the cache knows it: no program before the note
    r.run();
    CHECK(r.wire == std::vector<Msg> {noteOn(0, 60, 100)});
}

TEST_CASE("poolmidi: mute drops On and offs held", "[poolmidi]")
{
    Rig r;
    r.midi(1);
    r.on(0, 1, 60);
    r.on(1, 1, 64);
    r.run();
    r.muted = 1u << 0;
    r.on(0, 1, 62);
    r.run();
    CHECK(r.wire == std::vector<Msg> {noteOff(0, 60)});
    CHECK(r.out.heldCount() == 1); // track 2's note plays on
}

TEST_CASE("poolmidi: pad notes hold until their own Off", "[poolmidi]")
{
    Rig r;
    r.midi(1);
    const auto a = r.on(0, 1, 60, 100, 0, NoteSource::Pad);
    const auto b = r.on(0, 1, 64, 100, 0, NoteSource::Pad); // a chord on the pads of one track
    r.run();
    CHECK(r.out.heldCount() == 2);
    r.kind(0, NoteKind::Off, a.noteId, 4);
    r.run();
    CHECK(r.wire == std::vector<Msg> {noteOff(0, 60, 4)});
    r.kind(0, NoteKind::Off, b.noteId);
    r.run();
    CHECK(r.wire == std::vector<Msg> {noteOff(0, 64)});
    CHECK(r.out.heldCount() == 0);
}

TEST_CASE("poolmidi: a sample slot's note sends nothing", "[poolmidi]")
{
    Rig r;
    r.on(0, 1, 60); // slot 1 is not MIDI
    NoteEvent plain {};
    plain.kind = NoteKind::On;
    plain.velocity = 100;
    r.events.push_back(plain); // no INSTRUMENT lock
    r.run();
    CHECK(r.wire.empty());
    CHECK(r.out.heldCount() == 0);
}

TEST_CASE("poolmidi: a full held table offs the oldest note, never drops it", "[poolmidi]")
{
    Rig r;
    r.midi(1);
    for (int ch = 0; ch < 2; ++ch)
        for (int k = 0; k < 64; ++k)
        {
            r.pool[1].midi.channel = static_cast<std::uint8_t>(ch);
            r.on(k % 16, 1, k, 100, 0, NoteSource::Pad);
            r.run();
        }
    CHECK(r.out.heldCount() == PoolMidiOut::kMaxHeld);
    r.pool[1].midi.channel = 2;
    r.on(0, 1, 60, 100, 0, NoteSource::Pad);
    r.run();
    CHECK(r.wire == std::vector<Msg> {noteOff(0, 0), noteOn(2, 60, 100)});
    CHECK(r.out.heldCount() == PoolMidiOut::kMaxHeld);
}

TEST_CASE("poolmidi: an Off refused by a full block is sent in the next one", "[poolmidi]")
{
    Rig r;
    r.midi(1);
    r.on(0, 1, 60);
    r.run();
    r.sched.beginBlock(r.block);
    for (int i = 0; i < OutScheduler::kMaxBlockEvents; ++i)
        r.sched.cc(1, 0, 1, 0, r.block); // the block is full
    r.out.allOff(r.block, r.sched);
    CHECK(r.out.heldCount() == 1); // not forgotten
    r.collect();
    r.run(); // the next block retries
    CHECK(r.wire == std::vector<Msg> {noteOff(0, 60)});
    CHECK(r.out.heldCount() == 0);
}

TEST_CASE("poolmidi: no hanging notes", "[poolmidi]")
{
    enum class End { Stop, Off, Cut, NextNote, NextSampleNote, Mute, SlotChanged, ProjectLoad };
    const auto end = GENERATE(End::Stop, End::Off, End::Cut, End::NextNote, End::NextSampleNote, End::Mute,
                              End::SlotChanged, End::ProjectLoad);
    Rig r;
    r.midi(1).program = 3;
    r.midi(2, 5, true);
    r.on(0, 1, 60);
    r.on(1, 2, 40, 100, 1); // a MONO slot on another track
    r.on(3, 2, 41, 100, 2); // MONO: offs 40
    r.run();
    REQUIRE(r.out.heldCount() == 2);
    switch (end)
    {
        case End::Stop:
        case End::ProjectLoad:
            r.sched.beginBlock(r.block);
            r.out.allOff(r.block, r.sched);
            r.collect();
            break;
        case End::Off:
            r.kind(0, NoteKind::AllOff);
            r.kind(3, NoteKind::AllOff);
            r.run();
            break;
        case End::Cut:
            r.kind(0, NoteKind::Choke);
            r.kind(3, NoteKind::Choke);
            r.run();
            break;
        case End::NextNote:
            r.on(0, 1, 70);
            r.on(3, 1, 71);
            r.run();
            r.kind(0, NoteKind::AllOff);
            r.kind(3, NoteKind::AllOff);
            r.run();
            break;
        case End::NextSampleNote: // the track's next note plays a sample slot (slot 0 is not MIDI) / no instrument
        {
            r.on(0, 0, 70);
            NoteEvent plain {};
            plain.track = 3;
            plain.kind = NoteKind::On;
            plain.source = NoteSource::Sequencer;
            plain.velocity = 100;
            r.events.push_back(plain);
            r.run();
            break;
        }
        case End::Mute:
            r.muted = 0xFFFF;
            r.run();
            break;
        case End::SlotChanged:
            r.pool[1].midi.channel = 9; // a new address: the Offs go to the old one
            r.pool[2] = {};             // removed
            r.sched.beginBlock(r.block);
            r.out.slotChanged(1, r.block, r.sched);
            r.out.slotChanged(2, r.block, r.sched);
            r.collect();
            CHECK(std::find(r.wire.begin(), r.wire.end(), noteOff(0, 60)) != r.wire.end());
            CHECK(std::find(r.wire.begin(), r.wire.end(), noteOff(5, 41)) != r.wire.end());
            break;
    }
    CHECK(r.out.heldCount() == 0);
    CHECK(r.offs == r.ons);
}

TEST_CASE("poolmidi: a sample note on the track ends its MIDI note, same frame", "[poolmidi]")
{
    Rig r;
    r.midi(1);
    r.on(0, 1, 60);
    r.run();
    r.on(0, 0, 62, 100, 7); // slot 0: a sample
    r.run();
    CHECK(r.wire == std::vector<Msg> {noteOff(0, 60, 7)});
    CHECK(r.out.heldCount() == 0);
}

TEST_CASE("poolmidi: a refused same-key Off holds the new On back (Off then On, next block)", "[poolmidi]")
{
    Rig r;
    r.midi(1);
    r.on(0, 1, 60, 100, 0, NoteSource::Pad);
    r.run();
    r.on(1, 1, 60, 80, 0, NoteSource::Pad); // the same key, the block full
    r.runFull();
    CHECK(r.wire.empty());
    r.run();
    CHECK(r.wire == std::vector<Msg> {noteOff(0, 60), noteOn(0, 60, 80)});
    r.run();
    CHECK(r.wire.empty()); // nothing cuts the new note afterwards
    CHECK(r.out.heldCount() == 1);
}

TEST_CASE("poolmidi: a refused PROGRAM holds its note back (program then On, next block)", "[poolmidi]")
{
    Rig r;
    r.midi(1).program = 5;
    r.on(0, 1, 60);
    r.runFull();
    CHECK(r.wire.empty());
    r.run();
    CHECK(r.wire == std::vector<Msg> {{0, 0, 0xC0, 5, 0}, noteOn(0, 60, 100)});
    CHECK(r.out.heldCount() == 1);
    r.kind(0, NoteKind::AllOff);
    r.run();
    CHECK(r.wire == std::vector<Msg> {noteOff(0, 60)});
    CHECK(r.ons == r.offs);
}

TEST_CASE("poolmidi: a held-back note ended before it went out sends no Off", "[poolmidi]")
{
    Rig r;
    r.midi(1).program = 5;
    r.on(0, 1, 60);
    r.runFull(); // held back
    r.sched.beginBlock(r.block);
    r.out.allOff(r.block, r.sched); // STOP before the next block's retry
    r.collect();
    CHECK(r.wire.empty());
    CHECK(r.out.heldCount() == 0);
    r.run();
    CHECK(r.wire.empty());
}

// ---- SEND EARLY (task A4, design §6.3): song notes carry their row's time and end in row order ----
namespace
{
using engine::notes::SongLane;
NoteEvent& timed(Rig& r, double songTime, SongLane lane)
{
    r.events.back().songTime = songTime;
    r.events.back().lane = lane;
    return r.events.back();
}
} // namespace

TEST_CASE("poolmidi: SEND EARLY — an early note is not ended by an earlier row's event sent after it", "[poolmidi][early]")
{
    Rig r;
    r.midi(1);
    r.on(0, 1, 62, 100, 3); // row at 2.0, sent early
    timed(r, 2.0, SongLane::Early);
    r.on(0, 0, 60, 100, 9); // the row before (a sample, at 1.75) plays after it
    timed(r, 1.75, SongLane::OnTime);
    r.kind(0, NoteKind::AllOff, engine::notes::kNoNote, 10); // an OFF of an earlier row (1.5)
    timed(r, 1.5, SongLane::OnTime);
    r.run();
    CHECK(r.wire == std::vector<Msg> {noteOn(0, 62, 100, 3)});
    r.on(0, 1, 62, 100, 5); // its Shadow at its row: ends nothing of its own, sends nothing
    timed(r, 2.0, SongLane::Shadow);
    r.run();
    CHECK(r.wire.empty());
    CHECK(r.out.heldCount() == 1);
    r.kind(0, NoteKind::Off, engine::notes::kNoNote, 7); // the next row's end, sent early
    timed(r, 2.25, SongLane::Early);
    r.run();
    CHECK(r.wire == std::vector<Msg> {noteOff(0, 62, 7)});
}

TEST_CASE("poolmidi: SEND EARLY — an early note's On ends the previous early note; an on-time note waits for its row",
          "[poolmidi][early]")
{
    Rig r;
    r.midi(1);
    r.midi(2, 3); // an on-time MIDI slot (SEND EARLY 0) on channel 4
    r.on(0, 2, 50);
    timed(r, 1.0, SongLane::OnTime);
    r.run();
    r.on(0, 1, 62, 100, 4); // the row after next (1.5), sent early: the on-time note of 1.0 is not its business
    timed(r, 1.5, SongLane::Early);
    r.run();
    CHECK(r.wire == std::vector<Msg> {noteOn(0, 62, 100, 4)});
    r.on(0, 0, 40, 100, 2); // row 1.25 (a sample) at its time: ends 1.0's note, not 1.5's
    timed(r, 1.25, SongLane::OnTime);
    r.run();
    CHECK(r.wire == std::vector<Msg> {noteOff(3, 50, 2)});
    r.on(0, 1, 64, 100, 1); // row 1.75 sent early: ends 1.5's
    timed(r, 1.75, SongLane::Early);
    r.run();
    CHECK(r.wire == std::vector<Msg> {noteOff(0, 62, 1), noteOn(0, 64, 100, 1)});
}

TEST_CASE("poolmidi: SEND EARLY — a Cancel ends the notes sent early for that row and later, at once", "[poolmidi][early]")
{
    Rig r;
    r.midi(1);
    r.on(0, 1, 60);
    timed(r, 1.0, SongLane::Early);
    r.run();
    r.on(0, 1, 62, 100, 2); // a phrase line after it, same row's phrase (1.0 + an eighth)
    timed(r, 1.125, SongLane::Early);
    r.run();
    r.on(1, 1, 70);
    timed(r, 1.0, SongLane::Early); // another track: not cancelled
    r.run();
    REQUIRE(r.out.heldCount() == 2);
    r.kind(0, NoteKind::AllOff, engine::notes::kNoNote, 0);
    timed(r, 1.125, SongLane::Cancel);
    r.run();
    CHECK(r.wire == std::vector<Msg> {noteOff(0, 62)});
    CHECK(r.out.heldCount() == 1);
    // STOP still ends everything.
    r.sched.beginBlock(r.block);
    r.out.allOff(r.block, r.sched);
    r.collect();
    CHECK(r.out.heldCount() == 0);
    CHECK(r.offs == r.ons);
}

TEST_CASE("poolmidi: a song time that goes back (a locate under sync) still ends an on-time held note", "[poolmidi][early]")
{
    Rig r;
    r.midi(1);
    r.on(0, 1, 60);
    timed(r, 5.0, SongLane::OnTime);
    r.on(1, 1, 64);
    timed(r, 5.0, SongLane::OnTime);
    r.run();
    r.on(0, 1, 62, 100, 3); // the transport went back: the next note's row time is smaller
    timed(r, 1.0, SongLane::OnTime);
    r.kind(1, NoteKind::AllOff, engine::notes::kNoNote, 4); // an OFF, likewise
    timed(r, 1.0, SongLane::OnTime);
    r.run();
    CHECK(r.wire == std::vector<Msg> {noteOff(0, 60, 3), noteOn(0, 62, 100, 3), noteOff(0, 64, 4)});
}

TEST_CASE("poolmidi: the song player going back while playing leaves no MIDI note held (SEND EARLY 0 and 10 ms)",
          "[poolmidi][early]")
{
    const int early = GENERATE(0, 100);
    Rig r;
    r.midi(1);
    model::TrackerSong song;
    song.lpb = 4;
    song.patterns.resize(1);
    song.patterns[0].rows = 16;
    model::TrkCell a, b;
    a.track = b.track = 0;
    a.row = 0, a.note = 62, a.instrument = 1;
    b.row = 4, b.note = 60, b.instrument = 1;
    song.patterns[0].cells = {a, b};
    song.order = {0};
    const auto img = engine::seq::buildSong(song);
    engine::seq::TrackerPlayer tp;
    tp.setSampleRate(44100.0);
    tp.setEarly(1, early);
    tp.install(img.get());
    tp.start(0.0);
    struct Into
    {
        Rig& r;
        bool push(const NoteEvent& e)
        {
            r.events.push_back(e);
            return true;
        }
    } into {r};
    constexpr double ppf = 2.0 / 44100.0;
    double p = 0.0;
    const auto playTo = [&](double until) {
        for (; p < until - 1e-12; p += 64 * ppf)
        {
            tp.collect(p, p + 64 * ppf, ppf, into);
            r.run();
        }
    };
    playTo(1.5); // row 4's note 60 holds (row 6)
    REQUIRE(r.out.heldCount() == 1);
    p = 0.0; // the transport jumps back to the top while playing (no restart)
    playTo(0.5);
    CHECK(r.out.heldCount() == 1); // row 0's note 62 only
    CHECK(r.offs == r.ons - 1);
    playTo(1.5); // row 4 again: 62 ends, 60 holds
    CHECK(r.out.heldCount() == 1);
    CHECK(r.offs == r.ons - 1);
}

TEST_CASE("poolmidi: with no MIDI slot and nothing held the sender does nothing; a held note still ends after its slot "
          "goes",
          "[poolmidi]")
{
    Rig r;
    r.midi(2);
    r.on(0, 2, 60);
    r.run();
    REQUIRE(r.ons == 1);
    REQUIRE(r.out.heldCount() == 1);
    // The slot is no longer MIDI (the lookup says so): the held note still ends on the track's next event.
    r.pool[2].midi.on = false;
    r.events.clear();
    r.kind(0, NoteKind::AllOff);
    r.sched.beginBlock(r.block);
    PoolMidiLookup none {r.pool.data(), static_cast<int>(r.pool.size()), false};
    r.out.process(r.events, none, 0, r.block, r.sched);
    r.collect();
    CHECK(r.offs == 1);
    CHECK(r.out.heldCount() == 0);
    // Nothing held, no MIDI slot: even a note naming a (stale) MIDI table entry is not looked at.
    r.pool[2].midi.on = true; // a table the lookup claims has none (the engine's anyPoolMidi bit is the truth)
    r.events.clear();
    r.on(0, 2, 62);
    r.sched.beginBlock(r.block);
    r.out.process(r.events, none, 0, r.block, r.sched);
    r.collect();
    CHECK(r.wire.empty());
    CHECK(r.out.heldCount() == 0);
}

// ---- 1.0.0 merge (I1): chord phrases on MIDI slots, end to end: the song player → the pool MIDI sender → the wire ----
namespace
{
using engine::notes::SongLane;
using engine::seq::PhraseImage;

model::TrkCell chordCell(int track, int row, int note, int instrument)
{
    model::TrkCell c;
    c.track = static_cast<std::uint8_t>(track);
    c.row = static_cast<std::uint16_t>(row);
    c.note = static_cast<std::int8_t>(note);
    c.instrument = static_cast<std::int16_t>(instrument);
    return c;
}

// A phrase of `lines` lines at LPB 4 (one line per song row at LPB 4), 3 columns; line 0 = C E G.
PhraseImage chordPhrase(int lines = 4, bool loop = false)
{
    PhraseImage p;
    p.lines = lines;
    p.lpb = 4;
    p.loop = loop;
    p.columns = 3;
    p.note[0][0] = 60;
    p.note[1][0] = 64;
    p.note[2][0] = 67;
    return p;
}

// The song player feeding the sender, the router's order kept (stable by frame); the wire of every block kept.
struct ChordRig
{
    Rig r;
    engine::seq::TrackerPlayer tp;
    std::array<const PhraseImage*, engine::seq::kPhraseInstruments> table {};
    std::unique_ptr<engine::seq::SongImage> img;
    std::vector<Msg> all;     // every wire message so far
    std::vector<NoteEvent> seen; // every event the player sent
    std::array<std::array<bool, 128>, 16> on {}; // channel × key sounding on the wire
    int doubles = 0, strayOffs = 0;
    double p = 0.0;
    static constexpr double kPpf = 2.0 / 44100.0; // 120 bpm
    struct Into
    {
        ChordRig& c;
        bool push(const NoteEvent& e)
        {
            c.r.events.push_back(e);
            c.seen.push_back(e);
            return true;
        }
    };
    explicit ChordRig(const model::TrackerSong& song, int early1 = 0)
    {
        tp.setSampleRate(44100.0);
        tp.setPhraseTable(table.data(), engine::seq::kPhraseInstruments);
        tp.setEarly(1, early1);
        img = engine::seq::buildSong(song);
        tp.install(img.get());
    }
    void block(double p0, double p1, double ppf)
    {
        Into into {*this};
        tp.collect(p0, p1, ppf, into);
        flush();
    }
    // The queued events through the sender (as the router hands them: stable by frame) → the wire.
    void flush()
    {
        std::stable_sort(r.events.begin(), r.events.end(),
                         [](const NoteEvent& a, const NoteEvent& b) { return a.frame < b.frame; });
        r.run();
        for (const auto& m : r.wire)
        {
            all.push_back(m);
            auto& k = on[m.b0 & 15][m.b1 & 127];
            if ((m.b0 & 0xF0) == 0x90)
            {
                doubles += k ? 1 : 0;
                k = true;
            }
            else if ((m.b0 & 0xF0) == 0x80)
            {
                strayOffs += k ? 0 : 1;
                k = false;
            }
        }
    }
    void playTo(double until)
    {
        for (; p < until - 1e-12; p += 64 * kPpf)
            block(p, p + 64 * kPpf, kPpf);
    }
    bool sounding(int ch, int key) const { return on[static_cast<std::size_t>(ch)][static_cast<std::size_t>(key)]; }
    int soundingCount() const
    {
        int n = 0;
        for (const auto& c : on)
            for (bool b : c)
                n += b ? 1 : 0;
        return n;
    }
    // STOP as the sequencer does it: the player stops, a Choke per track.
    void stop()
    {
        tp.stop();
        for (int t = 0; t < 16; ++t)
            r.kind(t, NoteKind::Choke);
        flush();
    }
};

model::TrackerSong chordSong(std::vector<model::TrkCell> cells, int rows = 16)
{
    model::TrackerSong song;
    song.lpb = 4;
    song.patterns.resize(1);
    song.patterns[0].rows = rows;
    song.patterns[0].cells = std::move(cells);
    song.order = {0};
    return song;
}
} // namespace

TEST_CASE("chords on MIDI: a POLY slot's 3-column phrase sends 3 Note Ons with the transposed keys", "[poolmidi][chord]")
{
    auto ph = chordPhrase();
    ChordRig c(chordSong({chordCell(0, 0, 62, 1)})); // D-4 triggers the C E G phrase: D F# A
    c.r.midi(1, 2);
    c.table[1] = &ph;
    c.tp.start(0.0);
    c.playTo(0.1);
    CHECK(c.all == std::vector<Msg> {noteOn(2, 62, 127), noteOn(2, 66, 127), noteOn(2, 69, 127)});
    CHECK(c.r.out.heldCount() == 3);
}

TEST_CASE("chords on MIDI: an OFF in one column ends only that column's note", "[poolmidi][chord]")
{
    auto ph = chordPhrase();
    ph.note[1][2] = PhraseImage::kNoteOff; // line 2: column 2 OFF
    ChordRig c(chordSong({chordCell(0, 0, 60, 1)}));
    c.r.midi(1);
    c.table[1] = &ph;
    c.tp.start(0.0);
    c.playTo(0.6);
    CHECK(c.r.offs == 1);
    CHECK_FALSE(c.sounding(0, 64));
    CHECK(c.sounding(0, 60));
    CHECK(c.sounding(0, 67));
    CHECK(c.r.out.heldCount() == 2);
}

TEST_CASE("chords on MIDI: the track's next song note ends every voice of the chord", "[poolmidi][chord]")
{
    auto ph = chordPhrase();
    ChordRig c(chordSong({chordCell(0, 0, 60, 1), chordCell(0, 8, 72, 2)})); // slot 03 = another MIDI slot, no phrase
    c.r.midi(1);
    c.r.midi(2, 1);
    c.table[1] = &ph;
    c.tp.start(0.0);
    c.playTo(2.1);
    CHECK_FALSE(c.sounding(0, 60));
    CHECK_FALSE(c.sounding(0, 64));
    CHECK_FALSE(c.sounding(0, 67));
    CHECK(c.sounding(1, 72));
    CHECK(c.r.out.heldCount() == 1);
    CHECK(c.doubles == 0);
    CHECK(c.strayOffs == 0);
}

TEST_CASE("chords on MIDI: STOP ends every voice and owes no Off into the next PLAY (a held chord audition survives)",
          "[poolmidi][chord]")
{
    auto ph = chordPhrase();
    ChordRig c(chordSong({chordCell(0, 0, 60, 1)}));
    c.r.midi(1);
    c.table[1] = &ph;
    c.tp.start(0.0);
    c.playTo(0.1);
    REQUIRE(c.r.out.heldCount() == 3);
    c.stop();
    CHECK(c.r.out.heldCount() == 0);
    CHECK(c.soundingCount() == 0);
    c.stop(); // stopped blocks go on
    // Stopped, the TRACKER's phrase audition holds a chord on track 0 (its own player, as the sequencer's).
    engine::seq::PhrasePlayer audition;
    audition.start(0, &ph, 1, 60, 100, 0.0);
    ChordRig::Into into {c};
    audition.process(0.0, 64 * ChordRig::kPpf, ChordRig::kPpf, into);
    c.flush();
    REQUIRE(c.r.out.heldCount() == 3);
    // PLAY from row 4 (track 0 has nothing there): the song's stopped run must not end the audition's columns.
    c.tp.locate(4);
    c.p = 0.0;
    c.tp.start(0.0);
    c.playTo(0.2);
    CHECK(c.r.out.heldCount() == 3);
    CHECK(c.sounding(0, 64));
    CHECK(c.sounding(0, 67));
}

TEST_CASE("chords on MIDI: a JUMP to a row with the track's next note ends every voice", "[poolmidi][chord]")
{
    auto ph = chordPhrase();
    ChordRig c(chordSong({chordCell(0, 0, 60, 1), chordCell(0, 12, 72, 2)}));
    c.r.midi(1);
    c.r.midi(2, 1);
    c.table[1] = &ph;
    c.tp.start(0.0);
    c.playTo(0.3);
    REQUIRE(c.r.out.heldCount() == 3);
    c.tp.locate(12); // at the next row tick (0.5)
    c.playTo(0.6);
    CHECK(c.soundingCount() == 1);
    CHECK(c.sounding(1, 72));
    CHECK(c.r.out.heldCount() == 1);
    CHECK(c.strayOffs == 0);
}

TEST_CASE("chords on MIDI: a looping chord phrase ends each column's note before it sounds again", "[poolmidi][chord]")
{
    auto ph = chordPhrase(2, true); // a chord every 2 rows
    ph.note[0][1] = 62;             // line 1: column 1 only (D), columns 2 and 3 hold
    ChordRig c(chordSong({chordCell(0, 0, 60, 1)}));
    c.r.midi(1);
    c.table[1] = &ph;
    c.tp.start(0.0);
    c.playTo(2.1); // 4 passes
    CHECK(c.doubles == 0);
    CHECK(c.strayOffs == 0);
    CHECK(c.soundingCount() == 3);
    CHECK(c.r.out.heldCount() == 3);
    CHECK(c.r.ons - c.r.offs == 3);
    CHECK(c.r.ons == 5 * 3 + 4); // C E G at 0, 0.5, 1, 1.5, 2; D at 0.25, 0.75, 1.25, 1.75
}

TEST_CASE("chords on MIDI: SEND EARLY — an early chord phrase cancelled by a JUMP ends every voice at once",
          "[poolmidi][chord][early]")
{
    auto ph = chordPhrase();
    ChordRig c(chordSong({chordCell(0, 4, 60, 1)}), 100); // slot 02 sends 10 ms early (0.02 PPQ at 120 bpm)
    c.r.midi(1);
    c.table[1] = &ph;
    c.tp.start(0.0);
    c.playTo(0.99); // row 4 (1.0) went out at 0.98
    REQUIRE(c.r.out.heldCount() == 3);
    c.tp.locate(8); // at the row tick 1.0: row 4 will not play
    c.playTo(c.p + 1e-6); // the next block (before the tick)
    CHECK(c.p < 1.0);
    CHECK(c.r.out.heldCount() == 0);
    CHECK(c.soundingCount() == 0);
    c.playTo(1.2);
    CHECK(c.soundingCount() == 0); // nothing comes back
    CHECK(c.strayOffs == 0);
}

TEST_CASE("chords on MIDI: a MONO slot holds the whole line's chord and releases it together", "[poolmidi][chord][mono]")
{
    auto ph = chordPhrase();
    ph.note[0][1] = 62; // line 1: D F A
    ph.note[1][1] = 65;
    ph.note[2][1] = 69;
    ph.note[1][2] = PhraseImage::kNoteOff; // line 2: column 2 OFF — the chord ends as one
    ChordRig c(chordSong({chordCell(0, 0, 60, 1)}));
    c.r.midi(1, 0, true);
    c.table[1] = &ph;
    c.tp.start(0.0);
    c.playTo(0.1);
    CHECK(c.soundingCount() == 3);
    CHECK(c.r.out.heldCount() == 3);
    c.playTo(0.35);
    CHECK(c.soundingCount() == 3); // the next chord replaced it whole
    CHECK(c.sounding(0, 62));
    CHECK(c.sounding(0, 65));
    CHECK(c.sounding(0, 69));
    c.playTo(0.6);
    CHECK(c.soundingCount() == 0);
    CHECK(c.r.out.heldCount() == 0);
    CHECK(c.doubles == 0);
    CHECK(c.strayOffs == 0);
}

TEST_CASE("chords on MIDI: SEND EARLY — an early chord phrase then a plug-in note on the same track (M13)",
          "[poolmidi][chord][early]")
{
    auto ph = chordPhrase();
    ChordRig c(chordSong({chordCell(0, 0, 60, 1), chordCell(0, 4, 72, 3)}), 100); // slot 04: not MIDI (a plug-in)
    c.r.midi(1);
    c.table[1] = &ph;
    c.tp.start(0.0);
    c.playTo(0.5);
    REQUIRE(c.r.out.heldCount() == 3);
    c.playTo(1.1);
    CHECK(c.r.out.heldCount() == 0);
    CHECK(c.soundingCount() == 0);
    CHECK(c.strayOffs == 0);
    // The plug-in on the track (the sinks: every event but the pool-MIDI-only lanes) never sees the MIDI phrase's
    // chord columns — nothing of voice > 0 reaches it, on time or not.
    for (const auto& e : c.seen)
        if (! engine::notes::poolMidiOnly(e))
            CHECK(e.voice == 0);
}

TEST_CASE("chords on MIDI: SEND EARLY under a ±5 % tempo wobble — every chord note once, none left hanging",
          "[poolmidi][chord][early][tempo]")
{
    auto ph = chordPhrase(); // one chord per phrase start
    std::vector<model::TrkCell> cells;
    for (int row = 0; row < 64; row += 4)
        for (int t = 0; t < 4; ++t)
            cells.push_back(chordCell(t, row, 48 + 12 * (t & 1) + (row / 4 & 1), 1));
    ChordRig c(chordSong(cells, 64), GENERATE(100, 1000));
    c.r.midi(1); // every track on the same channel: keys repeat across tracks / rows (no double On allowed)
    c.table[1] = &ph;
    c.tp.start(0.0);
    std::uint32_t lcg = 11u;
    while (c.p < 15.0)
    {
        lcg = lcg * 1664525u + 1013904223u;
        const double wobble = (static_cast<double>(lcg >> 8) / static_cast<double>(1u << 24) * 2.0 - 1.0) * 0.05;
        const double rate = ChordRig::kPpf * (1.0 + wobble);
        c.block(c.p, c.p + 64 * rate, rate);
        c.p += 64 * rate;
    }
    CHECK(c.doubles == 0);
    CHECK(c.strayOffs == 0);
    // Each (track, row, column) went out early exactly once.
    std::map<std::tuple<int, long long, int>, int> sent;
    for (const auto& e : c.seen)
        if (e.lane == SongLane::Early && e.kind == NoteKind::On)
            ++sent[{e.track, std::llround(e.songTime * 1000.0), e.voice}];
    for (const auto& [k, n] : sent)
        CHECK(n == 1);
    CHECK(sent.size() >= static_cast<std::size_t>(15 * 4 * 3)); // rows 0 … 56 of 4 tracks × 3 columns
    c.stop();
    CHECK(c.r.out.heldCount() == 0);
    CHECK(c.soundingCount() == 0);
}

TEST_CASE("poolmidi: notes are keyed by voice — an Early Off ends its voice, an Early AllOff every voice (M1 / M2)",
          "[poolmidi][early][chord]")
{
    Rig r;
    r.midi(1);
    for (int v = 0; v < 3; ++v) // a chord line of an early phrase (row 1.0)
    {
        r.on(0, 1, 60 + 4 * v, 100, 2);
        timed(r, 1.0, SongLane::Early).voice = static_cast<std::uint8_t>(v);
    }
    r.run();
    REQUIRE(r.out.heldCount() == 3);
    r.kind(0, NoteKind::Off, engine::notes::kNoNote, 4); // column 2's OFF on the next line (1.25), sent early
    timed(r, 1.25, SongLane::Early).voice = 1;
    r.run();
    CHECK(r.wire == std::vector<Msg> {noteOff(0, 64, 4)});
    r.kind(0, NoteKind::AllOff, engine::notes::kNoNote, 6); // the track's next row (2.0) ends what it holds
    timed(r, 2.0, SongLane::Early);
    r.run();
    CHECK(r.wire == std::vector<Msg> {noteOff(0, 60, 6), noteOff(0, 68, 6)});
    CHECK(r.out.heldCount() == 0);
}
