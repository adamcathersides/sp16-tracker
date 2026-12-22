// app/MidiHost: the platform's MIDI ports in the PortManager's slots (fixed slots, remembered slots, hot-plug) and the
// UTILITY settings — the project's MIDI switches and channel maps, SYNC SOURCE / PORT, CLOCK LOSS, MIDI OUT MODE —
// reaching the engine's MIDI stage and the port routing (plan §9.2, §9.3, Appendix A.1 / A.2).
#include "app/EngineHost.h"
#include "app/MidiHost.h"
#include "app/SettingsValues.h"
#include "deck/base/threads/ThreadMap.h"
#include "deck/platforms/shared/midi/LoopbackMidi.h"
#include "domain/SystemSettings.h"
#include "edit/CommandBus.h"
#include "engine/Engine.h"
#include "engine/midi_rt/MidiStage.h"
#include "model/Project.h"

#include <catch_amalgamated.hpp>

#include <algorithm>
#include <filesystem>
#include <mutex>

namespace
{
using engine::midi_rt::Enable;
using engine::midi_rt::SyncSource;

// A MIDI system whose port list the test changes (hot-plug); the ports are loopbacks.
class FakeMidi final : public hal::MidiSystem
{
public:
    void add(std::string id, std::string name, int fixedSlot = -1, bool hardwareThru = false)
    {
        hal::MidiPortInfo p;
        p.id = std::move(id);
        p.name = std::move(name);
        p.input = p.output = true;
        p.fixedSlot = fixedSlot;
        p.hardwareThru = hardwareThru;
        infos.push_back(p);
        ++changes;
    }
    void remove(const std::string& id)
    {
        std::erase_if(infos, [&](const hal::MidiPortInfo& p) { return p.id == id; });
        ++changes;
    }
    std::vector<hal::MidiPortInfo> list() override { return infos; }
    base::Result<std::unique_ptr<hal::MidiPort>> open(const std::string& id) override
    {
        for (const auto& p : infos)
            if (p.id == id && wire != nullptr && id.starts_with("rec:"))
                return std::unique_ptr<hal::MidiPort>(std::make_unique<RecordingPort>(p, *wire));
        for (const auto& p : infos)
            if (p.id == id)
                return std::unique_ptr<hal::MidiPort>(std::make_unique<platform::shared::LoopbackMidiPort>(p));
        return base::Result<std::unique_ptr<hal::MidiPort>>::failure("MIDI port not found", id);
    }
    std::uint64_t changeCount() noexcept override { return changes; }

    // Fork (0.10.0): ports "rec:…" record what is written to them here (they outlive the port).
    struct Wire
    {
        std::mutex m;
        std::vector<std::uint8_t> bytes;
    };
    class RecordingPort final : public hal::MidiPort
    {
    public:
        RecordingPort(hal::MidiPortInfo info, Wire& wire) : info_(std::move(info)), wire_(wire) {}
        const hal::MidiPortInfo& info() const noexcept override { return info_; }
        int inputHandle() const noexcept override { return -1; }
        int read(std::span<std::uint8_t>, std::int64_t&) noexcept override { return 0; }
        int write(std::span<const std::uint8_t> bytes) noexcept override
        {
            std::lock_guard lock(wire_.m);
            wire_.bytes.insert(wire_.bytes.end(), bytes.begin(), bytes.end());
            return static_cast<int>(bytes.size());
        }
        bool lost() const noexcept override { return false; }

    private:
        hal::MidiPortInfo info_;
        Wire& wire_;
    };
    Wire* wire = nullptr;

    std::vector<hal::MidiPortInfo> infos;
    std::uint64_t changes = 0;
};

struct Rig
{
    FakeMidi system;
    app::EngineHost engine;
    base::threads::ThreadMap map;
    app::SettingsValues settings;
    edit::CommandBus bus;
    std::unique_ptr<app::MidiHost> host;
    double now = 0;

    Rig() { settings.attachProject(&bus); }
    void start() { host = std::make_unique<app::MidiHost>(system, engine, map, settings, &bus); }
    // A UI frame, then two engine blocks (the bridge drains at the block start).
    void step()
    {
        host->frame(now += 16);
        engine.engine().processBlock();
        engine.engine().processBlock();
    }
    engine::midi_rt::MidiStage& midi() { return engine.engine().midi(); }
};
} // namespace

TEST_CASE("MidiHost: ports take their fixed, remembered or lowest free slot; hot-plug")
{
    Rig r;
    r.system.add("seq:a", "Keys");
    r.system.add("seq:b", "Drum Pads");
    r.settings.setList("midi.slots", {"-", "-", "seq:b"}); // Drum Pads was port 3 last time
    r.start();
    r.step();
    const auto& s = r.host->slots();
    REQUIRE(s[0]);
    CHECK(s[0]->name == "Keys");
    CHECK_FALSE(s[1]);
    REQUIRE(s[2]);
    CHECK(s[2]->name == "Drum Pads");
    CHECK(s[2]->attached);
    CHECK(r.host->ports().attached(2));
    CHECK(r.host->portNames() == std::vector<std::string> {"Keys", "", "Drum Pads"});

    // Unplug: the slot is free, its id remembered; a new port does not take it; the old one comes back to it.
    r.system.remove("seq:b");
    r.step();
    CHECK_FALSE(r.host->slots()[2]);
    CHECK_FALSE(r.host->ports().attached(2));
    r.system.add("seq:c", "Synth");
    r.step();
    REQUIRE(r.host->slots()[1]);
    CHECK(r.host->slots()[1]->name == "Synth");
    r.system.add("seq:b", "Drum Pads");
    r.step();
    REQUIRE(r.host->slots()[2]);
    CHECK(r.host->slots()[2]->id == "seq:b");
    CHECK(r.settings.list("midi.slots") == std::vector<std::string> {"seq:a", "seq:c", "seq:b"});
}

TEST_CASE("MidiHost: the unit's fixed DIN / USB-B slots")
{
    Rig r;
    r.system.add("usb-host:x", "Controller");
    r.system.add("usb-b", "USB-B", 1);
    r.system.add("din", "DIN", 0, true);
    r.start();
    r.step();
    CHECK(r.host->slots()[0]->id == "din");
    CHECK(r.host->slots()[1]->id == "usb-b");
    CHECK(r.host->slots()[2]->id == "usb-host:x");
    // THRU (MIDI IN) on a DIN socket with hardware thru.
    r.settings.set("midi.portMode", 0, 3);
    const auto c = r.host->wanted();
    CHECK(c.routing.hardwareThru);
    CHECK((c.routing.thru & 1u) != 0);
    CHECK((c.routing.unitOut & 1u) == 0);
    CHECK((c.routing.unitOut & 6u) == 6u); // USB-B and the further port carry the unit
}

TEST_CASE("MidiHost: the project's MIDI settings reach the engine, undo included")
{
    Rig r;
    r.start();
    r.step();
    CHECK(r.midi().enabled(false, Enable::Clock));
    CHECK(r.midi().inChannel(4) == 5);
    namespace sys = domain::system;
    sys::setMidiValue(r.bus, {false, sys::MidiField::Clock, 0}, 0);
    sys::setMidiValue(r.bus, {true, sys::MidiField::NoteCc, 0}, 0);
    sys::setMidiValue(r.bus, {false, sys::MidiField::Channel, 4}, 0);
    sys::setMidiValue(r.bus, {true, sys::MidiField::Channel, 9}, 2);
    const auto before = r.host->posts();
    r.step();
    CHECK(r.host->posts() - before == 4); // only what changed
    CHECK_FALSE(r.midi().enabled(false, Enable::Clock));
    CHECK_FALSE(r.midi().enabled(true, Enable::NoteCc));
    CHECK(r.midi().inChannel(4) == 0);
    CHECK(r.midi().outChannel(9) == 2);
    r.bus.undo();
    r.step();
    CHECK(r.midi().outChannel(9) == 10);
    // Through the settings layer's keys too (the UTILITY screens' path).
    r.settings.set("midi.in.startStop", 0, 0);
    r.step();
    CHECK_FALSE(r.bus.project().midi.input.startStop);
    CHECK_FALSE(r.midi().enabled(false, Enable::StartStop));
    r.step();
    const auto idle = r.host->posts();
    r.step();
    CHECK(r.host->posts() == idle); // nothing changed, nothing sent
}

TEST_CASE("MidiHost: SYNC SOURCE and port, clock loss, PRO DJ LINK")
{
    Rig r;
    r.system.add("seq:a", "A");
    r.system.add("seq:b", "B");
    r.system.add("seq:c", "C");
    r.start();
    r.step();
    CHECK(r.midi().syncPort() == 0);
    CHECK_FALSE(r.midi().following());

    r.settings.set("midi.syncSource", 0, 1); // MIDI CLOCK on USB
    r.settings.set("midi.syncPort", 0, 2);
    r.settings.set("midi.clockLoss", 0, 1);
    r.step();
    CHECK(r.midi().following());
    CHECK(r.midi().syncPort() == 1);
    r.settings.set("midi.syncPort", 0, 3); // a further port
    r.step();
    CHECK(r.midi().syncPort() == 2);
    // IN CLOCK off: not following.
    r.settings.set("midi.in.clock", 0, 0);
    r.step();
    CHECK_FALSE(r.midi().following());

    r.settings.set("midi.syncSource", 0, 2); // PRO DJ LINK
    r.settings.set("pdjl.syncMode", 0, 1);
    r.step();
    CHECK(r.midi().followingGrid());
    CHECK(r.host->wanted().pdjl);
    r.settings.set("midi.syncSource", 0, 0);
    r.step();
    CHECK_FALSE(r.midi().followingGrid());
    CHECK_FALSE(r.host->proDjLink().running());
}

TEST_CASE("MidiHost: MIDI OUT MODE of the further ports and the IN switch")
{
    Rig r;
    r.system.add("seq:a", "A");
    r.system.add("seq:b", "B");
    r.system.add("seq:c", "C");
    r.system.add("seq:d", "D");
    r.start();
    r.step();
    auto c = r.host->wanted();
    CHECK(c.routing.unitOut == 0xFu);
    r.settings.set("midi.portMode", 2, 2); // port 3: OUT + MERGE B (the USB input)
    r.settings.set("midi.portMode", 3, 3); // port 4: THRU A (the DIN input)
    r.settings.set("midi.portMode", 0, 1); // DIN: OUT + MIDI IN
    c = r.host->wanted();
    CHECK(c.routing.from[2] == 2u);
    CHECK(c.routing.from[3] == 1u);
    CHECK(c.routing.from[0] == 1u);
    CHECK((c.routing.thru & 8u) != 0);
    CHECK(c.routing.unitOut == 0x7u);
    r.step();
    // IN off on port 2: the port is attached again without its input.
    r.settings.set("midi.portIn", 1, 0);
    r.step();
    CHECK(r.host->ports().attached(1));
    CHECK_FALSE(r.host->wanted().portIn[1]);
}

TEST_CASE("MidiHost: a session SYNC SOURCE (the DJS-1000's SYNC key) follows the clock without IN CLOCK")
{
    Rig r;
    r.start();
    r.step();
    r.settings.set("midi.in.clock", 0, 0);
    r.settings.setSession("midi.syncSource", 1); // MIDI CLOCK, this session only
    r.step();
    CHECK(r.settings.get("midi.syncSource", 0) == 1.0f);
    CHECK(r.host->wanted().in[0]);
    r.settings.setSession("midi.syncSource", 0); // SYNC again: INTERNAL
    r.step();
    CHECK_FALSE(r.host->wanted().in[0]);
    r.settings.setSession("midi.syncSource", 1);
    r.settings.set("midi.syncSource", 0, 0); // UTILITY ends the session's choice
    CHECK_FALSE(r.settings.inSession("midi.syncSource"));
    CHECK(r.settings.get("midi.syncSource", 0) == 0.0f);
    CHECK_FALSE(r.host->wanted().in[0]);
}

TEST_CASE("MidiHost: at quit the MIDI slots' held notes end on the wire before the ports close (fork 0.10.0)",
          "[poolmidi]")
{
    FakeMidi::Wire wire;
    Rig r;
    r.system.wire = &wire;
    r.system.add("rec:din", "DIN", 0);
    r.start();
    r.step();
    REQUIRE(r.host->ports().attached(0));
    auto& engine = r.engine.engine();
    engine::voice::PoolSettings slot;
    slot.midi.on = true;
    slot.midi.portMask = 1; // DIN
    slot.midi.channel = 2;
    engine.setPoolSettings(5, slot);
    constexpr int kInstr = static_cast<int>(model::LockSlot::Instrument);
    std::array<float, model::kLockSlotCount> values {};
    values[kInstr] = 5.0f;
    const engine::notes::LockSet locks {std::uint64_t {1} << kInstr, values.data(), nullptr};
    engine::notes::NoteEvent on {};
    on.track = 3;
    on.kind = engine::notes::NoteKind::On;
    on.source = engine::notes::NoteSource::Pad;
    on.velocity = 100;
    on.semitones = 4; // E-4 = 64
    on.locks = &locks;
    REQUIRE(engine.router().push(on));
    engine.processBlock();
    REQUIRE(engine.midi().poolOut().heldCount() == 1);
    CHECK(r.host->endPoolNotes()); // the Offs are written (flushOut) before it returns
    CHECK(engine.midi().poolOut().heldCount() == 0);
    {
        std::lock_guard lock(wire.m); // on the wire already, with the ports still open
        const auto& b = wire.bytes;
        const auto find = [&](std::initializer_list<std::uint8_t> m) {
            return std::search(b.begin(), b.end(), m.begin(), m.end()) != b.end();
        };
        CHECK(find({0x92, 64, 100}));
        CHECK(find({0x82, 64, 0}));
    }
    r.host.reset(); // the ports close
}
