// RENDER AUDIO through the router: the "render" view's host renders the current pattern (MIX) and a stem on offline
// engines in the frame hook and writes the WAV files into RenderedAudio; render.* preferences are router values;
// refusals report why.
#include "app/Document.h"
#include "app/UiRouter.h"
#include "app/views/Areas.h"

#include "gui/screens/render/RenderHost.h"
#include "model/Project.h"

#include <catch_amalgamated.hpp>

#include <filesystem>

namespace fs = std::filesystem;

TEST_CASE("Frame area: RENDER AUDIO writes the batch's files")
{
    const auto dir = fs::path(APP_ARTIFACT_DIR) / "app" / "frame-render";
    fs::remove_all(dir);
    fs::create_directories(dir);
    app::Document::Config dc;
    dc.dataDir = dir;
    dc.autosave = false;
    app::Document doc(dc);
    (void) doc.start(0);
    auto p = model::newProject();
    p->scenes[0].patterns[0].length = 16;
    doc.bus().replaceProject(std::move(p));
    app::AppContext context;
    context.bus = &doc.bus();
    context.document = &doc;
    app::UiRouter router;
    app::registerFrameArea(router, context);

    const auto* view = static_cast<const gui::screens::RenderView*>(router.view("render"));
    REQUIRE(view != nullptr);
    REQUIRE(view->host != nullptr);
    auto& host = *view->host;
    auto& values = router.values();
    REQUIRE(values.spec("render.bitDepth") != nullptr);
    CHECK(values.get("render.bitDepth", 0) == 1.0f); // 24-bit
    values.set("render.bitDepth", 0, 0.0f);         // 16-bit

    gui::screens::RenderRequest req;
    CHECK_FALSE(host.start(req));
    CHECK_FALSE(host.status().error.empty());
    req.mix = true;
    req.destination = 1;
    CHECK_FALSE(host.start(req)); // no external location
    req.destination = 0;
    req.arrangement = true;
    CHECK_FALSE(host.start(req)); // the arrangement is empty
    req.arrangement = false;
    req.tracks = 1u << 2; // + track 3
    REQUIRE(host.start(req));
    CHECK(host.status().busy);
    CHECK(host.status().count == 2);
    CHECK_FALSE(host.start(req)); // busy
    for (int frame = 0; frame < 10000 && host.status().busy; ++frame)
        router.frame(frame);
    const auto& s = host.status();
    CHECK_FALSE(s.busy);
    CHECK_FALSE(s.failed);
    CHECK(s.written == 2);
    CHECK(s.finished == 1);
    CHECK(s.bars == 1.0);
    CHECK(s.bpm == Catch::Approx(120.0));
    REQUIRE(fs::exists(dir / "RenderedAudio" / "Untitled_01_01_1.wav"));
    REQUIRE(fs::exists(dir / "RenderedAudio" / "Untitled_01_01_T03_1.wav"));
    CHECK(fs::file_size(dir / "RenderedAudio" / "Untitled_01_01_1.wav") == 44 + 88200 * 4); // 16-bit stereo, 1 bar
    CHECK(s.lastFile.find("T03") != std::string::npos);

    // Cancel stops the batch.
    REQUIRE(host.start(req));
    host.cancel();
    router.frame(0);
    CHECK_FALSE(host.status().busy);
    CHECK(host.status().cancelled);
    CHECK(host.status().finished == 2);
}
