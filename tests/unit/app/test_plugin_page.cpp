// A PLUGIN track's app side over real plug-ins: BYPASS (plugin.bypass) is an undoable track value that reaches the
// live instrument without mounting it again and survives a save; a user SAVE / SAVE AS writes the live plug-in states
// first (app::Document's before-save hook → PluginHost::saveFor).
#include "app/Document.h"
#include "app/EngineHost.h"
#include "app/ModelParamSource.h"
#include "app/PluginHost.h"
#include "base/os/Paths.h"
#include "base/os/Process.h"
#include "domain/PluginState.h"
#include "edit/CommandBus.h"
#include "edit/Commands.h"
#include "model/Project.h"
#include "params/Params.h"
#include "plugin/clap/StateFiles.h"
#include "services/store/Bundle.h"
#include "unit/plugin/PluginTestUtil.h"

#include <catch_amalgamated.hpp>

#include <filesystem>

#if defined(CLAP_FIXTURE_DIR) && defined(CLAP_PROBE_TOOL)
namespace
{
namespace fs = std::filesystem;
constexpr const char* kTestSynth = "test.synth.clap";

// Track 1 (0-based 0) of scene 1: the track the Track area's parts read without a shell. The engine here is not
// synced with the bus: it is told the type itself, so it renders the plug-in (and the plug-in hears its edits).
void makePlugin(edit::CommandBus& bus, app::EngineHost& audio, const std::string& id, const std::string& name)
{
    bus.execute(std::make_unique<edit::SetParam>(params::ParamId::TrackType,
                                                 base::Scope::ofTrack(base::SceneIndex {0}, base::TrackIndex {0}),
                                                 static_cast<double>(model::TrackType::Plugin)));
    audio.engine().router().setTrackParam(0, 0, engine::notes::TrackField::Type,
                                          static_cast<float>(model::TrackType::Plugin));
    REQUIRE(domain::plugins::setTrackPlugin(bus, 0, 0, id, name));
}

struct Rig
{
    fs::path dir = fs::path(base::os::tempDirectory()) / ("plugin-page-" + std::to_string(base::os::processId()));
    fs::path clapDir = dir / "clap", bundle = dir / "Song.sixteen";
    plugin::clap::DsoRegistry libraries;
    app::EngineHost engine {2, 0, 44100.0};
    edit::CommandBus ownBus;
    edit::CommandBus* bus = &ownBus;
    std::function<fs::path()> where = [this] { return bundle; };
    Rig()
    {
        fs::remove_all(dir);
        fs::create_directories(clapDir);
        fs::create_directories(bundle);
        fs::copy_file(fs::path(CLAP_FIXTURE_DIR) / "clap_behaviour_fixture.clap", clapDir / "synth.clap");
    }
    ~Rig() { fs::remove_all(dir); }
    std::unique_ptr<app::PluginHost> host()
    {
        app::PluginHost::Options o;
        plugintest::setProbe(o.scan, CLAP_PROBE_TOOL);
        o.scan.workDir = dir.string();
        o.searchPaths = {clapDir.string()};
        o.background = false;
        o.autosaveMs = 1u << 30; // only the saves the test asks for
        return std::make_unique<app::PluginHost>(libraries, engine.bridge(), 44100.0, *bus, where, o);
    }
    void blocks(int n = 2)
    {
        for (int k = 0; k < n; ++k)
            engine.engine().processBlock();
    }
    const model::PluginInstrument& slot() const { return bus->project().scenes[0].tracks[0].plugin; }
};
} // namespace

TEST_CASE("plugin page: BYPASS is an undoable track value that reaches the live instrument and survives a save",
          "[app][plugin][bypass]")
{
    Rig rig;
    app::Document::Config dc;
    dc.dataDir = rig.dir / "data";
    dc.resume = false;
    app::Document doc(dc);
    doc.start(0);
    rig.bus = &doc.bus();
    rig.where = [&doc] { return doc.bundle(); };
    auto host = rig.host();
    makePlugin(*rig.bus, rig.engine, kTestSynth, "Synth (CLAP notes)");
    host->frame(0, 0, -1);
    auto* node = host->tracks().node(0, 0);
    REQUIRE(node != nullptr);
    CHECK_FALSE(node->bypassed());

    app::ModelParamSource values(*rig.bus);
    REQUIRE(values.spec("plugin.bypass") != nullptr);
    const auto scope = static_cast<std::uint16_t>(0); // scene 1, track 1
    values.set("plugin.bypass", scope, 1.0f);
    CHECK(rig.slot().bypass);
    host->frame(16, 0, -1);
    CHECK(host->tracks().node(0, 0) == node); // the same instance: not mounted again
    CHECK(node->bypassed());
    CHECK(host->tracks().ref(0, 0)->bypass);
    REQUIRE(rig.bus->undo());
    CHECK_FALSE(rig.slot().bypass);
    host->frame(32, 0, -1);
    CHECK_FALSE(node->bypassed());
    REQUIRE(rig.bus->redo());
    host->frame(48, 0, -1);
    CHECK(node->bypassed());

    // Saved and opened again: still bypassed, and a plug-in mounted from it starts bypassed.
    REQUIRE(doc.save().ok());
    auto opened = services::store::openBundle(doc.bundle());
    REQUIRE(opened);
    CHECK(opened.value().project->scenes[0].tracks[0].plugin.bypass);
    CHECK_FALSE(opened.value().project->scenes[0].tracks[1].plugin.bypass);
    host.reset();
    rig.blocks(4);
    rig.engine.bridge().collect();
    host = rig.host(); // a host that mounts the project afresh: bypassed from the start
    host->frame(64, 0, -1);
    REQUIRE(host->tracks().node(0, 0) != nullptr);
    CHECK(host->tracks().node(0, 0)->bypassed());
    doc.setBeforeSave({});
}

TEST_CASE("plugin page: a user SAVE writes the live plug-in states first; SAVE AS takes them along",
          "[app][plugin][save]")
{
    Rig rig;
    app::Document::Config dc;
    dc.dataDir = rig.dir / "data";
    dc.resume = false;
    app::Document doc(dc);
    doc.start(0);
    rig.bus = &doc.bus();
    rig.where = [&doc] { return doc.bundle(); };
    auto host = rig.host();
    doc.setBeforeSave([&host](const fs::path& b) { host->saveFor(b); });
    makePlugin(*rig.bus, rig.engine, kTestSynth, "Synth (CLAP notes)");
    host->frame(0, 0, -1);
    auto& inst = host->tracks().node(0, 0)->instance();
    const auto savedId = [&](const fs::path& bundle)
    {
        auto opened = services::store::openBundle(bundle);
        REQUIRE(opened);
        return opened.value().project->scenes[0].tracks[0].plugin.state;
    };

    // The first SAVE of a new project, right after a knob turn: the state goes into the new bundle with it.
    REQUIRE(inst.setValue(1, 0.5));
    rig.blocks();
    REQUIRE(doc.save().ok());
    const auto first = savedId(doc.bundle());
    CHECK(first.rfind("sha256:", 0) == 0);
    CHECK(first == rig.slot().state);
    CHECK(fs::is_regular_file(plugin::clap::StateStore((doc.bundle() / "plugins").string()).pathOf(first)));
    CHECK_FALSE(doc.bus().dirty()); // nothing left for later

    // SAVE again right after another turn (no autosave in between): the new state, not the old one.
    REQUIRE(inst.setValue(1, 0.25));
    rig.blocks();
    REQUIRE(doc.save().ok());
    const auto second = savedId(doc.bundle());
    CHECK(second != first);
    CHECK(fs::is_regular_file(plugin::clap::StateStore((doc.bundle() / "plugins").string()).pathOf(second)));

    // SAVE AS: the state the project names is in the new bundle too; the old file keeps its own.
    const auto copy = doc.projectsDir() / "Copy.sixteen";
    REQUIRE(doc.saveAs(copy).ok());
    CHECK(doc.bundle() == copy);
    CHECK(savedId(copy) == second);
    CHECK(fs::is_regular_file(plugin::clap::StateStore((copy / "plugins").string()).pathOf(second)));
    auto reopened = plugin::clap::StateStore((copy / "plugins").string()).get(second);
    CHECK(reopened); // whole and verified against its id
    doc.setBeforeSave({});
}
#endif
