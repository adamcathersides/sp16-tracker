// The model and its reflection table.
#include "model/Reflect.h"

#include <catch_amalgamated.hpp>

#include <set>
#include <string>

TEST_CASE("model: the reflection table covers every struct with unique, stable tags", "[model]")
{
    STATIC_REQUIRE(model::reflectionComplete<model::Project>());
    STATIC_REQUIRE(model::reflectionComplete<model::Track>());
    STATIC_REQUIRE(model::fieldCount<model::Track>() == 25); // − category (10), motionRec (14), motion (27), trackerInstrument (100)
    std::set<std::string_view> names;
    model::forEachField<model::Track>([&](const auto& f) { names.insert(f.name); });
    CHECK(names.size() == 25);
    CHECK_FALSE(names.contains("category"));
    CHECK_FALSE(names.contains("motion"));
    CHECK_FALSE(names.contains("motionRec"));
    CHECK_FALSE(names.contains("trackerInstrument"));
    STATIC_REQUIRE(model::fieldCount<model::Pattern>() == 4); // − cells (4), locks (5), trackLength (7)
    CHECK(names.contains("insertFx"));
    CHECK(model::structName<model::Scene>() == "Scene");
}

TEST_CASE("model: a new project has the manual's defaults", "[model]")
{
    const auto p = model::newProject();
    CHECK(p->settings.tempo == 120.0);
    CHECK(p->scenes[0].tracks[0].type == model::TrackType::Sample);
    CHECK(p->scenes[0].tracks[0].midi.notes[0] == 60);
    CHECK(p->scenes[0].tracks[0].midi.cc1[0].cc == 7);
    CHECK(p->scenes[0].tracks[0].midi.cc2[5].cc == 76);
    CHECK(p->scenes[0].tracks[0].midi.program == 0); // no OFF (plan §9.5)
    CHECK(p->scenes[15].patterns[15].length == 16);
    CHECK(p->scenes[3].patterns[2].xfadeB[8]); // XFADER: 9–16 in group B
    CHECK_FALSE(p->scenes[3].patterns[2].xfadeB[7]);
    CHECK(p->midi.output.channels[15] == 16);
    CHECK_FALSE(p->scenes[0].bpm.has_value());
}
