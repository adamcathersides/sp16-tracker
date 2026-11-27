// The stock exporter: an unedited import exports to the original tree exactly; edits survive export → import while
// everything else of the original (unknown properties and nodes, locks in slots freesp16 does not know, clamped
// values) stays; a project made in freesp16 exports a complete observed-schema tree that imports back the same.
// The property test of plan §11.4: import(export(import(x))) == import(x).
#include "services/interop/sp16/Exporter.h"

#include "InteropFixtures.h"
#include "services/interop/sp16/StepMatrix.h"

#include <catch_amalgamated.hpp>

#include <cstdio>
#include <set>

using namespace services::interop::sp16;
using model::LockSlot;

namespace
{
constexpr const char* kFixtures[] = {"basic", "full", "sparse", "observed", "legacy", "lfo", "midi"};

Node treeOf(const interop_test::Generated& g)
{
    auto t = readContainer(interop_test::bytesOf(g.prj));
    REQUIRE(t);
    return std::move(t.value());
}

std::unique_ptr<model::Project> importOf(const Node& tree)
{
    auto r = importTree(tree);
    REQUIRE(r);
    return std::move(r.value().project);
}

Exported exportOf(const model::Project& p, const Node* original)
{
    auto r = exportTree(p, original);
    INFO((r ? std::string() : r.error().message));
    REQUIRE(r);
    return std::move(r.value());
}

// The first difference of two trees, for the failure message ("" when equal).
std::string firstDiff(const Node& a, const Node& b, const std::string& where = "")
{
    const auto w = where + "/" + a.type;
    if (a.type != b.type)
        return w + ": type " + a.type + " vs " + b.type;
    for (std::size_t k = 0; k < std::max(a.props.size(), b.props.size()); ++k)
    {
        if (k >= a.props.size())
            return w + ": extra property " + b.props[k].first;
        if (k >= b.props.size())
            return w + ": missing property " + a.props[k].first;
        if (a.props[k].first != b.props[k].first)
            return w + ": property " + a.props[k].first + " vs " + b.props[k].first;
        if (! (a.props[k].second == b.props[k].second))
            return w + "." + a.props[k].first + ": " + describe(a.props[k].second) + " vs " +
                   describe(b.props[k].second);
    }
    for (std::size_t k = 0; k < std::max(a.children.size(), b.children.size()); ++k)
    {
        if (k >= a.children.size())
            return w + ": extra child " + b.children[k].type;
        if (k >= b.children.size())
            return w + ": missing child " + a.children[k].type;
        if (auto d = firstDiff(a.children[k], b.children[k], w); ! d.empty())
            return d;
    }
    return {};
}

std::string patternDiff(const model::Pattern& a, const model::Pattern& b)
{
    if (a.length != b.length || a.trackMutes != b.trackMutes || a.trackSolos != b.trackSolos)
        return "length / mutes / solos";
    for (int t = 0; t < base::kTracks; ++t)
        for (int s = 0; s < base::kStepsPerPattern; ++s)
            if (! (a.cells[t][s] == b.cells[t][s]))
                return "cell track " + std::to_string(t + 1) + " step " + std::to_string(s + 1) + ": trig " +
                       std::to_string(static_cast<int>(a.cells[t][s].trig)) + "/" +
                       std::to_string(static_cast<int>(b.cells[t][s].trig)) + " vel " +
                       std::to_string(a.cells[t][s].velocity) + "/" + std::to_string(b.cells[t][s].velocity);
    for (std::size_t k = 0; k < std::max(a.locks.size(), b.locks.size()); ++k)
    {
        if (k >= a.locks.size() || k >= b.locks.size())
            return "lock count " + std::to_string(a.locks.size()) + "/" + std::to_string(b.locks.size());
        const auto& x = a.locks[k];
        const auto& y = b.locks[k];
        if (! (x == y))
            return "lock " + std::to_string(k) + ": step " + std::to_string(x.step + 1) + "/" +
                   std::to_string(y.step + 1) + " track " + std::to_string(x.track + 1) + "/" +
                   std::to_string(y.track + 1) + " slot " + std::to_string(static_cast<int>(x.slot)) + "/" +
                   std::to_string(static_cast<int>(y.slot)) + " value " + std::to_string(x.value) + "/" +
                   std::to_string(y.value);
    }
    return {};
}

// The model without what an export cannot change by design (where the project came from).
void sameProject(const model::Project& a, const model::Project& b)
{
    CHECK(a.settings == b.settings);
    for (std::size_t s = 0; s < a.scenes.size(); ++s)
    {
        INFO("scene " << s + 1);
        const auto& x = a.scenes[s];
        const auto& y = b.scenes[s];
        CHECK(x.name == y.name);
        CHECK(x.colour == y.colour);
        CHECK(x.bpm == y.bpm);
        CHECK(x.routing == y.routing);
        CHECK(x.afs.value_or(a.settings.afs) == y.afs.value_or(b.settings.afs)); // none = the project's
        CHECK(x.sendFx == y.sendFx);
        CHECK(x.masterFx == y.masterFx);
        for (std::size_t t = 0; t < x.tracks.size(); ++t)
        {
            INFO("track " << t + 1);
            CHECK(x.tracks[t] == y.tracks[t]);
        }
        for (std::size_t q = 0; q < x.patterns.size(); ++q)
        {
            INFO("pattern " << q + 1 << ": " << patternDiff(x.patterns[q], y.patterns[q]));
            CHECK(x.patterns[q] == y.patterns[q]);
        }
    }
    CHECK(a.ribbon == b.ribbon);
    CHECK(a.midi == b.midi);
}

const Node* child(const Node& n, std::string_view type)
{
    for (const auto& c : n.children)
        if (c.type == type)
            return &c;
    return nullptr;
}
} // namespace

TEST_CASE("export: an unedited import gives back the original tree, for every fixture", "[services][interop]")
{
    for (const char* name : kFixtures)
    {
        INFO(name);
        INTEROP_FIXTURE(g, name);
        const auto tree = treeOf(g);
        const auto p = importOf(tree);
        const auto e = exportOf(*p, &tree);
        const auto diff = firstDiff(tree, e.tree);
        INFO(diff);
        CHECK(diff.empty());
        if (std::getenv("EXPORT_REPORT") != nullptr)
            std::printf("── %s\n%s", name, e.report.toText().c_str());
    }
}

TEST_CASE("export: import(export(import(x))) == import(x) (and the same bytes again)", "[services][interop]")
{
    for (const char* name : kFixtures)
    {
        INFO(name);
        INTEROP_FIXTURE(g, name);
        const auto tree = treeOf(g);
        const auto p = importOf(tree);
        const auto e = exportOf(*p, &tree);
        const auto again = importOf(e.tree);
        sameProject(*p, *again);
        const auto e2 = exportOf(*again, &e.tree);
        CHECK(writeContainer(e2.tree) == writeContainer(e.tree));
    }
}

TEST_CASE("export: edits survive; unknown properties, nodes and lock slots of the original stay", "[services][interop]")
{
    INTEROP_FIXTURE(g, "full");
    const auto tree = treeOf(g);
    auto p = importOf(tree);
    auto& sc = p->scenes[0];
    p->settings.tempo = 97.5;
    p->settings.swing = 60;
    sc.name = "EDIT";
    sc.tracks[0].volume = 77;
    sc.tracks[0].playback.loop = false;
    sc.tracks[0].insertFx[0].type = model::EffectType::MultiModeFilter;
    sc.tracks[0].insertFx[0].type1 = 2;
    sc.tracks[0].insertFx[0].params[0] = 0.75;
    sc.tracks[4].type = model::TrackType::As1; // a sample track becomes AS-1
    sc.tracks[4].midi.notes[0] = 36;
    sc.tracks[4].midi.length = 2.5;
    auto& pat = sc.patterns[0];
    pat.cells[0][9].trig = model::Trig::Half;
    pat.setLock({9, 0, LockSlot::Pitch, -5.0, model::LockChange::Revert});
    pat.setLock({9, 0, LockSlot::Start, 3'000'000.0, model::LockChange::Revert}); // a high part
    pat.setLock({9, 0, LockSlot::Fx1P2, 1048576.0 / kValueFull, model::LockChange::Revert}); // a 22-bit step
    pat.cells[4][0].trig = model::Trig::Full;
    pat.cells[4][0].velocity = 90;
    pat.setLock({0, 4, LockSlot::MidiNote, 40.0, model::LockChange::Revert});
    pat.clearLock(4, 0, LockSlot::Volume); // the fixture's step 5 lock

    const auto e = exportOf(*p, &tree);
    const auto q = importOf(e.tree);
    sameProject(*p, *q);
    CHECK(q->scenes[0].tracks[4].type == model::TrackType::As1);
    CHECK(q->scenes[0].patterns[0].cells[4][0].velocity == 90);

    // Kept from the original: the unknown property and node, the clamped monitor volume, the unknown track mode.
    const auto* scene0 = child(e.tree, "SceneData0");
    REQUIRE(scene0 != nullptr);
    const auto* t6 = child(*scene0, "TrackData5");
    REQUIRE(t6 != nullptr);
    REQUIRE(t6->prop("futureField") != nullptr);
    CHECK(t6->prop("futureField")->i == 123456789012);
    CHECK(child(e.tree, "MysteryData") != nullptr);
    REQUIRE(e.tree.prop("monitorVolume") != nullptr);
    CHECK(e.tree.prop("monitorVolume")->i == 300);
    const auto* t2 = child(*scene0, "TrackData1");
    REQUIRE(t2 != nullptr);
    CHECK(t2->prop("trackMode")->s == "Granular");
    // The edited track 1 kept its property spelling and order; the edited value is there.
    const auto* t1 = child(*scene0, "TrackData0");
    REQUIRE(t1 != nullptr);
    CHECK(t1->prop("volume")->i == 77);
    // Locks in slots freesp16 does not know survive an edited pattern: the fixture's step 7 slot 16 word (a
    // high part without a low one on a sample track).
    const auto* pd = child(*scene0, "PatternData0");
    REQUIRE(pd != nullptr);
    const auto recs = decodeSteps(pd->prop("Steps")->bin);
    REQUIRE(recs);
    const auto& r7 = recs.value()[recordIndex(6, 2)];
    CHECK_FALSE(r7.slots[16].empty);
    CHECK(r7.slots[16].value22 == 3);
    // The Start lock's high part.
    const auto& r10 = recs.value()[recordIndex(9, 0)];
    CHECK(r10.slots[1].value22 == 3'000'000 % kFrameBase);
    CHECK(r10.slots[16].value22 == 3'000'000 / kFrameBase);
    CHECK(r10.typeFlags == 11);
}

TEST_CASE("export: a project made in freesp16 gives a complete observed-schema tree", "[services][interop]")
{
    auto p = model::newProject();
    auto& sc = p->scenes[2];
    sc.name = "NEW";
    sc.bpm = 133.0;
    sc.tracks[1].type = model::TrackType::Midi;
    sc.tracks[1].midi.program = 0; // a real program, not OFF (I5)
    sc.tracks[1].midi.cc2[3] = {12, 99, true, {}};
    sc.tracks[2].type = model::TrackType::Thru;
    sc.tracks[3].lfo.destination = "fx1.p2";
    sc.tracks[3].insertFx[0].type = model::EffectType::Phaser;
    sc.tracks[5].ampEnv.hold = 1.0;
    sc.tracks[5].ampEnv.release = 64.0 / 128.0;
    sc.tracks[6].insertFx[1].type = model::EffectType::Ducker;
    sc.tracks[6].insertFx[1].type1 = 4;
    sc.routing.fxMode = model::FxMode::Send;
    sc.tracks[7].output = model::OutputAssign::Out56;
    auto& pat = sc.patterns[3];
    pat.length = 32;
    pat.trackMutes[2] = true;
    pat.cells[1][0].trig = model::Trig::Full;
    pat.cells[1][0].velocity = 64;
    pat.setLock({0, 1, LockSlot::Cc2P4, 101.0, model::LockChange::Revert});
    pat.setLock({0, 1, LockSlot::MidiLength, 1.5, model::LockChange::Revert});
    pat.cells[0][4].trig = model::Trig::Param;
    pat.setLock({4, 0, LockSlot::Attack, 30.0, model::LockChange::Revert});
    pat.setLock({4, 0, LockSlot::Release, 128.0, model::LockChange::Revert});
    p->settings.patternQuantize = model::QuantizeUnit::Bar;
    p->midi.output.channels[0] = 10;
    p->ribbon.user[0][2].top = 0.5;

    const auto e = exportOf(*p, nullptr);
    INFO(e.report.toText());
    CHECK(e.report.items().empty());
    const auto q = importOf(e.tree);
    sameProject(*p, *q);
    CHECK(q->scenes[2].tracks[1].midi.program == 0);

    // Every node and property a real file has (the generator's observed schema), on every track of every scene.
    INTEROP_FIXTURE(g, "observed");
    const auto real = treeOf(g);
    const auto* realScene = child(real, "SceneData15");
    const auto* ourScene = child(e.tree, "SceneData15");
    REQUIRE(realScene != nullptr);
    REQUIRE(ourScene != nullptr);
    std::function<void(const Node&, const Node&, const std::string&)> covers =
        [&](const Node& a, const Node& b, const std::string& w)
    {
        for (const auto& [k, v] : a.props)
        {
            INFO(w << "." << k);
            CHECK(b.prop(k) != nullptr);
        }
        for (const auto& c : a.children)
        {
            INFO(w << " › " << c.type);
            const auto* d = child(b, c.type);
            CHECK(d != nullptr);
            if (d != nullptr)
                covers(c, *d, w + " › " + c.type);
        }
    };
    covers(*realScene, *ourScene, "SceneData15");
    for (const char* node : {"ArrangementData0", "RibbonData", "MidiSettingData"})
    {
        INFO(node);
        REQUIRE(child(real, node) != nullptr);
        REQUIRE(child(e.tree, node) != nullptr);
        covers(*child(real, node), *child(e.tree, node), node);
    }
    for (const auto& [k, v] : real.props)
    {
        INFO("ProjectData." << k);
        CHECK(e.tree.prop(k) != nullptr);
    }
}

TEST_CASE("export: what the stock cannot hold is reported", "[services][interop]")
{
    auto p = model::newProject();
    auto& t = p->scenes[0].tracks[0];
    t.type = model::TrackType::Plugin;
    t.name = "LEAD";
    t.insertFx[0].type = model::EffectType::VintagePitch;
    t.ampEnv.hold = 127.0 / 128.0;
    t.lfo.destination = "volume";
    p->scenes[0].tracks[1].playback.sample = "sha256:abc";
    p->samples.push_back({"sha256:abc", "$Lib/a.wav", "a.wav", {}});
    auto& pat = p->scenes[0].patterns[0];
    pat.cells[2][0] = {model::Trig::Full, 80, 3, 0};
    pat.setLock({0, 2, LockSlot::LfoSpeed, 10.0, model::LockChange::Revert});
    pat.setLock({0, 2, LockSlot::Volume, 10.0, model::LockChange::Glide});
    p->arrangement.sections.push_back({});
    p->midiLearn.push_back({});

    const auto e = exportOf(*p, nullptr);
    const auto text = e.report.toText();
    INFO(text);
    for (const char* rule : {"no stock counterpart", "the stock has no track names", "freesp16's own effect",
                             "the stock has 127 steps", "no stock destination id", "sample not on the stock disk",
                             "no stock slot for this parameter", "value-change field", "per-step velocity",
                             "freesp16's own step settings", "the arranger is not exported", "MIDI learn"})
    {
        INFO(rule);
        CHECK(text.find(rule) != std::string::npos);
    }

    // The counts are what the file holds, in the importer's terms; a re-import counts the same.
    const auto& n = e.report.counts;
    CHECK(e.report.headline().starts_with("Exported 16 scenes, 256 tracks"));
    CHECK(e.report.toJson().find("\"direction\": \"export\"") != std::string::npos);
    CHECK(n.steps == 1);
    CHECK(n.locks == 1);
    CHECK(n.droppedLocks == 1);
    CHECK(n.samples == 1);
    CHECK(n.samplesMissing == 1);
    const auto again = importTree(e.tree).value();
    const auto& m = again.report.counts;
    CHECK(m.scenes == n.scenes);
    CHECK(m.tracks == n.tracks);
    CHECK(m.sampleTracks == n.sampleTracks + 1); // the PLUGIN track is written as a sample track
    CHECK(m.patterns == n.patterns);
    CHECK(m.steps == n.steps);
    CHECK(m.locks == n.locks);
    CHECK_FALSE(again.report.exported);
}

TEST_CASE("export: a version 1 original is written as version 3 (reported), its content the same", "[services][interop]")
{
    INTEROP_FIXTURE(g, "midi");
    auto tree = treeOf(g);
    interop_test::toVersion1(tree);
    const auto p = importOf(tree);
    const auto e = exportOf(*p, &tree);
    INFO(e.report.toText());
    CHECK(e.report.count(Severity::Approx) == 1);
    REQUIRE(e.tree.prop("versionNo") != nullptr);
    CHECK(e.tree.prop("versionNo")->i == 3);
    const auto q = importOf(e.tree);
    sameProject(*p, *q);
    CHECK(q->origin.sourceVersion == 3);
}
