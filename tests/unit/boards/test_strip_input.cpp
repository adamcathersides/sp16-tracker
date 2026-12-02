#include "deck/boards/sp16/StripInput.h"

#include "deck/boards/sp16/Controls.h"

#include <catch_amalgamated.hpp>

using Kind = deck::hal::ControlEvent::Kind;

TEST_CASE("Strip input: contact, moves and the lift become Touch / Value / Release", "[boards][strip]")
{
    deck::sp16::StripInput in;
    deck::hal::ControlEvent e;
    CHECK_FALSE(in.translate({false, 0, 1}, e)); // a lift without a contact says nothing

    REQUIRE(in.translate({true, 40, 10}, e));
    CHECK(e.kind == Kind::Touch);
    CHECK(e.control == deck::sp16::Control::Strip);
    CHECK(e.value == 40);
    CHECK(e.source == deck::hal::kSourceStrip);
    CHECK(e.timeNs == 10);
    CHECK(in.contact());

    CHECK_FALSE(in.translate({true, 40, 11}, e)); // the same position again
    REQUIRE(in.translate({true, 90, 12}, e));
    CHECK(e.kind == Kind::Value);
    CHECK(e.value == 90);

    REQUIRE(in.translate({false, 0, 13}, e));
    CHECK(e.kind == Kind::Release);
    CHECK(e.value == 90); // the last position
    CHECK_FALSE(in.contact());
    CHECK_FALSE(in.translate({false, 0, 14}, e));

    REQUIRE(in.translate({true, 200, 15}, e)); // out of range: clamped
    CHECK(e.kind == Kind::Touch);
    CHECK(e.value == 127);
}
