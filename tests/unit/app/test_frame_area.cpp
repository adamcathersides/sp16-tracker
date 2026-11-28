// The Frame area through app::UiRouter (no GUI, no engine): ARRANGER, SCENE MANAGER, MIXER / AFS and BPM/QUANTIZE
// commands reach the model as undoable domain edits, and their views read it back.
#include "app/UiRouter.h"
#include "app/views/Areas.h"

#include "edit/CommandBus.h"
#include "gui/screens/arranger/ArrangerView.h"
#include "gui/screens/bpmquantize/BpmQuantizeView.h"
#include "gui/screens/mixer/MixerView.h"
#include "gui/screens/scenemanager/SceneManagerView.h"
#include "model/Project.h"

#include <catch_amalgamated.hpp>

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

TEST_CASE("Frame area: ARRANGER commands and view")
{
    Rig r;
    CHECK(r.view<gui::screens::ArrangerView>("arranger").rows.empty());
    REQUIRE(r.cmd("scene.queue", 2, 5)); // no engine: the selection changes at once
    CHECK(r.p().settings.currentScene == 2);
    REQUIRE(r.cmd("arranger.insertCurrent", 0));
    REQUIRE(r.cmd("arranger.append", 2, 4)); // END OF ARRANGEMENT, REPEAT turned to 4
    CHECK_FALSE(r.cmd("arranger.insertCurrent", 5)); // past the end
    REQUIRE(r.cmd("arranger.edit", 0, 3, 1255)); // BPM 125.5
    const auto& v = r.view<gui::screens::ArrangerView>("arranger");
    REQUIRE(v.rows.size() == 2);
    CHECK(v.rows[0].scene == 2);
    CHECK(v.rows[0].pattern == 5);
    CHECK(v.rows[0].bpm == 125.5f);
    CHECK(v.rows[1].repeats == 4);
    CHECK(v.rows[1].length16 == 4 * 16);
    CHECK(v.playing == -1);

    REQUIRE(r.cmd("arranger.copy", 1));
    CHECK(r.view<gui::screens::ArrangerView>("arranger").clipboardHasRow);
    REQUIRE(r.cmd("arranger.paste", 0));
    REQUIRE(r.cmd("arranger.move", 0, 2));
    REQUIRE(r.cmd("arranger.duplicate", 0));
    REQUIRE(r.cmd("arranger.delete", 0));
    CHECK(r.p().arrangement.sections.size() == 3);
    REQUIRE(r.cmd("arranger.clear"));
    CHECK(r.p().arrangement.sections.empty());
    REQUIRE(r.cmd("edit.undo"));
    CHECK(r.p().arrangement.sections.size() == 3);
    REQUIRE(r.cmd("edit.redo"));
    CHECK(r.p().arrangement.sections.empty());
    CHECK_FALSE(r.cmd("arranger.start", 0)); // no rows, no engine
}

TEST_CASE("Frame area: SCENE MANAGER commands and view")
{
    Rig r;
    auto p = model::newProject();
    p->scenes[0].patterns[0].cells[3][0].trig = model::Trig::Full;
    p->scenes[0].patterns[0].cells[3][9].trig = model::Trig::Full;
    r.bus.replaceProject(std::move(p));

    const auto& v = r.view<gui::screens::SceneManagerView>("sceneManager");
    const auto revision = v.revision;
    REQUIRE(v.scenes.size() == 16);
    CHECK(v.scenes[0].patterns[0].hasContent);
    CHECK(v.scenes[0].patterns[0].triggers[3] == ((1ull << 0) | (1ull << 9)));
    CHECK_FALSE(v.scenes[1].hasContent);

    REQUIRE(r.cmd("scene.copy", 0));
    REQUIRE(r.cmd("scene.paste", 4));
    CHECK(r.p().scenes[4].patterns[0].cells[3][9].trig == model::Trig::Full);
    CHECK_FALSE(r.cmd("pattern.paste", 1, 1)); // the clipboard holds a scene
    REQUIRE(r.cmd("pattern.copy", 0, 0));
    REQUIRE(r.cmd("pattern.paste", 1, 2));
    REQUIRE(r.cmd("pattern.swap", 1 * 16 + 2, 1 * 16 + 3));
    CHECK(r.p().scenes[1].patterns[3].cells[3][0].trig == model::Trig::Full);
    REQUIRE(r.cmd("steps.copy", 0, 3, (9 << 8) | 1));
    REQUIRE(r.cmd("steps.paste", 2 * 16, 7, 0));
    CHECK(r.p().scenes[2].patterns[0].cells[7][0].trig == model::Trig::Full);
    REQUIRE(r.cmd("steps.delete", 0, -1, (0 << 8) | 16));
    CHECK(r.p().scenes[0].patterns[0].cells[3][0].empty());
    REQUIRE(r.cmd("track.copy", 4, 3, 1));
    REQUIRE(r.cmd("track.paste", 5, 8, 1));
    CHECK(r.p().scenes[5].patterns[0].cells[8][9].trig == model::Trig::Full);
    REQUIRE(r.cmd("track.delete", 5, 8, 1));
    REQUIRE(r.cmd("scene.swap", 4, 6));
    REQUIRE(r.cmd("scene.delete", 6));
    CHECK_FALSE(r.cmd("scene.delete", 6)); // already the default

    v.setName(3, "CHORUS");
    CHECK(r.p().scenes[3].name == "CHORUS");
    const auto& after = r.view<gui::screens::SceneManagerView>("sceneManager");
    CHECK(after.revision != revision);
    CHECK(after.scenes[3].name == "CHORUS");
    REQUIRE(r.cmd("edit.undo"));
    CHECK(r.p().scenes[3].name.empty());
}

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
