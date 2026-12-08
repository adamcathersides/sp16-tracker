// The Frame area through app::UiRouter (no GUI, no engine): ARRANGER, SCENE MANAGER, MIXER / AFS and BPM/QUANTIZE
// commands reach the model as undoable domain edits, and their views read it back.
#include "app/EngineHost.h"
#include "app/UiRouter.h"
#include "app/views/Areas.h"

#include "deck/base/rt/RealtimeContract.h"
#include "edit/CommandBus.h"
#include "gui/core/TouchStripView.h"
#include "gui/screens/bpmquantize/BpmQuantizeView.h"
#include "gui/screens/mixer/MixerView.h"
#include "model/InputCodes.h"
#include "model/Project.h"

#include <catch_amalgamated.hpp>

#include <array>
#include <string_view>
#include <vector>

namespace
{
struct Rig
{
    edit::CommandBus bus;
    app::AppContext context;
    app::UiRouter router;
    Rig()
    {
        context.bus = &bus;
        app::registerFrameArea(router, context);
    }
    bool cmd(std::string_view id, int a = 0, int b = 0, int c = 0) { return router.command({id, a, b, c}); }
    template <class T>
    const T& view(std::string_view name)
    {
        const auto* v = static_cast<const T*>(router.view(name));
        REQUIRE(v != nullptr);
        return *v;
    }
    const model::Project& p() const { return bus.project(); }
};
} // namespace

TEST_CASE("Frame area: MIXER, ANALOG FILTER and BPM/QUANTIZE")
{
    Rig r;
    auto p = model::newProject();
    p->scenes[0].sendFx.type = model::EffectType::Reverb;
    r.bus.replaceProject(std::move(p));
    const auto& m = r.view<gui::screens::MixerView>("mixer");
    CHECK(m.sendFx != "NONE");
    CHECK(m.masterFx == "NONE");
    REQUIRE(r.cmd("mixer.busPage", 1));
    CHECK(r.view<gui::screens::MixerView>("mixer").busPage == 1);

    auto& values = r.router.values();
    REQUIRE(values.spec("afs.drive") != nullptr);
    CHECK(values.get("afs.active", 0) == 0.0f);
    values.set("afs.active", 0, 1.0f);
    CHECK(r.p().settings.afs.enabled);
    values.set("afs.insertTrack", 0, 3.0f); // TRACK 3
    CHECK(r.p().settings.afs.sendTrack == 2);
    values.set("afs.insertOrder", 0, 1.0f);
    CHECK(r.p().settings.afs.routeMode == model::AfsRouteMode::Post);
    CHECK(r.p().settings.afs.sendMode == 1); // the stock send mode says POST FX too (import / export read it)
    CHECK(values.get("afs.insertOrder", 0) == 1.0f);
    CHECK(values.get("afs.processor", 0) == 0.0f); // EXTERNAL: the analog filter only
    values.set("afs.drive", 0, 300.0f); // no model field: the session keeps it
    CHECK(values.get("afs.drive", 0) == 300.0f);
    REQUIRE(r.bus.undo());
    CHECK(r.p().settings.afs.routeMode != model::AfsRouteMode::Post);

    const auto& b = r.view<gui::screens::BpmQuantizeView>("bpmQuantize");
    CHECK(b.recordQuantize == 3); // 1/16 = the default PAD QUANTIZE (STEP)
    REQUIRE(r.cmd("seq.recordQuantize", 0));
    CHECK(r.p().settings.padQuantize == model::QuantizeUnit::Off);
    CHECK(r.view<gui::screens::BpmQuantizeView>("bpmQuantize").recordQuantize == 0);
    REQUIRE(r.cmd("seq.recordQuantize", 4)); // 1/8T: recorded on the 1/16 grid, shown as chosen
    CHECK(r.p().settings.padQuantize == model::QuantizeUnit::Step);
    CHECK(r.view<gui::screens::BpmQuantizeView>("bpmQuantize").recordQuantize == 4);
    CHECK_FALSE(r.cmd("seq.recordQuantize", 9));
    REQUIRE(r.cmd("transport.metronome", 1));
    CHECK(r.view<gui::screens::BpmQuantizeView>("bpmQuantize").metronome);
    CHECK_FALSE(r.cmd("transport.nudge", 1)); // no engine
}

TEST_CASE("Frame area: ANALOG FILTER settings reach the engine's slot (scene images), DRIVE and MEASURE too")
{
    app::EngineHost host;
    edit::CommandBus bus;
    bus.setApplyHook([&host](const edit::ChangeSet& c, const model::Project& p) { host.sync().apply(c, p); });
    app::AppContext context;
    context.bus = &bus;
    context.engine = &host;
    app::UiRouter router;
    app::registerFrameArea(router, context);
    auto& values = router.values();
    auto& slot = host.engine().analogFilter();
    const auto blocks = [&host](int n) {
        for (int i = 0; i < n; ++i)
            host.engine().processBlock();
    };
    blocks(2);
    CHECK_FALSE(slot.active());

    values.set("afs.active", 0, 1.0f);
    blocks(8); // the image arrives at a block start, then the 128-sample dip
    CHECK(slot.active());
    CHECK(slot.route() == engine::afs::Route::Master);
    values.set("afs.insertTrack", 0, 5.0f); // TRACK 5
    values.set("afs.insertOrder", 0, 1.0f);
    blocks(8);
    CHECK(slot.route() == engine::afs::Route::TrackPostFx);
    CHECK(slot.track() == 4);
    REQUIRE(bus.undo()); // undo reaches the engine the same way
    blocks(8);
    CHECK(slot.route() == engine::afs::Route::TrackPreFx);

    // No loop on this device (2 outputs, no inputs): MEASURE fails, LOOP says so.
    CHECK(values.get("afs.loop", 0) == 0.0f);
    values.set("afs.ping", 0, 1.0f);
    blocks(2);
    CHECK(host.engine().analogFilter().measuredLatency() == -1);
    CHECK(values.get("afs.latency", 0) == 0.0f); // the feed is published by process(), not by processBlock()
}

TEST_CASE("EngineHost: the analog filter loop runs while the period hands it FILTER SEND and FILTER RETURN")
{
    // Which device pairs carry them is the audio layer's (audio/Patches.h); the engine sees logical channels.
    constexpr int kFrames = 256;
    app::EngineHost host;
    host.engine().analogFilter().setConfig({.active = true, .track = -1}); // MASTER through the loop
    std::vector<std::vector<float>> outs(engine::Engine::kOutputs, std::vector<float>(kFrames));
    std::vector<float> ret(kFrames, 0.25f);
    std::array<float*, engine::Engine::kOutputs> out {};
    std::array<const float*, engine::Engine::kInputs> in {};
    out[0] = outs[0].data();
    out[1] = outs[1].data();
    constexpr int fs = 2 * static_cast<int>(engine::OutPort::FilterSend);
    const auto periods = [&](int n) {
        deck::audioio::Block b;
        b.in = in.data();
        b.numIn = engine::Engine::kInputs;
        b.out = out.data();
        b.numOut = engine::Engine::kOutputs;
        b.frames = kFrames;
        for (int k = 0; k < n; ++k)
        {
            base::rt::ScopedRealtimeThread rt;
            host.process(b);
        }
    };
    periods(8);
    CHECK_FALSE(host.feed().afsLoop); // no FILTER SEND / RETURN: no loop, the master passes
    CHECK(outs[0].back() == 0.0f);

    out[fs] = outs[fs].data(); // a device plays FILTER SEND and delivers FILTER RETURN
    out[fs + 1] = outs[fs + 1].data();
    in[model::input::kInReturnL] = in[model::input::kInReturnR] = ret.data();
    periods(8);
    CHECK(host.feed().afsLoop);
    CHECK(host.feed().afsLooping);
    CHECK(outs[0].back() == 0.25f); // MAIN = the return
    CHECK(outs[fs].back() == 0.0f); // the send: the (silent) master
    out[fs] = out[fs + 1] = nullptr; // the device went away
    periods(8);
    CHECK_FALSE(host.feed().afsLoop);
}

TEST_CASE("Frame area: the touchStrip view lists the screens that took the touch strip, in the engine's order")
{
    Rig r;
    auto& values = r.router.values();
    const auto owners = [&r] {
        const auto& v = r.view<gui::TouchStripView>(gui::kTouchStripView);
        return std::vector<std::string_view>(v.owners.begin(), v.owners.begin() + v.count);
    };
    REQUIRE(values.spec("xy.strip") != nullptr);
    REQUIRE(values.spec("xf.strip") != nullptr);
    CHECK(owners().empty()); // the ribbon has it
    values.set("xy.strip", 0, 1.0f);
    CHECK(owners() == std::vector<std::string_view> {"XY FX"});
    values.set("xf.strip", 0, 1.0f); // XFADER first: it has the strip, XY FX waits
    CHECK(owners() == std::vector<std::string_view> {"XFADER", "XY FX"});
    values.set("xf.enabled", 0, 0.0f); // XFADER OFF: its STRIP takes nothing
    CHECK(owners() == std::vector<std::string_view> {"XY FX"});
    values.set("xy.strip", 0, 0.0f);
    CHECK(owners().empty());
}
