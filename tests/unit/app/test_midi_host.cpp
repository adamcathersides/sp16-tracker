// app/MidiHost: the platform's MIDI ports in the PortManager's slots (fixed slots, remembered slots, hot-plug) and the
// UTILITY settings — the project's MIDI switches and channel maps, SYNC SOURCE / PORT, CLOCK LOSS, MIDI OUT MODE —
// reaching the engine's MIDI stage and the port routing (plan §9.2, §9.3, Appendix A.1 / A.2).
#include "app/EngineHost.h"
#include "app/MidiHost.h"
#include "app/SampleHost.h"
#include "app/SettingsValues.h"
#include "app/UiRouter.h"
#include "app/views/Areas.h"
#include "deck/base/threads/ThreadMap.h"
#include "deck/platforms/shared/midi/LoopbackMidi.h"
#include "domain/SystemSettings.h"
#include "domain/TrackerEdits.h"
#include "engine/EngineEvent.h"
#include "engine/bridge/EngineBridge.h"
#include "gui/core/Feeds.h"
#include "gui/core/ScreenHost.h"
#include "gui/core/UiState.h"
#include "gui/screens/tracker/TrackerView.h"
#include "edit/CommandBus.h"
#include "engine/Engine.h"
#include "engine/midi_rt/MidiStage.h"
#include "model/Project.h"

#include <catch_amalgamated.hpp>

#include <algorithm>
#include <filesystem>
#include <mutex>
#include <vector>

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

// Fork (0.10.0): the shell as the tracker part sees it — its toasts and the screen shown.
struct ToastHost final : gui::ScreenHost
{
    ToastHost() { page.id = "track.instrument"; }
    using gui::ScreenHost::showToast;
    gui::ScreenSpec page {};
    gui::UiState ui;
    gui::EngineFeeds feeds_;
    gui::ParamSource* source = nullptr;
    std::string toast;
    bool open(std::string_view) override { return false; }
    void back() override {}
    void home() override {}
    void selectTrack(int) override {}
    void bindStrip(const gui::StripSpec*) override {}
    void showToast(std::string_view text) override { toast = text; }
    void dragColumn(int) override {}
    bool command(const gui::UiCommand&) override { return false; }
    const void* view(std::string_view) const override { return nullptr; }
    gui::UiState& state() override { return ui; }
    const gui::EngineFeeds& feeds() const override { return feeds_; }
    gui::ParamSource& values() override { return *source; }
    const gui::ScreenSpec& current() const override { return page; }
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

// Fork 0.10.0 (design §6.5): a MIDI slot through the app's wiring — LOAD MIDI (trk.insMidi), the TRACKER's note,
// SampleHost sends the slot's settings, the song plays and the note's bytes reach the DIN port; the tracker view
// shows the slot; MEASURE's results (trk.latency, the engine's MidiLatency as the GUI forwards it) write SEND EARLY
// only for ≥ 3 hits, clamped to 100 ms; MEASURE is refused while playing and cancelled when another slot is picked.
TEST_CASE("app: a MIDI slot end to end — LOAD MIDI, a song note's bytes at the DIN port, the view, MEASURE "
          "(fork 0.10.0)",
          "[poolmidi][trk][midi]")
{
    using gui::screens::TrackerView;
    FakeMidi::Wire wire;
    Rig r;
    r.system.wire = &wire;
    r.system.add("rec:din", "Synth Port", 0);
    app::SampleHost samples(base::threads::ThreadMap {}, {}, [] { return std::filesystem::path {}; });
    samples.attach(r.engine);
    r.bus.setApplyHook([&](const edit::ChangeSet& c, const model::Project& p) { r.engine.sync().apply(c, p); });
    r.start();
    r.step();
    REQUIRE(r.host->ports().attached(0));
    app::AppContext ctx;
    ctx.bus = &r.bus;
    ctx.engine = &r.engine;
    ctx.samples = &samples;
    ctx.settings = &r.settings;
    ctx.midi = r.host.get();
    ToastHost shell;
    ctx.host = &shell;
    app::UiRouter router;
    app::registerTrackArea(router, ctx);
    shell.source = &router.values();
    r.engine.sync().installProject(r.bus.project());
    router.frame(0);
    r.step();

    REQUIRE(router.command({"trk.insMidi", 4, 2, 0})); // slot 05, OUTPUT TRACK 03
    REQUIRE(r.bus.project().instruments.size() == 5);
    CHECK(r.bus.project().instruments[4].isMidi());
    CHECK(r.bus.project().instruments[4].outputTrack == 2);
    REQUIRE(router.command({"trk.insParam", 4, static_cast<int>(domain::InstrumentField::MidiChannel), 3})); // CH 03
    CHECK(r.bus.project().instruments[4].midi.channel == 3);
    {
        const auto* v = static_cast<const TrackerView*>(router.view("tracker"));
        REQUIRE(v != nullptr);
        CHECK(v->instrumentKind[4] == TrackerView::InstrumentKind::Midi);
        CHECK(std::string(v->instrumentNames[4].data()) == "DIN CH 03");
        const auto& m = v->instrumentPlay[4].midi;
        CHECK(m.channel == 3);
        CHECK(m.audioIn == 1);
        CHECK(m.returnState == TrackerView::MidiPlay::kReturnOwn);
        CHECK(m.returnTrack == 2);
        CHECK(m.latencyHits == TrackerView::MidiPlay::kNotMeasured);
        CHECK(std::string(v->midiPortNames[0].data()) == "Synth Port");
    }
    // A second MIDI slot on the same LINE IN but another track: refused (the clash names the first one's track).
    REQUIRE(router.command({"trk.insMidi", 5, 6, 0}));
    {
        const auto* v = static_cast<const TrackerView*>(router.view("tracker"));
        CHECK(v->instrumentPlay[5].midi.returnState == TrackerView::MidiPlay::kReturnClash);
        CHECK(v->instrumentPlay[5].midi.returnTrack == 2);
    }
    REQUIRE(router.command({"trk.instClear", 5, 0, 0}));

    // A note on track 02 with INS 05: on the wire on channel 3 when the song plays.
    REQUIRE(router.command({"trk.note", 1, 0 | (4 + 2) << 8, 60 | 100 << 8}));
    router.frame(16);
    r.step();
    REQUIRE(r.engine.bridge().transport(engine::TransportCmd::Play));
    for (int i = 0; i < 8; ++i)
        r.step();
    CHECK(r.engine.engine().midi().poolOut().heldCount() == 1);
    // MEASURE is refused while playing (the app reads it from the engine's feed: a device period publishes it).
    const auto period = [&] {
        std::vector<float> l(256), rr(256);
        float* outs[] = {l.data(), rr.data()};
        deck::audioio::Block b;
        b.out = outs;
        b.numOut = 2;
        b.frames = 256;
        r.engine.process(b);
    };
    period();
    REQUIRE(r.engine.feed().playing);
    CHECK_FALSE(router.command({"trk.measure", 4, 0, 0}));
    CHECK(r.host->endPoolNotes()); // the note's On and Off are written
    {
        std::lock_guard lock(wire.m);
        const auto& b = wire.bytes;
        const auto find = [&](std::initializer_list<std::uint8_t> m) {
            return std::search(b.begin(), b.end(), m.begin(), m.end()) != b.end();
        };
        CHECK(find({0x92, 60}));
        CHECK(find({0x82, 60, 0}));
    }
    REQUIRE(r.engine.bridge().transport(engine::TransportCmd::Stop, 1));
    r.step();
    period();

    // MEASURE's results (the GUI forwards the engine's MidiLatency as trk.latency a = slot, b = hits, c = 0.1 ms).
    const auto early = [&] { return r.bus.project().instruments[4].midi.sendEarlyTenthsMs; };
    const auto latency = [&] { return static_cast<const TrackerView*>(router.view("tracker"))->instrumentPlay[4].midi; };
    REQUIRE(router.command({"trk.latency", 4, 5, 74}));
    CHECK(early() == 74);
    CHECK(shell.toast == "SEND EARLY 7.4 ms (MEASURED 5/5)");
    CHECK(latency().latencyHits == 5);
    CHECK(latency().latencyTenths == 74);
    CHECK(latency().sendEarly == 74);
    router.command({"trk.latency", 4, 2, 51}); // UNSTEADY: SEND EARLY kept
    CHECK(early() == 74);
    CHECK(shell.toast == "MEASURE: UNSTEADY (2/5) \xC2\xB7 SEND EARLY KEPT");
    CHECK(latency().latencyHits == 2);
    router.command({"trk.latency", 4, 0, 0}); // NO SOUND: kept
    CHECK(early() == 74);
    CHECK(shell.toast == "MEASURE: NO SOUND ON LINE IN \xC2\xB7 SEND EARLY KEPT");
    router.command({"trk.latency", 4, 5, 1400}); // too long: the most, the measurement kept for the page
    CHECK(early() == 1000);
    CHECK(latency().latencyTenths == 1400);
    CHECK(shell.toast == "TOO LONG: 140.0 ms \xC2\xB7 SEND EARLY 100.0 ms (THE MOST)");
    REQUIRE(r.bus.undo()); // one undo step: back to the first result
    CHECK(early() == 74);

    // MEASURE while stopped: the probe runs; picking another slot cancels it.
    r.settings.set("tracker.currentInstrument", 0, 4.0f);
    REQUIRE(router.command({"trk.measure", 4, 0, 0}));
    CHECK(latency().latencyHits == TrackerView::MidiPlay::kMeasuring);
    router.frame(32);
    r.step();
    CHECK(r.engine.engine().midi().probe().active());
    r.settings.set("tracker.currentInstrument", 0, 0.0f);
    router.frame(48);
    r.step();
    CHECK_FALSE(r.engine.engine().midi().probe().active());
    router.command({"trk.latency", 4, engine::EngineEvent::kLatencyCancelled, 0});
    CHECK(latency().latencyHits == engine::EngineEvent::kLatencyCancelled);
    CHECK(early() == 74);

    // Leaving the INSTRUMENT page cancels a running MEASURE too.
    r.settings.set("tracker.currentInstrument", 0, 4.0f);
    REQUIRE(router.command({"trk.measure", 4, 0, 0}));
    router.frame(64);
    r.step();
    CHECK(r.engine.engine().midi().probe().active());
    shell.page.id = "track.tracker";
    router.frame(80);
    r.step();
    CHECK_FALSE(r.engine.engine().midi().probe().active());
    CHECK(latency().latencyHits == engine::EngineEvent::kLatencyCancelled);
    shell.page.id = "track.instrument";

    // No result within 8 s (a lost event): NO RESULT, and MEASURE may be pressed again.
    REQUIRE(router.command({"trk.measure", 4, 0, 0}));
    router.frame(1000);
    CHECK(latency().latencyHits == TrackerView::MidiPlay::kMeasuring);
    router.frame(1000 + 8001);
    CHECK(latency().latencyHits == TrackerView::MidiPlay::kNoResult);
    r.step();
    CHECK_FALSE(r.engine.engine().midi().probe().active());
    REQUIRE(router.command({"trk.measure", 4, 0, 0}));
    router.command({"trk.latency", 4, 5, 74});

    // The LATENCY line belongs to the slot's MIDI set-up: a SEND EARLY change keeps it; another channel, the slot
    // cleared (and its undo), or another project forget it.
    CHECK(latency().latencyHits == 5);
    REQUIRE(router.command({"trk.insParam", 4, static_cast<int>(domain::InstrumentField::MidiSendEarly), 90}));
    CHECK(latency().latencyHits == 5);
    REQUIRE(router.command({"trk.insParam", 4, static_cast<int>(domain::InstrumentField::MidiChannel), 4}));
    CHECK(latency().latencyHits == TrackerView::MidiPlay::kNotMeasured);
    router.command({"trk.latency", 4, 5, 74});
    REQUIRE(router.command({"trk.instClear", 4, 0, 0}));
    router.view("tracker");
    REQUIRE(r.bus.undo());
    CHECK(latency().latencyHits == TrackerView::MidiPlay::kNotMeasured);
    router.command({"trk.latency", 4, 5, 74});
    r.bus.replaceProject(std::make_unique<model::Project>(r.bus.project())); // OPEN: a project load
    CHECK(latency().latencyHits == TrackerView::MidiPlay::kNotMeasured);
    r.bus.setApplyHook({});
    samples.detach();
}

// Fork 0.10.0 A7b: a MIDI slot on a USB host device (the unit's USB-A, the desktop's ports): the PORT list offers the
// attached further output ports by name (not the DIN / USB slots); picking one stores its name; SampleHost sends the
// hub slot it resolves to (exact name, else case-insensitive, the first attached of two with one name) and resolves it
// again when the ports change — unplugged = no port (the view says NOT CONNECTED, the slot keeps the name), replugged =
// back without the user doing anything.
TEST_CASE("app: a MIDI slot on a USB host device — PORT lists it, hot-plug re-resolves the hub slot (fork 0.10.0)",
          "[poolmidi][trk][midi]")
{
    using gui::screens::TrackerView;
    Rig r;
    r.system.add("din", "DIN", 0);
    r.system.add("usb-b", "USB-B", 1);
    r.system.add("host:a", "USB Synth");
    app::SampleHost samples(base::threads::ThreadMap {}, {}, [] { return std::filesystem::path {}; });
    samples.attach(r.engine);
    r.bus.setApplyHook([&](const edit::ChangeSet& c, const model::Project& p) { r.engine.sync().apply(c, p); });
    r.start();
    samples.setMidiPorts(r.host.get());
    app::AppContext ctx;
    ctx.bus = &r.bus;
    ctx.engine = &r.engine;
    ctx.samples = &samples;
    ctx.settings = &r.settings;
    ctx.midi = r.host.get();
    ToastHost shell;
    ctx.host = &shell;
    app::UiRouter router;
    app::registerTrackArea(router, ctx);
    shell.source = &router.values();
    r.engine.sync().installProject(r.bus.project());
    double ui = 0;
    const auto frame = [&] {
        r.step();
        samples.frame();
        router.frame(ui += 16);
        r.engine.engine().processBlock();
    };
    frame();
    REQUIRE(r.host->slots()[2]);
    const auto view = [&] { return static_cast<const TrackerView*>(router.view("tracker")); };
    const auto hostMask = [&] { return r.engine.engine().poolSettings(4).midi.hostMask; };

    REQUIRE(router.command({"trk.insMidi", 4, 0, 0}));
    REQUIRE(router.command({"trk.insParam", 4, static_cast<int>(domain::InstrumentField::MidiChannel), 2}));
    frame();
    REQUIRE(view()->midiHostCount == 1); // the further port only (DIN / USB-B are PORT's DIN / USB)
    CHECK(std::string(view()->midiHostPorts[0].data()) == "USB Synth");
    REQUIRE(router.command({"trk.insParam", 4, TrackerView::MidiField::kHostPort, 0}));
    CHECK(r.bus.project().instruments[4].midi.port == model::MidiPortSel::Host);
    CHECK(r.bus.project().instruments[4].midi.hostPort == "USB Synth");
    CHECK_FALSE(router.command({"trk.insParam", 4, TrackerView::MidiField::kHostPort, 5})); // not listed
    frame();
    CHECK(hostMask() == 1u << 2);
    CHECK(r.engine.engine().poolSettings(4).midi.portMask == 0);
    {
        const auto& m = view()->instrumentPlay[4].midi;
        CHECK(m.port == 3);
        CHECK(m.hostIndex == 0);
        CHECK(std::string(m.hostName.data()) == "USB Synth");
        CHECK(std::string(view()->instrumentNames[4].data()) == "USB Synth CH 02");
    }

    // Unplugged: no port; the slot keeps its device and the view says it is not connected.
    r.system.remove("host:a");
    frame();
    frame();
    CHECK(hostMask() == 0u);
    CHECK(r.bus.project().instruments[4].midi.hostPort == "USB Synth");
    CHECK(view()->midiHostCount == 0);
    CHECK(view()->instrumentPlay[4].midi.hostIndex == -1);
    CHECK(std::string(view()->instrumentPlay[4].midi.hostName.data()) == "USB Synth");

    // Replugged (named in other case, another id): back on its own, case-insensitive.
    r.system.add("host:b", "usb synth");
    frame();
    frame();
    CHECK(hostMask() == 1u << 2);
    CHECK(view()->instrumentPlay[4].midi.hostIndex == 0);

    // Two with the same name: the exact name wins over the case-insensitive one; of two exact ones the first slot.
    r.system.add("host:c", "USB Synth");
    frame();
    frame();
    REQUIRE(r.host->slots()[3]);
    CHECK(hostMask() == 1u << 3); // exact beats "usb synth" in slot 2
    CHECK(r.host->hostPortSlot("USB Synth") == 3);
    CHECK(view()->instrumentPlay[4].midi.hostIndex == 1); // PORT shows the device the engine sends to (slot 3)
    r.system.add("host:d", "USB Synth");
    frame();
    frame();
    CHECK(hostMask() == 1u << 3); // the first of the exact ones
    CHECK(r.host->hostPortMask("USB Synth") == 1u << 3);
    CHECK(r.host->hostPortMask("nothing") == 0u);

    // DIN again: the host device forgotten, nothing on a host slot.
    REQUIRE(router.command({"trk.insParam", 4, static_cast<int>(domain::InstrumentField::MidiPort), 0}));
    frame();
    CHECK(hostMask() == 0u);
    CHECK(r.engine.engine().poolSettings(4).midi.portMask == 1);
    CHECK(r.bus.project().instruments[4].midi.hostPort.empty());
    samples.setMidiPorts(nullptr);
}

// Fork 0.10.0 A7b follow-up: a different device that takes a freed hub slot gets only its own slot's notes once the
// masks are sent again; a re-resolve that finds the engine's queue full is tried again next frame.
TEST_CASE("app: a MIDI host device's freed hub slot taken by another device; a full queue retries the re-resolve "
          "(fork 0.10.0)",
          "[poolmidi][trk][midi]")
{
    FakeMidi::Wire wire;
    Rig r;
    r.system.wire = &wire;
    r.system.add("din", "DIN", 0);
    r.system.add("usb-b", "USB-B", 1);
    r.system.add("host:a", "Synth A");
    app::SampleHost samples(base::threads::ThreadMap {}, {}, [] { return std::filesystem::path {}; });
    samples.attach(r.engine);
    r.bus.setApplyHook([&](const edit::ChangeSet& c, const model::Project& p) { r.engine.sync().apply(c, p); });
    r.start();
    samples.setMidiPorts(r.host.get());
    r.engine.sync().installProject(r.bus.project());
    auto& engine = r.engine.engine();
    const auto frame = [&] {
        r.step();
        samples.frame();
        engine.processBlock();
    };
    frame();
    REQUIRE(r.host->slots()[2]);
    // slot 05 → Synth A (CH 02), slot 06 → Synth B (CH 05), both by name
    REQUIRE(domain::trackerLoadMidiInstrument(r.bus, 4, 0));
    REQUIRE(domain::trackerSetInstrumentField(r.bus, 4, domain::InstrumentField::MidiChannel, 2));
    REQUIRE(domain::trackerSetMidiHostPort(r.bus, 4, "Synth A"));
    REQUIRE(domain::trackerLoadMidiInstrument(r.bus, 5, 0));
    REQUIRE(domain::trackerSetInstrumentField(r.bus, 5, domain::InstrumentField::MidiChannel, 5));
    REQUIRE(domain::trackerSetMidiHostPort(r.bus, 5, "Synth B"));
    frame();
    CHECK(engine.poolSettings(4).midi.hostMask == 1u << 2);
    CHECK(engine.poolSettings(5).midi.hostMask == 0u);

    // A goes, B (a recording port) comes in the same rescan and takes hub slot 2.
    r.system.remove("host:a");
    r.system.add("rec:b", "Synth B");
    frame();
    frame();
    REQUIRE(r.host->slots()[2]);
    REQUIRE(r.host->slots()[2]->id == "rec:b");
    CHECK(engine.poolSettings(4).midi.hostMask == 0u);
    CHECK(engine.poolSettings(5).midi.hostMask == 1u << 2);
    constexpr int kInstr = static_cast<int>(model::LockSlot::Instrument);
    std::array<float, model::kLockSlotCount> va {}, vb {};
    va[kInstr] = 4.0f;
    vb[kInstr] = 5.0f;
    const engine::notes::LockSet la {std::uint64_t {1} << kInstr, va.data(), nullptr};
    const engine::notes::LockSet lb {std::uint64_t {1} << kInstr, vb.data(), nullptr};
    const auto pad = [&](int track, const engine::notes::LockSet& l) {
        engine::notes::NoteEvent on {};
        on.track = static_cast<std::uint8_t>(track);
        on.kind = engine::notes::NoteKind::On;
        on.source = engine::notes::NoteSource::Pad;
        on.velocity = 100;
        on.locks = &l;
        REQUIRE(engine.router().push(on));
        engine.processBlock();
    };
    pad(3, la); // A's slot: nowhere (A is gone)
    CHECK(engine.midi().poolOut().heldCount() == 0);
    pad(4, lb); // B's slot: hub slot 2
    CHECK(engine.midi().poolOut().heldCount() == 1);
    CHECK(r.host->endPoolNotes());
    {
        std::lock_guard lock(wire.m);
        const auto& b = wire.bytes;
        CHECK(std::find(b.begin(), b.end(), std::uint8_t {0x94}) != b.end()); // B's CH 05 On
        CHECK(std::find(b.begin(), b.end(), std::uint8_t {0x91}) == b.end()); // nothing of A's CH 02
    }

    // B goes while the engine's queue is full: the re-resolve waits and is tried again next frame.
    r.system.remove("rec:b");
    r.host->frame(r.now += 16); // the port list changed
    while (r.engine.bridge().control(engine::bridge::ControlId::MidiPoolAllOff, 0.0f))
    {
    }
    samples.frame(); // refused: the queue is full
    for (int i = 0; i < 128; ++i)
        engine.processBlock(); // drained
    CHECK(engine.poolSettings(5).midi.hostMask == 1u << 2); // not sent yet
    samples.frame(); // again
    engine.processBlock();
    CHECK(engine.poolSettings(5).midi.hostMask == 0u);
    samples.setMidiPorts(nullptr);
}
