// domain/FxEdits and domain/SampleEdits: effect type changes remember and restore the settings per type (FX-006/007),
// take the slot kind's defaults (FX-092), refuse types the slot cannot hold; SYNC converts the time knobs (FX-073);
// a sample load adds the pool entry and sets the region in one undo step, unload clears the id.
#include "domain/FxEdits.h"
#include "domain/SampleEdits.h"

#include "edit/CommandBus.h"
#include "model/Project.h"

#include <catch_amalgamated.hpp>

using model::EffectType;

TEST_CASE("domain: FX type changes keep per-type memory, defaults and the slot kind's rules", "[domain]")
{
    edit::CommandBus bus;
    const auto& fx1 = bus.project().scenes[2].tracks[4].insertFx[0];
    REQUIRE(domain::selectFxType(bus, 0, 2, 4, EffectType::InsertDelay));
    CHECK(fx1.type == EffectType::InsertDelay);
    CHECK(fx1.params[1] == Catch::Approx(0.7)); // the delay's FEEDBACK default (FX-092)
    REQUIRE(domain::setFxKnob(bus, 0, 2, 4, 1, 0.3));
    REQUIRE(domain::selectFxType(bus, 0, 2, 4, EffectType::Chorus));
    CHECK(fx1.memory.size() == 1);
    REQUIRE(domain::selectFxType(bus, 0, 2, 4, EffectType::InsertDelay));
    CHECK(fx1.params[1] == Catch::Approx(0.3)); // FX-006
    CHECK_FALSE(domain::selectFxType(bus, 0, 2, 4, EffectType::SendDelay)); // a bus effect on an insert
    CHECK_FALSE(domain::selectFxType(bus, 2, 2, 0, EffectType::InsertDelay));
    REQUIRE(domain::selectFxType(bus, 0, 2, 4, EffectType::Ducker));
    CHECK(fx1.type1 == 4); // FX-1262: the new Ducker's SOURCE is its own track

    REQUIRE(domain::setFxBypass(bus, 3, 2, 0, true));
    CHECK(bus.project().scenes[2].masterFx.bypass);
    const auto before = bus.project().scenes[2].tracks[4].insertFx[0];
    REQUIRE(domain::selectFxType(bus, 0, 2, 4, EffectType::Off));
    CHECK(fx1.params == std::array<double, 6> {}); // FX-091
    REQUIRE(bus.undo());
    CHECK(bus.project().scenes[2].tracks[4].insertFx[0] == before);
}

TEST_CASE("domain: SYNC moves the delay time to the sync grid and back", "[domain]")
{
    edit::CommandBus bus;
    REQUIRE(domain::selectFxType(bus, 1, 0, 0, EffectType::InsertDelay));
    const auto& fx2 = bus.project().scenes[0].tracks[0].insertFx[1];
    const double free = fx2.params[0];
    REQUIRE(domain::setFxOption(bus, 1, 0, 0, "sync", 1));
    CHECK(fx2.sync);
    CHECK(fx2.params[0] != Catch::Approx(free));
    CHECK(domain::fxOptionValue(fx2, "sync") == 1);
    CHECK_FALSE(domain::setFxOption(bus, 1, 0, 0, "unknownOption", 1));
}

TEST_CASE("domain: a sample load and unload are one undo step each", "[domain]")
{
    edit::CommandBus bus;
    domain::SampleLoad load;
    load.ref = {"sha256:abc", "$Lib/Samples/kick.wav", "kick", {}};
    load.frames = 1000;
    load.loopStart = 200;
    load.resetSlices = true;
    const_cast<model::Project&>(bus.project()).scenes[0].tracks[1].slices.gridCount = 4;
    REQUIRE(domain::assignSample(bus, 0, 1, load));
    const auto& pb = bus.project().scenes[0].tracks[1].playback;
    CHECK(pb.sample == "sha256:abc");
    CHECK(pb.length == 1000);
    CHECK(pb.loopStart == 200);
    CHECK(bus.project().samples.size() == 1);
    CHECK(bus.project().scenes[0].tracks[1].slices.gridCount == 16);
    CHECK_FALSE(domain::assignSample(bus, 0, 1, load)); // already so
    REQUIRE(domain::assignSample(bus, 0, 2, load));      // a second track: the pool keeps one entry
    CHECK(bus.project().samples.size() == 1);
    REQUIRE(domain::unloadSample(bus, 0, 1));
    CHECK(pb.sample.empty());
    REQUIRE(bus.undo());
    REQUIRE(bus.undo());
    REQUIRE(bus.undo());
    CHECK(bus.project().samples.empty());
    CHECK(bus.project().scenes[0].tracks[1].slices.gridCount == 4);
}
