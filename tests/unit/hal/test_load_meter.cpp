// hal::LoadMeter: the DSP load of a period thread, the last period and the peak the message thread takes once a second.
#include "hal/Audio.h"

#include <catch_amalgamated.hpp>

TEST_CASE("load meter: no period yet")
{
    hal::LoadMeter m;
    REQUIRE(m.last() == 0.0f);
    REQUIRE(m.takePeak() < 0);
}

TEST_CASE("load meter: the peak is the highest period since the last take")
{
    hal::LoadMeter m;
    m.record(300'000, 1'000'000);
    m.record(900'000, 1'000'000);
    m.record(200'000, 1'000'000);
    REQUIRE(m.last() == Catch::Approx(0.2f));
    REQUIRE(m.takePeak() == Catch::Approx(0.9f));
    REQUIRE(m.takePeak() < 0); // a new window: nothing ran since
    m.record(0, 1'000'000);    // an idle period is a period: 0, not unknown
    REQUIRE(m.takePeak() == 0.0f);
}

TEST_CASE("load meter: overruns clamp, a zero period is ignored")
{
    hal::LoadMeter m;
    m.record(50'000'000, 1'000'000); // a stall of 50 periods: shown as 10 periods' worth
    REQUIRE(m.takePeak() == Catch::Approx(10.0f));
    m.record(-5, 1'000'000);
    REQUIRE(m.takePeak() == 0.0f);
    m.record(1'000, 0);
    REQUIRE(m.takePeak() < 0);
}
