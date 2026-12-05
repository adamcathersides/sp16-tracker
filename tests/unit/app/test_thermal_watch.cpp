// ThermalWatch: one caution per crossing of 80 °C, cleared below 75 °C, the sensor read every 5 s.
#include "app/ThermalWatch.h"

#include <catch_amalgamated.hpp>

#include <optional>

using app::ThermalWatch;

TEST_CASE("thermal: one caution per crossing, read every 5 s", "[app][thermal]")
{
    ThermalWatch w;
    int reads = 0;
    float temp = 60.0f;
    const auto read = [&]
    {
        ++reads;
        return std::optional<float>(temp);
    };
    CHECK_FALSE(w.poll(0.0, read));
    CHECK_FALSE(w.poll(1000.0, read)); // not due: not read
    CHECK(reads == 1);
    temp = 81.4f;
    const auto t = w.poll(5000.0, read);
    REQUIRE(t);
    CHECK(t->find("81") != std::string::npos);
    CHECK(w.hot());
    temp = 85.0f;
    CHECK_FALSE(w.poll(10000.0, read)); // still hot: said once
    temp = 77.0f;
    CHECK_FALSE(w.poll(15000.0, read)); // above the clear level
    CHECK(w.hot());
    temp = 74.0f;
    CHECK_FALSE(w.poll(20000.0, read));
    CHECK_FALSE(w.hot());
    temp = 80.0f;
    CHECK(w.poll(25000.0, read)); // a new crossing
    CHECK_FALSE(ThermalWatch().poll(0.0, [] { return std::optional<float>(); })); // no sensor
}
