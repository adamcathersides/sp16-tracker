// The sp16plugins rules (SPEC 0.2) the host's CLAP layer keeps, one by one on the behaviour fixture: where notes go
// (4.1), note ids (4.4), wildcards and the two STOPs (4.5), gestures across a restart (6.4), the TAIL status's
// infinite tail (11.3) and what wakes a sleeping plug-in (11.5). The others are tested where their code lives: search
// order (2.3) in test_clap_scanner, the mono input (3.5) in test_clap_instance, params-v1 (7.2) in test_params_state,
// presets that name no plug-in (8.1) in test_presets; test_sp16plugins_conformance runs the kit's conformance plug-in
// through the whole host.
#include "PluginTestUtil.h"

#include <catch_amalgamated.hpp>

#include <cstdint>

using plugin::clap::DsoRegistry;
using plugin::clap::Instance;
using plugin::clap::NoteDialect;
using plugin::clap::Role;
using plugintest::AudioThread;
using plugintest::Block;
using NK = engine::notes::NoteKind;

namespace
{
struct Rig
{
    DsoRegistry reg;
    AudioThread audio;
    std::unique_ptr<Instance> inst;
    FixtureIntrospect* fx = nullptr;
    engine::BlockContext ctx {};
    Block out;

    explicit Rig(const char* id = "test.synth.clap", int statusMode = 0)
    {
        auto r = Instance::create(reg, plugintest::behaviourFixture(), id, Role::Instrument);
        REQUIRE(r);
        inst = std::move(r.value());
        fx = &plugintest::introspect(*inst);
        fx->reset();
        fx->statusMode = statusMode;
        fx->releaseFrames = 0;
        REQUIRE(inst->activate(44100.0));
    }
    bool block(std::initializer_list<engine::notes::NoteEvent> events = {})
    {
        out = Block {};
        audio.run([&] {
            for (const auto& e : events)
                inst->pushNote(e);
            out.wrote = inst->process(ctx, nullptr, nullptr, out.l.data(), out.r.data());
        });
        return out.wrote;
    }
};
} // namespace

TEST_CASE("sp16plugins 4.1: notes go to the first port with the CLAP dialect, whatever it prefers",
          "[plugin][sp16plugins][notes]")
{
    SECTION("CLAP and MIDI, MIDI preferred: CLAP events")
    {
        Rig rig("test.synth.midipref");
        CHECK(rig.inst->noteDialect() == NoteDialect::Clap);
        rig.block({plugintest::note(NK::On, 0, 60, 100, 1)});
        CHECK(rig.fx->noteOns == 1);
        CHECK(rig.fx->midiNoteOns == 0);
        CHECK(rig.fx->lastNotePort == 0);
    }
    SECTION("port 0 MIDI only, port 1 CLAP: CLAP events on port 1")
    {
        Rig rig("test.synth.port2");
        CHECK(rig.inst->noteDialect() == NoteDialect::Clap);
        rig.block({plugintest::note(NK::On, 0, 60, 100, 1)});
        CHECK(rig.fx->noteOns == 1);
        CHECK(rig.fx->midiNoteOns == 0);
        CHECK(rig.fx->lastNotePort == 1);
        rig.block({plugintest::note(NK::Off, 0, 60, 0, 1)});
        CHECK(rig.fx->lastOffPort == 1);
    }
    SECTION("MIDI only: MIDI 1.0 on that port")
    {
        Rig rig("test.synth.midi");
        CHECK(rig.inst->noteDialect() == NoteDialect::Midi);
        rig.block({plugintest::note(NK::On, 0, 60, 100, 1)});
        CHECK(rig.fx->midiNoteOns == 1);
        CHECK(rig.fx->lastNotePort == 0);
    }
}
