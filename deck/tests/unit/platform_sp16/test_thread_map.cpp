// The unit's core map (platform/sp16/boards/Sp16Board.h): the default priorities pinned to the i.MX6Q's four cores.
#include "deck/base/threads/ThreadMap.h"
#include "deck/platforms/sp16/boards/Sp16Board.h"

#include <catch_amalgamated.hpp>

using deck::base::threads::Role;

namespace
{
const Role kUnitTestRole = deck::base::threads::defineRole("unit_test_role", Role::Hotplug);
}

TEST_CASE("unit thread map follows the plan's core map")
{
    const auto m = deck::platform::imx6::boards::unitThreadMap();
    REQUIRE(m[Role::Audio].realtime);
    REQUIRE(m[Role::Audio].priority == 80);
    REQUIRE(m[Role::Audio].cores == 0b0010);
    REQUIRE(m[Role::Dsp].cores == 0b1000);
    REQUIRE(m[Role::Ui].priority == -2);
    REQUIRE(m[Role::Ui].cores == 0b0001);
    REQUIRE(m[Role::Watchdog].cores == 0b0001);
    // Core 3 is the engine helper's alone: what blocks on the stick runs on core 2.
    REQUIRE(m[Role::Stream].cores == 0b0100);
    REQUIRE(m[Role::Recorder].cores == 0b0100);
    for (std::size_t i = 0; i < deck::base::threads::roleCount(); ++i)
        if (static_cast<Role>(i) != Role::Dsp)
            REQUIRE((m[static_cast<Role>(i)].cores & 0b1000) == 0);
    for (std::size_t i = 0; i < deck::base::threads::roleCount(); ++i)
        REQUIRE(m[static_cast<Role>(i)].priority < 99); // never 99 in user space
    // An app role takes its built-in role's pinning too.
    REQUIRE(m[kUnitTestRole].cores == m[Role::Hotplug].cores);
    REQUIRE(m[kUnitTestRole].priority == m[Role::Hotplug].priority);
}
