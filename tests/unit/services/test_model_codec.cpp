// The native model codec: round trips of random projects, sparse defaults, unknown fields kept, damaged values
// reported with their paths.
#include "services/store/ModelCodec.h"

#include <catch_amalgamated.hpp>

#include <random>

using namespace services::store;
namespace cbor = services::store::cbor;

namespace
{
// Sets random values in a share of the fields of the whole tree (reflection-driven, so every field is covered).
struct Randomizer
{
    std::mt19937 rng;
    double density;

    bool pick() { return std::uniform_real_distribution<double>(0, 1)(rng) < density; }
    int number(int lo, int hi) { return std::uniform_int_distribution<int>(lo, hi)(rng); }

    template <typename T>
    void fill(T& v)
    {
        if constexpr (std::is_same_v<T, bool>)
            v = number(0, 1) == 1;
        else if constexpr (std::is_enum_v<T>)
            v = static_cast<T>(number(0, 3));
        else if constexpr (std::is_integral_v<T>)
            v = static_cast<T>(number(std::is_signed_v<T> ? -100 : 0, 120));
        else if constexpr (std::is_floating_point_v<T>)
            v = static_cast<T>(number(-1000, 1000)) / static_cast<T>(number(1, 64));
        else if constexpr (std::is_same_v<T, std::string>)
            v = "s" + std::to_string(number(0, 99999));
        else if constexpr (codec::IsOptional<T>::value)
        {
            if (number(0, 2) == 0)
                v.reset();
            else
                fill(v.emplace());
        }
        else if constexpr (codec::IsStdArray<T>::value)
        {
            for (auto& e : v)
                if (pick())
                    fill(e);
        }
        else if constexpr (codec::IsVector<T>::value)
        {
            v.resize(static_cast<std::size_t>(number(0, 3)));
            for (auto& e : v)
                fill(e);
        }
        else
            model::forEachField<T>([&](const auto& f) { if (pick()) fill(v.*(f.member)); });
    }
};

std::unique_ptr<model::Project> randomProject(unsigned seed, double density)
{
    auto p = model::newProject();
    Randomizer r {std::mt19937(seed), density};
    r.fill(*p);
    return p;
}

std::unique_ptr<model::Project> roundTrip(const model::Project& p, DecodeReport& report)
{
    const auto bytes = cbor::encode(toCbor(p));
    auto decoded = cbor::decode(bytes);
    REQUIRE(decoded.ok());
    auto out = std::make_unique<model::Project>(); // the encoding is sparse against the members' defaults
    fromCbor(decoded.value(), *out, report);
    return out;
}
} // namespace

TEST_CASE("model codec: a new project is almost empty on disk", "[services][codec]")
{
    // Every value at its member's default: an empty map.
    const auto empty = std::make_unique<model::Project>();
    CHECK(cbor::encode(toCbor(*empty)).size() == 1);
    // A new project differs only by the palette colours of its 16 scenes and 256 tracks.
    const auto p = model::newProject();
    const auto bytes = cbor::encode(toCbor(*p));
    CHECK(bytes.size() < 1200);
    auto back = std::make_unique<model::Project>();
    DecodeReport report;
    fromCbor(cbor::decode(bytes).value(), *back, report, "project");
    CHECK(report.warnings.empty());
    CHECK(*back == *p);
}

TEST_CASE("model codec: random projects round-trip exactly and deterministically", "[services][codec]")
{
    for (unsigned seed = 1; seed <= 6; ++seed)
    {
        INFO("seed " << seed);
        const auto p = randomProject(seed, seed <= 3 ? 0.05 : 0.4);
        DecodeReport report;
        const auto back = roundTrip(*p, report);
        CHECK(report.warnings.empty());
        CHECK(report.unknownFields == 0);
        CHECK(*back == *p);
        CHECK(cbor::encode(toCbor(*back)) == cbor::encode(toCbor(*p)));
    }
}

TEST_CASE("model codec: a PLUGIN FX slot's plug-in round-trips (EffectSlot tag 9)", "[services][codec][plugin]")
{
    auto p = model::newProject();
    auto& fx = p->scenes[3].tracks[7].insertFx[1];
    fx.type = model::EffectType::Plugin;
    fx.params[5] = 0.4;
    fx.bypass = true;
    fx.plugin = {"org.example.gain", "Gain", "/media/usb/Plugins/gain.clap", "sha256:0123", {}, {}};
    p->scenes[0].masterFx.type = model::EffectType::Chorus; // a PLUGIN kept while the slot holds another type
    p->scenes[0].masterFx.plugin.id = "org.example.verb";
    DecodeReport report;
    const auto back = roundTrip(*p, report);
    CHECK(report.warnings.empty());
    CHECK(back->scenes[3].tracks[7].insertFx[1] == fx);
    CHECK(back->scenes[3].tracks[7].insertFx[1].type == model::EffectType::Plugin);
    CHECK(back->scenes[3].tracks[7].insertFx[1].plugin.path == "/media/usb/Plugins/gain.clap");
    CHECK(back->scenes[0].masterFx.plugin.id == "org.example.verb");
    CHECK(*back == *p);
    const auto slot = toCbor(fx);
    REQUIRE(slot.find(9) != nullptr);
    CHECK(slot.find(9)->find(4)->asText() == "sha256:0123");
}

TEST_CASE("model codec: a PLUGIN FX slot's preset reference round-trips (PluginFx tag 5), left out when empty",
          "[services][codec][plugin]")
{
    auto p = model::newProject();
    auto& fx = p->scenes[2].sendFx;
    fx.type = model::EffectType::Plugin;
    fx.plugin.id = "org.example.verb";
    fx.plugin.state = "sha256:89ab";
    fx.plugin.preset = "file:/usr/share/verb/Hall.vstpreset#hall";
    CHECK(toCbor(fx).find(9)->find(5)->asText() == "file:/usr/share/verb/Hall.vstpreset#hall");
    DecodeReport report;
    const auto back = roundTrip(*p, report);
    CHECK(report.warnings.empty());
    CHECK(back->scenes[2].sendFx.plugin.preset == fx.plugin.preset);
    CHECK(*back == *p);
    fx.plugin.preset.clear(); // a user preset, INIT or none: not on disk
    REQUIRE(toCbor(fx).find(9) != nullptr);
    CHECK(toCbor(fx).find(9)->find(5) == nullptr);
    CHECK(toCbor(fx).find(9)->find(4) != nullptr);
}

TEST_CASE("model codec: a value equal to its own default is left out, not the type's default", "[services][codec]")
{
    model::MidiTrack m;
    CHECK(cbor::encode(toCbor(m)).size() == 1);
    m.cc1[0].cc = 0; // the default is CC 7: 0 must be written
    const auto v = toCbor(m);
    REQUIRE(v.find(9) != nullptr);
    CHECK(v.find(9)->find(0)->find(1)->asInt() == 0);
    DecodeReport report;
    model::MidiTrack back;
    fromCbor(v, back, report);
    CHECK(back == m);
}

TEST_CASE("model codec: fields of a newer build are kept and written back", "[services][codec]")
{
    auto v = toCbor(model::Track {});
    v.set(4, 90);                                       // volume
    v.set(200, cbor::Map {{1, "future"}, {2, 3.5}});    // an unknown member
    v.set(16, cbor::Map {{1, 1000}, {99, true}});       // playback with an unknown member
    DecodeReport report;
    model::Track t;
    fromCbor(v, t, report);
    CHECK(t.volume == 90);
    CHECK(t.playback.start == 1000);
    CHECK(report.unknownFields == 2);
    CHECK(t.unknown.fields.size() == 1);
    CHECK(t.playback.unknown.fields.size() == 1);
    CHECK(toCbor(t) == v); // written back as read
}

TEST_CASE("model codec: damaged values keep their defaults and are reported by path", "[services][codec]")
{
    cbor::Value scene(cbor::Map {});
    scene.set(1, 42);                                         // name: not text
    scene.set(4, cbor::Map {{2, cbor::Map {{4, "loud"}}},    // tracks[2].volume: not an integer
                            {99, cbor::Map {}}});             // track 99: no such track
    scene.set(5, cbor::Map {{0, cbor::Map {{2, cbor::Array {true, false}}}}}); // mutes: 2 of 16
    scene.set(2, 1LL << 40);                                  // colour: out of int range
    DecodeReport report;
    model::Scene s;
    fromCbor(scene, s, report, "scenes[3]");
    CHECK(s.name.empty());
    CHECK(s.tracks[2].volume == 100);
    CHECK(s.colour == -1);
    CHECK(s.patterns[0].trackMutes[0]);
    REQUIRE(report.warnings.size() == 5);
    CHECK(report.warnings[0] == "scenes[3].name: not text");
    bool sawVolume = false;
    for (const auto& w : report.warnings)
        sawVolume = sawVolume || w == "scenes[3].tracks[2].volume: not an integer";
    CHECK(sawVolume);
}

TEST_CASE("model codec: a PLUGIN track's BYPASS is written as plugin field 4 and read back; older files read OFF",
          "[services][codec][plugin]")
{
    model::Track t;
    t.type = model::TrackType::Plugin;
    t.plugin.id = "org.example.synth";
    t.plugin.bypass = true;
    const auto v = toCbor(t);
    const auto* plugin = v.find(26); // Track::plugin
    REQUIRE(plugin != nullptr);
    REQUIRE(plugin->find(4) != nullptr);
    CHECK(plugin->find(4)->asBool());
    DecodeReport report;
    model::Track back;
    fromCbor(v, back, report);
    CHECK(report.warnings.empty());
    CHECK(back.plugin.bypass);
    CHECK(back == t);

    t.plugin.bypass = false; // the default: left out, so a file of a build before BYPASS reads the same
    const auto off = toCbor(t);
    CHECK(off.find(26)->find(4) == nullptr);
    model::Track older;
    fromCbor(off, older, report);
    CHECK_FALSE(older.plugin.bypass);
}

TEST_CASE("model codec: a PLUGIN track's preset reference is plugin field 5; none is left out",
          "[services][codec][plugin]")
{
    model::Track t;
    t.type = model::TrackType::Plugin;
    t.plugin.id = "org.example.synth";
    t.plugin.state = "sha256:abc";
    t.plugin.preset = "plugin:pad";
    const auto v = toCbor(t);
    const auto* plugin = v.find(26); // Track::plugin
    REQUIRE(plugin != nullptr);
    REQUIRE(plugin->find(5) != nullptr);
    CHECK(plugin->find(5)->asText() == "plugin:pad");
    DecodeReport report;
    model::Track back;
    fromCbor(v, back, report);
    CHECK(report.warnings.empty());
    CHECK(back == t);
    t.plugin.preset.clear();
    CHECK(toCbor(t).find(26)->find(5) == nullptr); // a file of a build before presets reads the same
}

TEST_CASE("model codec: the tracker song (fork) round-trips", "[services][codec][trk]")
{
    auto p = std::make_unique<model::Project>();
    p->song.lpb = 8;
    p->song.order = {0, 1, 1, 0};
    p->song.kit = {3, -1, 7}; // P3 JAM KIT
    p->song.loopStart = 1; // ARRANGER LOOP (0.3.0, tags 7 / 8)
    p->song.loopEnd = 2;
    p->song.tracks.resize(2);
    p->song.tracks[1].noteColumns = 3;
    p->song.patterns.resize(2);
    p->song.patterns[1].rows = 256;
    p->song.patterns[1].name = "Chorus"; // ARRANGER (Developer 2026-12-11)
    p->song.patterns[1].colour = 0x3A7FD0; // 0xRRGGBB (the picker; tag 5)
    model::TrkCell c;
    c.track = 15;
    c.column = 2;
    c.row = 255;
    c.note = model::trk::kNoteOff;
    c.instrument = 127;
    c.velocity = 64;
    c.level = 32; // VOL (0.2.0, tag 10)
    c.fx1 = {'A', 0x0F};
    c.delay = -7;
    p->song.patterns[1].cells.push_back(c);
    const auto bytes = cbor::encode(toCbor(*p));
    auto back = std::make_unique<model::Project>();
    DecodeReport report;
    fromCbor(cbor::decode(bytes).value(), *back, report, "project");
    CHECK(report.warnings.empty());
    CHECK(back->song == p->song);
}

TEST_CASE("model codec: phrase columns (0.10.0) round-trip; an old phrase loads with one column, notes 2-4 empty",
          "[services][codec][phrase]")
{
    auto p = std::make_unique<model::Project>();
    p->instruments.resize(1);
    model::Phrase ph;
    ph.columns = 3;
    ph.rows.resize(4);
    ph.rows[1].note = 60;
    ph.rows[1].note2 = 64;
    ph.rows[1].velocity2 = 80;
    ph.rows[1].note3 = model::kPhraseNoteOff;
    ph.rows[1].velocity3 = 33;
    ph.rows[2].note4 = 71; // hidden by columns = 3 but kept
    ph.rows[2].velocity4 = 9;
    p->instruments[0].phrases.push_back(ph);
    const auto bytes = cbor::encode(toCbor(*p));
    auto back = std::make_unique<model::Project>();
    DecodeReport report;
    fromCbor(cbor::decode(bytes).value(), *back, report, "project");
    CHECK(report.warnings.empty());
    CHECK(back->instruments[0].phrases[0] == ph);

    // As an older build wrote it, built by hand: a phrase with only its old tags (1-5: lines, lpb, loop, base note,
    // rows) and rows with tags 1-2 only (note, velocity), no columns (tag 6), no note2-4 / velocity2-4 (tags 3-8).
    cbor::Map row0, row1;
    row0.emplace_back(cbor::Value(1), cbor::Value(50));
    row0.emplace_back(cbor::Value(2), cbor::Value(100));
    row1.emplace_back(cbor::Value(1), cbor::Value(-2));
    cbor::Array rows;
    rows.emplace_back(std::move(row0));
    rows.emplace_back(std::move(row1));
    cbor::Map oldPhrase;
    oldPhrase.emplace_back(cbor::Value(1), cbor::Value(2)); // lines
    oldPhrase.emplace_back(cbor::Value(2), cbor::Value(4)); // lpb
    oldPhrase.emplace_back(cbor::Value(3), cbor::Value(true)); // loop
    oldPhrase.emplace_back(cbor::Value(4), cbor::Value(60));   // base note
    oldPhrase.emplace_back(cbor::Value(5), cbor::Value(std::move(rows)));
    cbor::Array phrases;
    phrases.emplace_back(std::move(oldPhrase));
    cbor::Map oldInstrument;
    oldInstrument.emplace_back(cbor::Value(3), cbor::Value(std::move(phrases)));
    cbor::Array instruments;
    instruments.emplace_back(std::move(oldInstrument));
    cbor::Map oldProject;
    oldProject.emplace_back(cbor::Value(100), cbor::Value(std::move(instruments)));
    auto back2 = std::make_unique<model::Project>();
    DecodeReport report2;
    fromCbor(cbor::decode(cbor::encode(cbor::Value(std::move(oldProject)))).value(), *back2, report2, "project");
    REQUIRE(back2->instruments.size() == 1);
    REQUIRE(back2->instruments[0].phrases.size() == 1);
    const auto& q = back2->instruments[0].phrases[0];
    CHECK(q.columns == 1);
    REQUIRE(q.rows.size() == 2);
    CHECK(q.rows[0].note == 50);
    CHECK(q.rows[0].velocity == 100);
    CHECK(q.rows[1].note == model::kPhraseNoteOff);
    for (const auto& r : q.rows)
        for (int c = 1; c < 4; ++c)
        {
            CHECK(r.noteAt(c) == model::kPhraseNoNote);
            CHECK(r.velocityAt(c) == 127);
        }
}

TEST_CASE("model codec: a pattern COLOUR saved by 0.1.4–0.1.7 (tag 4, a 0–15 index) loads as no colour, the project "
          "intact (Developer 2026-12-12)",
          "[services][codec][trk]")
{
    auto p = std::make_unique<model::Project>();
    p->song.patterns.resize(2);
    p->song.patterns[1].name = "Chorus";
    p->song.patterns[1].rows = 32;
    p->song.patterns[1].unknown.fields.emplace_back(4, cbor::encode(cbor::Value(9))); // as the old build wrote it
    const auto bytes = cbor::encode(toCbor(*p));
    auto back = std::make_unique<model::Project>();
    DecodeReport report;
    fromCbor(cbor::decode(bytes).value(), *back, report, "project");
    REQUIRE(back->song.patterns.size() == 2);
    CHECK(back->song.patterns[1].colour == -1);
    CHECK(back->song.patterns[1].name == "Chorus");
    CHECK(back->song.patterns[1].rows == 32);
    CHECK(report.unknownFields == 1); // kept as it was, not an error
}

TEST_CASE("model codec: a project saved with the retired stock-import fields (Project tag 2 origin, Track tag 10 "
          "category) loads intact",
          "[services][codec]")
{
    auto p = std::make_unique<model::Project>();
    p->settings.tempo = 133.0;
    p->scenes[0].tracks[3].name = "Kick";
    cbor::Map origin; // as an import wrote ProjectOrigin: format, file, contentId
    origin.emplace_back(cbor::Value(1), cbor::Value("sp16-prj"));
    origin.emplace_back(cbor::Value(2), cbor::Value("BASIC.PRJ"));
    origin.emplace_back(cbor::Value(3), cbor::Value("sha256:00"));
    p->unknown.fields.emplace_back(2, cbor::encode(cbor::Value(std::move(origin))));
    p->scenes[0].tracks[3].unknown.fields.emplace_back(10, cbor::encode(cbor::Value("Drums")));
    const auto bytes = cbor::encode(toCbor(*p));
    auto back = std::make_unique<model::Project>();
    DecodeReport report;
    fromCbor(cbor::decode(bytes).value(), *back, report, "project");
    CHECK(report.warnings.empty());
    CHECK(report.unknownFields == 2); // kept as they were, not an error
    CHECK(back->settings.tempo == 133.0);
    CHECK(back->scenes[0].tracks[3].name == "Kick");
    CHECK(*back == *p); // written back unchanged
}

TEST_CASE("model codec: a project saved with the retired step-sequencer fields (Pattern tags 4 / 5 / 7, Track tags "
          "14 / 27 / 100, SequencerSettings tags 1–4, ProjectSettings tags 7 / 12 / 13, Project tag 4) loads intact",
          "[services][codec]")
{
    auto p = std::make_unique<model::Project>();
    p->settings.swing = 30;
    auto& pattern = p->scenes[1].patterns[2];
    pattern.length = 32;
    pattern.trackMutes[5] = true;
    pattern.unknown.fields.emplace_back(4, cbor::encode(cbor::Value(cbor::Map {{0, cbor::Map {{3, 1}}}}))); // cells
    pattern.unknown.fields.emplace_back(5, cbor::encode(cbor::Value(cbor::Array {})));                     // locks
    pattern.unknown.fields.emplace_back(7, cbor::encode(cbor::Value(cbor::Array {16, 32})));               // trackLength
    auto& track = p->scenes[1].tracks[6];
    track.volume = 80;
    track.unknown.fields.emplace_back(14, cbor::encode(cbor::Value(true))); // motionRec
    track.unknown.fields.emplace_back(100, cbor::encode(cbor::Value(3)));   // trackerInstrument
    track.seq.transpose = 7;
    track.seq.unknown.fields.emplace_back(1, cbor::encode(cbor::Value(4))); // retriggerCount
    p->settings.unknown.fields.emplace_back(7, cbor::encode(cbor::Value(true))); // playArrangement
    p->unknown.fields.emplace_back(4, cbor::encode(cbor::Value(cbor::Array {})));  // arrangement
    const auto bytes = cbor::encode(toCbor(*p));
    auto back = std::make_unique<model::Project>();
    DecodeReport report;
    fromCbor(cbor::decode(bytes).value(), *back, report, "project");
    CHECK(report.warnings.empty());
    CHECK(report.unknownFields == 8); // kept as they were, not an error
    CHECK(back->settings.swing == 30);
    CHECK(back->scenes[1].patterns[2].length == 32);
    CHECK(back->scenes[1].patterns[2].trackMutes[5]);
    CHECK(back->scenes[1].tracks[6].volume == 80);
    CHECK(back->scenes[1].tracks[6].seq.transpose == 7);
    CHECK(*back == *p); // written back unchanged
}

TEST_CASE("model codec: an instrument's freesp16 sound (fork, P1 one pool) round-trips", "[services][codec][trk]")
{
    auto p = std::make_unique<model::Project>();
    p->instruments.resize(3);
    auto& i = p->instruments[2];
    i.playback.sample = "s1";
    i.playback.start = 1000;
    i.playback.loopStart = 5000;
    i.playback.length = 3'000'000'000LL; // past 32 bits
    i.playback.loop = true;
    i.playback.reverse = true;
    i.playback.pitchCents = -1163;
    i.playback.stretch = model::StretchMode::MasterTempo;
    i.ampEnv.volume = 90;
    i.ampEnv.attack = 0.25;
    i.ampEnv.release = 0.5;
    i.ampEnv.releaseCurve = model::EnvelopeCurve::Curve;
    i.slices.gridCount = 32;
    i.slices.grids = {3, 12345, 64, 777}; // a moved point (tag 3) and an added one (kAddedTag 64)
    i.sliceNotes = true;
    auto& plug = p->instruments[1]; // M3: a PLUGIN instrument
    plug.plugin.id = "org.example.synth";
    plug.plugin.name = "Synth";
    plug.plugin.state = "sha256:abc";
    plug.outputTrack = 11;
    const auto bytes = cbor::encode(toCbor(*p));
    auto back = std::make_unique<model::Project>();
    DecodeReport report;
    fromCbor(cbor::decode(bytes).value(), *back, report, "project");
    CHECK(report.warnings.empty());
    CHECK(back->instruments == p->instruments);
    CHECK(back->instruments[0].playback.length == 0); // defaults stay defaults (freesp16: 0 = the whole sample)
    CHECK(back->instruments[1].isPlugin());
    CHECK(back->instruments[1].outputTrack == 11);
}

TEST_CASE("model codec: a MIDI instrument (fork, 0.10.0, TrackerInstrument tag 26) round-trips", "[services][codec][midi]")
{
    auto p = std::make_unique<model::Project>();
    p->instruments.resize(2);
    auto& m = p->instruments[1];
    m.midi.enabled = true;
    m.midi.port = model::MidiPortSel::Both;
    m.midi.channel = 10;
    m.midi.program = 33;
    m.midi.bankMsb = 1;
    m.midi.bankLsb = 2;
    m.midi.transpose = -12;
    m.midi.voices = model::MidiVoices::Mono;
    m.midi.audioIn = model::AudioReturn::Right;
    m.midi.sendEarlyTenthsMs = 425;
    m.outputTrack = 5;
    const auto bytes = cbor::encode(toCbor(*p));
    auto back = std::make_unique<model::Project>();
    DecodeReport report;
    fromCbor(cbor::decode(bytes).value(), *back, report, "project");
    CHECK(report.warnings.empty());
    CHECK(back->instruments == p->instruments);
    CHECK(back->instruments[1].isMidi());
    CHECK(back->instruments[1].used());
    CHECK(back->instruments[1].midi.port == model::MidiPortSel::Both);
    CHECK(back->instruments[1].midi.sendEarlyTenthsMs == 425);
    CHECK_FALSE(back->instruments[0].isMidi());
}

TEST_CASE("model codec: a MIDI slot on a USB host device (fork, 0.10.0, MidiInstrument tag 11) round-trips; older MIDI "
          "slots load without one",
          "[services][codec][midi]")
{
    auto p = std::make_unique<model::Project>();
    p->instruments.resize(1);
    auto& m = p->instruments[0];
    m.midi.enabled = true;
    m.midi.port = model::MidiPortSel::Host;
    m.midi.hostPort = "USB Synth MIDI 1";
    const auto bytes = cbor::encode(toCbor(*p));
    auto back = std::make_unique<model::Project>();
    DecodeReport report;
    fromCbor(cbor::decode(bytes).value(), *back, report, "project");
    CHECK(report.warnings.empty());
    CHECK(back->instruments == p->instruments);
    CHECK(back->instruments[0].midi.port == model::MidiPortSel::Host);
    CHECK(back->instruments[0].midi.hostPort == "USB Synth MIDI 1");

    // A MIDI slot saved before host ports (tags 1–10 only): no host port, its port as saved.
    cbor::Value old(cbor::Map {});
    old.set(1, true);
    old.set(2, 1); // USB
    old.set(3, 4);
    model::MidiInstrument in;
    DecodeReport r2;
    fromCbor(old, in, r2);
    CHECK(r2.warnings.empty());
    CHECK(in.enabled);
    CHECK(in.port == model::MidiPortSel::Usb);
    CHECK(in.channel == 4);
    CHECK(in.hostPort.empty());
    // The encoder leaves an empty host port out.
    model::MidiInstrument din;
    din.enabled = true;
    bool hasTag11 = false;
    const auto encDin = toCbor(din);
    for (const auto& [k, v] : encDin.asMap())
        hasTag11 = hasTag11 || (k == cbor::Value(11));
    CHECK_FALSE(hasTag11);
}

TEST_CASE("model codec: an instrument saved before the MIDI slot loads with midi off", "[services][codec][midi]")
{
    // The encoder leaves a default midi out (tag 26) ...
    model::TrackerInstrument plain;
    plain.playback.sample = "s1";
    const auto enc = toCbor(plain);
    bool hasTag26 = false;
    for (const auto& [k, v] : enc.asMap())
        hasTag26 = hasTag26 || (k == cbor::Value(26));
    CHECK_FALSE(hasTag26);
    // ... and an old file is exactly a map without it: hand-built from the pre-MIDI tags (name 1, phrase 4, outputTrack 19).
    cbor::Value old(cbor::Map {});
    old.set(1, "Old kick");
    old.set(4, 2);
    old.set(19, 7);
    model::TrackerInstrument in;
    DecodeReport report;
    fromCbor(old, in, report);
    CHECK(report.warnings.empty());
    CHECK(in.name == "Old kick");
    CHECK(in.phrase == 2);
    CHECK(in.outputTrack == 7);
    CHECK(in.midi == model::MidiInstrument {});
    CHECK_FALSE(in.isMidi());
}

TEST_CASE("model codec: an instrument saved before MIDI slots AND chord phrases loads as a one-column, non-MIDI slot "
          "(1.0.0 merge)",
          "[services][codec][midi][phrase]")
{
    // Hand-built as 0.9.0 wrote it: instrument tags name 1, phrases 3, phrase 4, outputTrack 19 (no midi tag 26); its
    // phrase only tags 1-5 (no columns, tag 6) and rows only note / velocity (tags 1-2, no note2-4 / velocity2-4).
    cbor::Value row(cbor::Map {});
    row.set(1, 62);
    row.set(2, 90);
    cbor::Array rows;
    rows.emplace_back(std::move(row));
    cbor::Value phrase(cbor::Map {});
    phrase.set(1, 1);
    phrase.set(2, 4);
    phrase.set(3, true);
    phrase.set(4, 60);
    phrase.set(5, cbor::Value(std::move(rows)));
    cbor::Array phrases;
    phrases.emplace_back(std::move(phrase));
    cbor::Value old(cbor::Map {});
    old.set(1, "Old lead");
    old.set(3, cbor::Value(std::move(phrases)));
    old.set(4, 0);
    old.set(19, 3);
    model::TrackerInstrument in;
    DecodeReport report;
    fromCbor(cbor::decode(cbor::encode(old)).value(), in, report);
    CHECK(report.warnings.empty());
    CHECK(in.name == "Old lead");
    CHECK(in.outputTrack == 3);
    CHECK(in.midi == model::MidiInstrument {});
    CHECK_FALSE(in.isMidi());
    REQUIRE(in.phrases.size() == 1);
    const auto& ph = in.phrases[0];
    CHECK(ph.columns == 1);
    REQUIRE(ph.rows.size() == 1);
    CHECK(ph.rows[0].note == 62);
    CHECK(ph.rows[0].velocity == 90);
    CHECK(ph.rows[0].note2 == model::kPhraseNoNote);
    CHECK(ph.rows[0].note3 == model::kPhraseNoNote);
    CHECK(ph.rows[0].note4 == model::kPhraseNoNote);
    // A MIDI slot with a chord phrase round-trips with both.
    in.midi.enabled = true;
    in.midi.channel = 5;
    in.phrases[0].columns = 3;
    in.phrases[0].rows[0].note2 = 65;
    in.phrases[0].rows[0].note3 = 69;
    model::TrackerInstrument back;
    DecodeReport report2;
    fromCbor(cbor::decode(cbor::encode(toCbor(in))).value(), back, report2);
    CHECK(report2.warnings.empty());
    CHECK(back == in);
}
