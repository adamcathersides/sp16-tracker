#include "deck/boards/sp16/Controls.h"
#include "deck/os/Time.h"
#include "deck/platforms/headless/HeadlessPlatform.h"
#include "deck/platforms/shared/display/MemorySurface.h"
#include "deck/runtime/Loop.h"

#include <catch_amalgamated.hpp>

TEST_CASE("the headless platform boots the UI loop on a virtual clock")
{
    hal::PlatformSettings s {{"clock", "virtual"},
                             {"display", "offscreen"},
                             {"data_root", std::string(APP_ARTIFACT_DIR) + "/headless-root"}};
    auto created = hal::createPlatform({"freesp16", "freesp16"}, s);
    REQUIRE(created.ok());
    auto& p = static_cast<platform::headless::HeadlessPlatform&>(*created.value());
    REQUIRE(p.id() == "headless");
    REQUIRE(p.display() != nullptr);
    REQUIRE(p.strip() == nullptr);
    REQUIRE(p.audio().list().size() == 3);
    REQUIRE(p.midi().list().size() == 4);
    REQUIRE(p.storage().paths().data == std::string(APP_ARTIFACT_DIR) + "/headless-root/data");

    REQUIRE(p.panel()->start(nullptr).ok());
    p.scriptedPanel().tap(sp16::Control::Play);
    p.scriptedPanel().tap(sp16::knob(3), 1);

    const auto wallStart = base::os::monotonicNs();
    deck::runtime::Loop loop(p, {2.0, 60.0}, nullptr);
    const auto r = loop.run();
    REQUIRE(r.frames >= 120);
    REQUIRE(r.frames <= 122);
    REQUIRE(r.panelEvents == 4);
    REQUIRE(base::os::monotonicNs() - wallStart < 1'000'000'000); // virtual time: far faster than 2 s
}
