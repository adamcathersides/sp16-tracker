// Fork (0.10.0): the pool MIDI sender inside the engine (MidiStage step 8, design §6.2): a routed note of a MIDI pool
// slot leaves on the slot's port / channel, and STOP, a slot change, a project load end what it holds.
#include "MidiRig.h"

#include "model/Enums.h"

#include <catch_amalgamated.hpp>

#include <array>

using namespace miditest;

namespace
{
constexpr int kInstr = static_cast<int>(model::LockSlot::Instrument);

struct PoolRig : Rig
{
    std::array<float, 64> values {};
    engine::notes::LockSet locks {};
    PoolRig()
    {
        values[kInstr] = 1.0f; // pool slot 02
        locks = engine::notes::LockSet {std::uint64_t {1} << kInstr, values.data(), nullptr};
    }
    engine::voice::PoolSettings slot(int channel, int program = -1, std::uint8_t portMask = 1)
    {
        engine::voice::PoolSettings s {};
        s.midi.on = true;
        s.midi.channel = static_cast<std::uint8_t>(channel);
        s.midi.program = static_cast<std::int16_t>(program);
        s.midi.portMask = portMask;
        return s;
    }
    void note(int track, int semitones, int velocity = 100)
    {
        engine::notes::NoteEvent n;
        n.track = static_cast<std::uint8_t>(track);
        n.velocity = static_cast<std::uint8_t>(velocity);
        n.kind = engine::notes::NoteKind::On;
        n.source = engine::notes::NoteSource::Sequencer;
        n.semitones = static_cast<std::int8_t>(semitones);
        n.locks = &locks;
        e->router().push(n);
    }
};
} // namespace

TEST_CASE("pool MIDI: a MIDI slot's note goes out on its channel, program first", "[poolmidi]")
{
    PoolRig r;
    r.e->setPoolSettings(1, r.slot(2, 7));
    r.note(0, 3, 90);
    r.blocks(1);
    const auto pc = r.sent(0xC0);
    const auto on = r.sent(0x90);
    REQUIRE(pc.size() == 1);
    REQUIRE(on.size() == 1);
    CHECK(pc[0].bytes == std::vector<std::uint8_t> {0xC2, 7});
    CHECK(on[0].bytes == std::vector<std::uint8_t> {0x92, 63, 90});
    CHECK(r.midi().poolOut().heldCount() == 1);
}

TEST_CASE("pool MIDI: USB goes to the hub slot setSyncPorts names", "[poolmidi]")
{
    PoolRig r;
    r.midi().setSyncPorts(2, 5);
    r.e->setPoolSettings(1, r.slot(0, -1, 2));
    r.note(0, 0);
    r.blocks(1);
    CHECK(r.sent(0x90, 5).size() == 1);
    CHECK(r.sent(0x90, 0).empty());
}

TEST_CASE("pool MIDI: STOP ends the held notes", "[poolmidi]")
{
    PoolRig r;
    r.e->setPoolSettings(1, r.slot(0));
    r.play();
    r.blocks(1);
    r.note(0, 0);
    r.note(1, 4);
    r.blocks(1);
    REQUIRE(r.midi().poolOut().heldCount() == 2);
    r.e->transport().command(engine::TransportCmd {engine::TransportCmd::Stop, 0.0});
    r.blocks(2);
    CHECK(r.sent(0x80).size() == 2);
    CHECK(r.midi().poolOut().heldCount() == 0);
}

TEST_CASE("pool MIDI: a new channel ends the notes on the old one; project load ends all", "[poolmidi]")
{
    PoolRig r;
    r.e->setPoolSettings(1, r.slot(0));
    r.note(0, 0);
    r.blocks(1);
    r.e->setPoolSettings(1, r.slot(9));
    r.blocks(1);
    const auto off = r.sent(0x80);
    REQUIRE(off.size() == 1);
    CHECK(off[0].bytes[0] == 0x80); // channel 1: where it was sent
    CHECK(r.midi().poolOut().heldCount() == 0);

    r.note(0, 0);
    r.blocks(1);
    REQUIRE(r.midi().poolOut().heldCount() == 1);
    r.clear();
    r.midi().requestPoolAllOff();
    r.blocks(1);
    REQUIRE(r.sent(0x80).size() == 1);
    CHECK(r.sent(0x80)[0].bytes[0] == 0x89);
    CHECK(r.midi().poolOut().heldCount() == 0);
}
