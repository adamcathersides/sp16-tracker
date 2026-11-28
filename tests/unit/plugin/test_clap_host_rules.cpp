// The CLAP host against the plug-in rules the fixture checks (tests/fixtures/clap/FixtureProbe.h): one clap_entry init
// per library while anything uses it, start/stop_processing and an active plug-in's parameter flush on the audio
// thread, BYPASS ending the notes it would otherwise leave held, a plug-in that cannot start, and the transport fields
// the host declares.
#include "core/commands/CommandBusAccess.h"
#include "core/commands/fx/FxCommands.h"
#include "core/model/ModelOps.h"
#include "core/params/ParamRegistry.h"
#include "engine/Engine.h"
#include "services/plugin/ClapHost.h"
#include "tests/fixtures/clap/FixtureProbe.h"
#include "tests/unit/engine/EngineTestUtil.h"
#include "ui/screens/effects/ModelFxSlots.h"

#include <catch2/catch_test_macros.hpp>
#include <juce_core/juce_core.h>

#include <algorithm>
#include <array>
#include <dlfcn.h>
#include <memory>
#include <string>
#include <thread>
#include <vector>

namespace
{
using services::plugin::ClapAudioNode;

std::string fixturePath()
{
    return juce::File(CLAP_FIXTURE_DIR).getChildFile("clap_effect_fixture.clap").getFullPathName().toStdString();
}

// The test's own handle on the fixture library keeps it, and its probe, loaded for the whole test.
class Fixture
{
public:
    Fixture() : handle_(dlopen(fixturePath().c_str(), RTLD_NOW | RTLD_LOCAL))
    {
        REQUIRE(handle_ != nullptr);
        const auto probe = reinterpret_cast<ClapFixtureProbe* (*)()>(dlsym(handle_, "clap_fixture_probe"));
        REQUIRE(probe != nullptr);
        probe_ = probe();
        was = *probe_;
    }
    ~Fixture() { dlclose(handle_); }
    Fixture(const Fixture&) = delete;
    Fixture& operator=(const Fixture&) = delete;

    const ClapFixtureProbe* operator->() const noexcept { return probe_; }
    ClapFixtureProbe& probe() noexcept { return *probe_; }
    // Every call the host made was one CLAP allows in the plug-in's state at the time.
    bool inTurn() const noexcept
    {
        return probe_->outOfTurn == was.outOfTurn && probe_->strayDeinits == was.strayDeinits;
    }
    void requestFlush() const
    {
        const auto request = reinterpret_cast<void (*)()>(dlsym(handle_, "clap_fixture_request_flush"));
        REQUIRE(request != nullptr);
        request();
    }

    ClapFixtureProbe was; // the probe when the test began

private:
    void* handle_;
    ClapFixtureProbe* probe_ = nullptr;
};

std::unique_ptr<ClapAudioNode> load(const char* id, bool effect = false, bool stateOnly = false)
{
    std::string error;
    std::unique_ptr<ClapAudioNode> node(ClapAudioNode::create(fixturePath(), id, 44100, error, effect, stateOnly));
    UNSCOPED_INFO(id << ": " << error);
    return node;
}

// Runs `fn` on a thread of its own, standing in for the audio thread, and returns that thread's id.
template <class Fn> std::thread::id onAudioThread(Fn&& fn)
{
    std::thread::id id;
    std::thread(
        [&]
        {
            fn();
            id = std::this_thread::get_id();
        })
        .join();
    return id;
}
} // namespace

TEST_CASE("CLAP host: one clap_entry init per library while scans, instances and editors use it", "[plugin][clap-host]")
{
    Fixture fixture;
    {
        INFO("an earlier test left an instance of the fixture library alive");
        REQUIRE(fixture.was.instances == 0);
    }
    auto instrument = load("test.instrument");
    REQUIRE(instrument);
    CHECK(fixture->inits == fixture.was.inits + 1);

    // A plug-in rescan, a second instance and the state-only copy a knob edit uses, all while the instrument lives.
    CHECK(services::plugin::scanPluginDirectory(CLAP_FIXTURE_DIR).size() == 4);
    auto effect = load("test.stereo", true);
    CHECK(effect);
    auto editor = load("test.instrument", false, true);
    CHECK(editor);
    instrument.reset();
    editor.reset();
    CHECK(fixture->refusedInits == fixture.was.refusedInits);
    CHECK(fixture->deinits == fixture.was.deinits); // the effect still uses the library

    effect.reset();
    CHECK(fixture->inits == fixture.was.inits + 1);
    CHECK(fixture->deinits == fixture.was.deinits + 1);
    CHECK(fixture->deinitsWithLiveInstances == fixture.was.deinitsWithLiveInstances);
    CHECK(fixture->instances == fixture.was.instances);
    CHECK(fixture.inTurn());
}

TEST_CASE("CLAP host: processing starts and stops on the audio thread", "[plugin][clap-host][engine]")
{
    Fixture fixture;
    const auto track = *core::builtinParams().idOf("track.mode");
    SECTION("a track instrument the engine installs and retires")
    {
        auto engine = enginetest::make(false);
        auto& bridge = engine->bridge();
        auto node = load("test.instrument");
        REQUIRE(node);
        CHECK(fixture->starts == fixture.was.starts); // creating it on the message thread does not start it
        REQUIRE(bridge.post(engine::ObjectSwap{{engine::SwapSlot::TrackPlugin, 0, 0}, node.get()}));
        node.release(); // the engine owns this reference now
        REQUIRE(bridge.post(engine::ParamChange{track, 0, 4.0f, 0}));
        const auto audio = [&] { return onAudioThread([&] { enginetest::render(*engine, 256); }); };

        const auto first = audio();
        CHECK(fixture->starts == fixture.was.starts + 1);
        CHECK(fixture->startThread == first);
        REQUIRE(bridge.post(engine::ObjectSwap{{engine::SwapSlot::TrackPlugin, 0, 0}, nullptr}));
        const auto second = audio();
        CHECK(fixture->stops == fixture.was.stops + 1);
        CHECK(fixture->stopThread == second);
        bridge.retirePending(); // the engine's reference goes: the instance is destroyed here, off the audio thread
        CHECK(fixture->instances == fixture.was.instances);
        CHECK(fixture->stops == fixture.was.stops + 1); // the destructor found it stopped
    }
    SECTION("an FX insert the plug-in host mounts and clears")
    {
        auto setup = enginetest::fullSetup();
        setup.testTone = false;
        auto engine = std::make_unique<engine::Engine>(setup);
        engine->prepare(44100, 256);
        services::plugin::ClapHostService host(engine->bridge(), CLAP_FIXTURE_DIR, 44100);
        core::CommandBus bus;
        core::commands::replaceProject(bus, core::model::newDefaultProject());
        core::commands::setBridge(bus,
                                  [&](const auto& changes, const auto& p)
                                  {
                                      host.syncChanges(changes, p);
                                      ui::fx::forwardFxChanges(changes, p, engine->bridge());
                                  });
        const auto insert = ui::fx::pathOf(ui::fx::Slot::Fx1, 1, 1);
        bus.execute(std::make_unique<core::SelectFxType>(
            insert, core::model::EffectType::Plugin,
            core::model::PluginTrack{.path = "clap_effect_fixture.clap", .pluginId = "test.stereo"}));
        REQUIRE(host.hasEffect(0, 0));
        CHECK(fixture->starts == fixture.was.starts);
        const auto audio = [&] { return onAudioThread([&] { enginetest::render(*engine, 256); }); };

        const auto first = audio();
        CHECK(fixture->starts == fixture.was.starts + 1);
        CHECK(fixture->startThread == first);
        REQUIRE(bus.undo());
        REQUIRE_FALSE(host.hasEffect(0, 0));
        const auto second = audio();
        CHECK(fixture->stops == fixture.was.stops + 1);
        CHECK(fixture->stopThread == second);
        engine->bridge().retirePending();
        CHECK(fixture->instances == fixture.was.instances);
        CHECK(fixture->stops == fixture.was.stops + 1);
    }
    SECTION("an instrument still installed when its engine is torn down")
    {
        auto engine = enginetest::make(false);
        auto node = load("test.instrument");
        REQUIRE(node);
        REQUIRE(engine->bridge().post(engine::ObjectSwap{{engine::SwapSlot::TrackPlugin, 0, 0}, node.get()}));
        node.release();
        REQUIRE(engine->bridge().post(engine::ParamChange{track, 0, 4.0f, 0}));
        const auto audio = onAudioThread([&] { enginetest::render(*engine, 256); });
        CHECK(fixture->startThread == audio);
        engine.reset(); // no audio thread is left: the instance's destructor stops it here
        CHECK(fixture->stops == fixture.was.stops + 1);
        CHECK(fixture->stopThread == std::this_thread::get_id());
        CHECK(fixture->instances == fixture.was.instances);
    }
    CHECK(fixture->processing == fixture.was.processing);
    CHECK(fixture.inTurn());
}

TEST_CASE("CLAP host: a parameter flush the plug-in asks for reaches it on the audio thread", "[plugin][clap-host]")
{
    Fixture fixture;
    auto node = load("test.instrument");
    REQUIRE(node);
    std::array<float, 64> left{}, right{};
    const auto block = [&] { node->process({}, left.data(), right.data()); };
    // Silent long enough to sleep: the host calls process() again only when something wakes it.
    onAudioThread(
        [&]
        {
            for (int i = 0; i < 100000 && node->active(); ++i)
                block();
        });
    REQUIRE_FALSE(node->active());
    const int asleep = fixture->processCalls;
    onAudioThread(block);
    REQUIRE(fixture->processCalls == asleep);

    // CLAP lets the host deliver a requested flush by process() or by flush(), once.
    const auto delivered = [&](int processCalls)
    { return fixture->processCalls - processCalls + fixture->activeFlushes - fixture.was.activeFlushes; };

    SECTION("asleep: the request is delivered in the next audio block")
    {
        fixture.requestFlush();
        node->pollMainThread();
        CHECK(fixture->activeFlushes == fixture.was.activeFlushes); // never from the message thread while active
        const auto audio = onAudioThread(block);
        CHECK(delivered(asleep) == 1);
        if (fixture->activeFlushes != fixture.was.activeFlushes)
            CHECK(fixture->activeFlushThread == audio);
        onAudioThread(block);
        CHECK(delivered(asleep) == 1);
    }
    SECTION("bypassed: the next audio block flushes")
    {
        node->setBypassed(true);
        onAudioThread(block); // the block that chokes as BYPASS starts
        onAudioThread(block); // bypassed with nothing asked: nothing is flushed
        CHECK(fixture->activeFlushes == fixture.was.activeFlushes);
        const int bypassed = fixture->processCalls;
        fixture.requestFlush();
        node->pollMainThread();
        CHECK(fixture->activeFlushes == fixture.was.activeFlushes);
        const auto audio = onAudioThread(block);
        CHECK(fixture->processCalls == bypassed);
        CHECK(fixture->activeFlushes == fixture.was.activeFlushes + 1);
        CHECK(fixture->activeFlushThread == audio);
    }
    CHECK(fixture.inTurn());
}

TEST_CASE("CLAP host: BYPASS ends the notes an instrument was playing", "[plugin][clap-host]")
{
    Fixture fixture;
    auto node = load("test.instrument");
    REQUIRE(node);
    std::array<float, 64> left{}, right{};
    const auto block = [&] { return node->process({}, left.data(), right.data()); };
    node->noteOn(0, 60, 1.0f);
    REQUIRE(block());
    CHECK(fixture->heldKeys == fixture.was.heldKeys + 1);

    node->setBypassed(true);
    CHECK_FALSE(block()); // the block that chokes is not heard
    CHECK(fixture->chokes == fixture.was.chokes + 1);
    node->noteOff(0, 60);      // released under BYPASS: the note-off never reaches the plug-in
    node->noteOn(0, 64, 1.0f); // nor does a note struck under BYPASS
    CHECK_FALSE(block());
    node->noteOff(0, 64);
    CHECK_FALSE(block());
    CHECK(fixture->chokes == fixture.was.chokes + 1); // one choke per BYPASS
    CHECK(fixture->noteOns == fixture.was.noteOns + 1);
    CHECK(fixture->heldKeys == fixture.was.heldKeys);

    node->setBypassed(false);
    CHECK_FALSE(block()); // nothing is left sounding
    CHECK(fixture->heldKeys == fixture.was.heldKeys);
    node->noteOn(0, 62, 1.0f);
    CHECK(block());
    CHECK(fixture->heldKeys == fixture.was.heldKeys + 1);
    node->setBypassed(true); // the next BYPASS chokes again
    CHECK_FALSE(block());
    CHECK(fixture->chokes == fixture.was.chokes + 2);
    CHECK(fixture->heldKeys == fixture.was.heldKeys);
    CHECK(fixture.inTurn());
}

TEST_CASE("CLAP host: a plug-in that cannot start processing is reported once and still takes its edits",
          "[plugin][clap-host]")
{
    Fixture fixture;
    struct Restore
    {
        ClapFixtureProbe& probe;
        ~Restore() { probe.refuseStarts = false; }
    } restore{fixture.probe()};
    fixture.probe().refuseStarts = true;
    auto engine = enginetest::make(false);
    std::vector<std::string> log;
    services::plugin::ClapHostService host(engine->bridge(), CLAP_FIXTURE_DIR, 44100,
                                           [&](const std::string& line) { log.push_back(line); });
    REQUIRE(host.mount(0, 0, {.path = "clap_effect_fixture.clap", .pluginId = "test.instrument"}));
    REQUIRE(engine->bridge().post(engine::ParamChange{*core::builtinParams().idOf("track.mode"), 0, 4.0f, 0}));
    REQUIRE(engine->bridge().post(engine::TriggerNow{0, 110, 64, 0}));
    CHECK(enginetest::peak(enginetest::render(*engine, 256).l) == 0.0f);
    host.pollMainThread();
    host.pollMainThread();
    CHECK(std::count_if(log.begin(), log.end(), [](const auto& line)
                        { return line.starts_with("PLUGIN cannot start processing s=1 t=1 "); }) == 1);

    // More edits than the parameter queue holds: each reaches the plug-in by flush.
    auto* node = host.mounted(0, 0);
    REQUIRE(node);
    const auto gain = node->paramByIndex(0)->id;
    for (int i = 1; i <= 300; ++i)
    {
        REQUIRE(node->setParamValue(gain, i % 100));
        enginetest::render(*engine, 64);
    }
    CHECK_FALSE(node->parameterEditPending());
    CHECK(node->paramValue(gain) == 0.0);
    CHECK(fixture->processCalls == fixture.was.processCalls);
    CHECK(fixture->noteOns == fixture.was.noteOns);
    CHECK(fixture.inTurn());
}

TEST_CASE("CLAP host: the transport event declares the time signature it carries", "[plugin][clap-host]")
{
    Fixture fixture;
    auto node = load("test.instrument");
    REQUIRE(node);
    std::array<float, 64> left{}, right{};
    node->process({.bpm = 96.0, .playing = true}, left.data(), right.data());
    CHECK(fixture->tsigNum == 4);
    CHECK(fixture->tsigDenom == 4);
    CHECK(fixture->tempo == 96.0);
    CHECK(fixture->playing);
}
