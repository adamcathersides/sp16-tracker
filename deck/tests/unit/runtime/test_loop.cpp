// deck::runtime::Loop on the headless platform: it hands panel events to the control hook, draws through the draw
// hook on the platform's display, and ends after runSeconds or on quit().
#include "deck/boards/sp16/Board.h"
#include "deck/boards/sp16/Controls.h"
#include "deck/platforms/headless/HeadlessPlatform.h"
#include "deck/runtime/Loop.h"

#include <catch_amalgamated.hpp>

#include <vector>

TEST_CASE("runtime loop: control events, frames through the draw hook, and the end")
{
    deck::hal::setAppIdentity({"looptest", "Loop test"});
    auto created = deck::platform::headless::create({{"display", "offscreen"}, {"data_root", DECK_ARTIFACT_DIR}});
    REQUIRE(created.ok());
    auto& platform = static_cast<deck::platform::headless::HeadlessPlatform&>(*created.value());
    platform.scriptedPanel().inject({deck::hal::ControlEvent::Kind::Press, deck::sp16::Control::Play, 1, 0, 0});

    deck::runtime::Loop loop(platform, {.runSeconds = 0.2, .frameHz = 60.0}, nullptr);
    std::vector<deck::hal::Control> controls;
    int draws = 0;
    loop.setControlHook([&](const deck::hal::ControlEvent& e) { controls.push_back(e.control); });
    loop.setDrawHook([&](deck::hal::RenderSurface& s) {
        ++draws;
        CHECK(s.size().width == deck::sp16::kScreenWidth);
        return true;
    });
    const auto r = loop.run();
    CHECK(r.frames >= 2);
    CHECK(draws == static_cast<int>(r.frames));
    CHECK(r.panelEvents == 1);
    CHECK(controls == std::vector<deck::hal::Control> {deck::sp16::Control::Play});
    CHECK(r.signal == 0);
    CHECK_FALSE(r.windowClosed);

    deck::runtime::Loop stopped(platform, {}, nullptr);
    stopped.setFrameHook([&] { stopped.quit(); });
    CHECK(stopped.run().frames == 1);
}
