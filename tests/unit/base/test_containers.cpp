#include "deck/base/FixedVector.h"
#include "deck/base/Result.h"

#include <catch_amalgamated.hpp>

using namespace deck::base;

TEST_CASE("FixedVector: bounded, no allocation")
{
    FixedVector<int, 3> v;
    REQUIRE(v.push_back(1));
    REQUIRE(v.push_back(2));
    REQUIRE(v.push_back(3));
    REQUIRE_FALSE(v.push_back(4));
    REQUIRE(v.full());
    v.eraseUnordered(0);
    REQUIRE(v.size() == 2);
    REQUIRE(v[0] == 3);
    int sum = 0;
    for (int x : v)
        sum += x;
    REQUIRE(sum == 5);
}

TEST_CASE("Result: value or error")
{
    Result<int> good = 4;
    REQUIRE(good.ok());
    REQUIRE(good.value() == 4);
    auto bad = Result<int>::failure("Could not open", "errno 2");
    REQUIRE_FALSE(bad);
    REQUIRE(bad.error().message == "Could not open");
    Result<void> fine;
    REQUIRE(fine.ok());
}
