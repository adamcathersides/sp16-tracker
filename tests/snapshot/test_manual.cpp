// The user manual's screenshots (site/src/assets/shots). Hidden from the normal run ([.manual]); `scripts/manual-shots.sh`
// runs it and converts the frames to PNG. Each case opens a screen over demo data that looks like a real song and
// writes <MANUAL_SHOTS or artifacts/manual>/<name>.ppm. Nothing is asserted beyond the screen opening.
#include "snapshot/Screens.h"

#include "deck/boards/sp16/Controls.h"
#include "gui/core/Layout.h"
#include "gui/core/Touch.h"
#include "gui/screens/render/RenderColumns.h"
#include "gui/screens/render/RenderHost.h"
#include "snapshot/LocalColumns.h"
#include "gui/screens/tracker/ArrangerView.h"
#include "gui/screens/tracker/PhraseView.h"
#include "gui/screens/tracker/TrackerView.h"
#include "gui/screens/utility/UtilityView.h"

#include <algorithm>
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <filesystem>
#include <string>

namespace
{
using gui::screens::TrackerCellKind;
using gui::screens::TrackerView;

std::string shotPath(const char* name)
{
    const char* env = std::getenv("MANUAL_SHOTS");
    const std::filesystem::path dir = env != nullptr ? std::filesystem::path(env)
                                                     : std::filesystem::path(APP_ARTIFACT_DIR) / "manual";
    std::filesystem::create_directories(dir);
    return (dir / (std::string(name) + ".ppm")).string();
}

void shot(snapshot::ShellFixture& fx, const char* name)
{
    snapshot::writePpm(snapshot::render(fx.settle()), shotPath(name));
}

void name(TrackerView& v, int slot, const char* text, TrackerView::InstrumentKind kind = TrackerView::InstrumentKind::Sample)
{
    std::snprintf(v.instrumentNames[static_cast<std::size_t>(slot)].data(), TrackerView::kNameChars, "%s", text);
    v.instrumentState[static_cast<std::size_t>(slot)] = 2;
    v.instrumentKind[static_cast<std::size_t>(slot)] = kind;
    v.instrumentCount = std::max(v.instrumentCount, slot + 1);
}

void put(TrackerView& v, int t, int r, int note, int vol, int ins, int slice = -1)
{
    auto& c = v.cells[static_cast<std::size_t>(t)][static_cast<std::size_t>(r)];
    c.kind = TrackerCellKind::Full;
    c.note = static_cast<std::int16_t>(note);
    c.velocity = static_cast<std::uint8_t>(vol);
    c.instrument = static_cast<std::int8_t>(ins);
    c.slice = static_cast<std::int16_t>(slice);
}

void off(TrackerView& v, int t, int r)
{
    auto& c = v.cells[static_cast<std::size_t>(t)][static_cast<std::size_t>(r)];
    c = {};
    c.note = -2;
}

// A small drum-and-bass style song: 64 rows, 8 tracks in use, instruments 01–08 (07 a plug-in synth).
TrackerView& song()
{
    static TrackerView v;
    v = {};
    v.songMode = true;
    v.patternLength = 64;
    v.songPattern = 0;
    name(v, 0, "Kick 909");
    name(v, 1, "Snare Tight");
    name(v, 2, "Hat Closed");
    name(v, 3, "Hat Open");
    name(v, 4, "Amen Break");
    name(v, 5, "Sub Bass");
    name(v, 6, "Poly Synth", TrackerView::InstrumentKind::Plugin);
    name(v, 7, "Vox Chop");
    v.instrumentPlay[4].slices = 16;
    v.instrumentPhrases[5] = 1;
    for (int r = 0; r < 64; ++r)
    {
        if (r % 16 == 0 || r % 16 == 10)
            put(v, 0, r, 60, 0x7F, r == 0 ? 0 : -1);
        if (r % 16 == 8)
            put(v, 1, r, 60, 0x70, r == 8 ? 1 : -1);
        if (r % 2 == 0)
            put(v, 2, r, 60, r % 4 == 0 ? 0x60 : 0x38, r == 0 ? 2 : -1);
        if (r % 16 == 14)
            put(v, 2, r, 60, 0x50, 3);
    }
    const int breakSlices[] = {0, 0, 2, 4, 1, 6, 2, 3};
    for (int i = 0; i < 8; ++i)
        put(v, 3, i * 8, 60, 0x68, i == 0 ? 4 : -1, breakSlices[i]);
    const int bass[] = {36, 36, 39, 41, 43, 41, 39, 34};
    for (int i = 0; i < 8; ++i)
    {
        put(v, 4, i * 8, bass[i], 0x70, i == 0 ? 5 : -1);
        off(v, 4, i * 8 + 6);
    }
    put(v, 5, 0, 63, 0x50, 6);
    put(v, 5, 16, 67, 0x50, -1);
    put(v, 5, 32, 70, 0x50, -1);
    put(v, 5, 48, 65, 0x50, -1);
    off(v, 5, 62);
    put(v, 6, 12, 72, 0x60, 7);
    put(v, 6, 44, 72, 0x60, -1);
    v.patternUsed = 0b1111;
    return v;
}

void trackNames(snapshot::ShellFixture& fx)
{
    static const char* names[] = {"KICK", "SNARE", "HATS", "BREAK", "BASS", "SYNTH", "VOX"};
    auto& st = fx.shell->state();
    for (int t = 0; t < 7; ++t)
    {
        st.tracks[static_cast<std::size_t>(t)].ownName = names[t];
        st.tracks[static_cast<std::size_t>(t)].name = names[t];
        st.tracks[static_cast<std::size_t>(t)].hasContent = true;
    }
}

void context(snapshot::ShellFixture& fx, int slot, const char* label, bool plugin = false)
{
    auto& st = fx.shell->state();
    st.pool = slot;
    st.poolName.set(label);
    st.poolPlugin = plugin;
    st.positionCaption = "POS \xC2\xB7 PAT \xC2\xB7 ROW";
    st.position.set("00:00:08");
    st.bpm.set("172.0");
    fx.values.set("tracker.currentInstrument", 0, static_cast<float>(slot));
}

void press(snapshot::ShellFixture& fx, hal::Control c, int value = 0)
{
    fx.shell->dispatch({hal::ControlEvent::Kind::Press, c, static_cast<std::int16_t>(value)}, fx.now);
    fx.shell->dispatch({hal::ControlEvent::Kind::Release, c, 0}, fx.now);
}
void hold(snapshot::ShellFixture& fx, hal::Control c, bool down)
{
    fx.shell->dispatch({down ? hal::ControlEvent::Kind::Press : hal::ControlEvent::Kind::Release, c, 0}, fx.now);
}
void turn(snapshot::ShellFixture& fx, hal::Control c, int detents)
{
    fx.shell->dispatch({hal::ControlEvent::Kind::Turn, c, static_cast<std::int16_t>(detents)}, fx.now);
}
} // namespace

TEST_CASE("manual: TRACKER", "[.manual]")
{
    snapshot::ShellFixture fx;
    auto& v = song();
    fx.views["tracker"] = &v;
    trackNames(fx);
    context(fx, 0, "Kick 909");
    fx.values.set("tracker.view", 0, 0.0f);
    REQUIRE(fx.shell->open("track.tracker"));
    shot(fx, "tracker");

    // Playing, FOLLOW on: the band is the playing row.
    v.playStep = 9;
    fx.shell->state().playing = true;
    shot(fx, "tracker-playing");
    v.playStep = 0;
    fx.shell->state().playing = false;

    // FULL view on the BREAK track: the Sxx column.
    turn(fx, sp16::Control::Knob2, 3);
    turn(fx, sp16::Control::Knob6, 1);
    shot(fx, "tracker-full");
    turn(fx, sp16::Control::Knob6, 3); // COMPACT
    shot(fx, "tracker-compact");
    turn(fx, sp16::Control::Knob6, 1); // RAIN
    shot(fx, "tracker-rain");
    turn(fx, sp16::Control::Knob6, -5); // back to AUTO
    turn(fx, sp16::Control::Knob2, -3);

    // EDIT on with a marked block.
    press(fx, sp16::Control::Rec);
    hold(fx, sp16::Control::Shift, true);
    press(fx, sp16::Control::Bar1);
    hold(fx, sp16::Control::Shift, false);
    turn(fx, sp16::Control::Knob2, 2);
    turn(fx, sp16::Control::Knob1, 7);
    shot(fx, "tracker-edit-block");

    // A muted track.
    v.tracks[2].muted = true;
    fx.shell->state().tracks[2].muted = true;
    shot(fx, "tracker-mute");
    v.tracks[2].muted = false;
    fx.shell->state().tracks[2].muted = false;

    // Track scopes, LARGE, playing: a waveform per sounding track (made up here: no audio in the snapshot tests).
    fx.values.set("tracker.scope", 0, 2.0f);
    fx.values.set("tracker.scopeMeter", 0, 1.0f);
    {
        gui::MeterSnapshot m; // levels to match the waveforms below
        const float lv[] = {0.8f, 0.45f, 0.2f, 0.5f, 0.3f, 0.35f};
        for (int t = 0; t < 6; ++t)
            m.trackPeak[static_cast<std::size_t>(t)] = {lv[t], lv[t] * 0.9f};
        fx.shell->feeds().supply(m, gui::PlayheadSnapshot {});
    }
    auto& sc = fx.shell->feeds().scopesToFill();
    std::uint32_t noise = 12345;
    for (int i = 0; i < gui::ScopeSnapshot::kPoints; ++i)
    {
        const double x = i;
        noise = noise * 1664525u + 1013904223u;
        const double n = static_cast<double>(noise >> 8) / static_cast<double>(1u << 24) * 2.0 - 1.0;
        const auto put8 = [&](int t, double y) {
            sc.wave[static_cast<std::size_t>(t)][static_cast<std::size_t>(i)] =
                static_cast<std::int8_t>(std::lround(std::clamp(y, -1.0, 1.0) * 127.0));
        };
        put8(0, 0.9 * std::sin(x * 0.06) * std::exp(-x / 400.0));                  // kick: a low decaying sine
        put8(1, 0.5 * n * std::exp(-x / 300.0) + 0.2 * std::sin(x * 0.25));      // snare: noise + body
        put8(2, 0.25 * n);                                                        // hats
        put8(3, 0.6 * (std::fmod(x * 0.035, 1.0) * 2.0 - 1.0));                   // bass: a saw
        put8(4, std::sin(x * 0.12) >= 0 ? 0.35 : -0.35);                          // lead: a square
        put8(5, 0.4 * std::sin(x * 0.09) + 0.2 * std::sin(x * 0.27));            // pad
    }
    fx.shell->feeds().setScopesLive(true);
    v.playStep = 9;
    fx.shell->state().playing = true;
    shot(fx, "tracker-waveforms");
    v.playStep = 0;
    fx.shell->state().playing = false;
    fx.values.set("tracker.scope", 0, 0.0f);
    fx.values.set("tracker.scopeMeter", 0, 0.0f);
}

TEST_CASE("manual: POOL", "[.manual]")
{
    snapshot::ShellFixture fx;
    auto& v = song();
    fx.views["tracker"] = &v;
    trackNames(fx);
    context(fx, 4, "Amen Break");
    REQUIRE(fx.shell->open("track.tracker"));
    fx.settle();
    REQUIRE(fx.shell->open("pool"));
    shot(fx, "pool");
}

TEST_CASE("manual: LIVE", "[.manual]")
{
    snapshot::ShellFixture fx;
    auto& v = song();
    v.kit[3] = 4;
    v.kit[7] = 7;
    fx.views["tracker"] = &v;
    trackNames(fx);
    context(fx, 4, "Amen Break");
    REQUIRE(fx.shell->open("track.jam"));
    shot(fx, "live-kit");
    static gui::screens::ArrangerView live;
    live = {};
    live.live = 0;
    live.queued = 2;
    fx.views["arranger"] = &live;
    v.livePlaying = 0;
    v.liveQueued = 2;
    fx.shell->state().playing = true;
    shot(fx, "live-queue");
    fx.views.erase("arranger");
    v.livePlaying = -1;
    v.liveQueued = -2;
    fx.shell->state().playing = false;
    fx.shell->state().padMode = 4;
    shot(fx, "live-keys");
    fx.shell->state().padMode = 3;
    shot(fx, "live-slices");
}

TEST_CASE("manual: ARRANGER", "[.manual]")
{
    snapshot::ShellFixture fx;
    static gui::screens::ArrangerView a;
    a = {};
    a.count = 6;
    a.implicit = false;
    const int pats[] = {0, 0, 1, 2, 1, 3};
    for (int i = 0; i < 6; ++i)
    {
        a.pattern[static_cast<std::size_t>(i)] = static_cast<std::uint8_t>(pats[i]);
        a.rows[static_cast<std::size_t>(i)] = pats[i] == 3 ? 32 : 64;
        a.hasNotes[static_cast<std::size_t>(i)] = 1;
    }
    a.playingPos = 2;
    a.playRow = 21;
    a.editedPattern = 1;
    const char* names[] = {"Intro", "Intro", "Verse", "Chorus", "Verse", "Break"};
    const int colours[] = {0x3A7FD0, 0x3A7FD0, 0xE0A030, 0xD04050, 0xE0A030, 0x8A5CD0}; // 0xRRGGBB (the picker)
    for (int i = 0; i < 6; ++i)
    {
        std::snprintf(a.name[static_cast<std::size_t>(i)].data(), a.name[0].size(), "%s", names[i]);
        a.colour[static_cast<std::size_t>(i)] = colours[i];
    }
    fx.views["arranger"] = &a;
    auto& v = song();
    fx.views["tracker"] = &v;
    context(fx, 0, "Kick 909");
    REQUIRE(fx.shell->open("track.arranger"));
    shot(fx, "arranger");
    // The colour picker on PAT 02 (Chorus), with recent colours.
    a.recent = {0xD04050, 0xE0A030, 0x3A7FD0, 0x8A5CD0, 0x30B080};
    a.recentCount = 5;
    fx.shell->state().colourPattern = 2;
    fx.shell->state().colourStart = 0xD04050;
    REQUIRE(fx.shell->open("track.patternColour"));
    fx.shell->dispatch({hal::ControlEvent::Kind::Turn, sp16::Control::Knob1, 3}, fx.now); // a new hue, WAS kept
    shot(fx, "pattern-colour");
}

TEST_CASE("manual: INSTRUMENT MENU, CHANNEL menu, LOAD INSTRUMENT", "[.manual]")
{
    snapshot::ShellFixture fx;
    auto& v = song();
    fx.views["tracker"] = &v;
    trackNames(fx);
    context(fx, 4, "Amen Break");
    REQUIRE(fx.shell->open("instrument.menu"));
    shot(fx, "instrument-menu");
    context(fx, 6, "Poly Synth", true);
    REQUIRE(fx.shell->open("instrument.menu"));
    shot(fx, "instrument-menu-plugin");
    fx.shell->state().selectedTrack = 5;
    REQUIRE(fx.shell->open("channel.menu"));
    shot(fx, "channel-menu");
    context(fx, 8, "");
    fx.shell->state().browseInstrument = 8;
    REQUIRE(fx.shell->open("track.browseInstrument"));
    shot(fx, "load-instrument");
}

TEST_CASE("manual: PHRASE", "[.manual]")
{
    snapshot::ShellFixture fx;
    static gui::screens::PhraseView p;
    p = {};
    p.note.fill(gui::screens::PhraseView::kNoNote);
    p.velocity.fill(110);
    p.instrument = 5;
    p.phrase = 0;
    p.phraseCount = 1;
    p.playing = 0;
    std::snprintf(p.name.data(), p.name.size(), "Sub Bass");
    p.lines = 16;
    p.lpb = 4;
    const int arp[] = {60, -1, 72, -1, 67, -1, 72, 60, -1, 72, -1, 70, -1, 67, -1, -2};
    for (int i = 0; i < 16; ++i)
        p.note[static_cast<std::size_t>(i)] = arp[i] == -2 ? gui::screens::PhraseView::kNoteOff
                                              : arp[i] < 0  ? gui::screens::PhraseView::kNoNote
                                                            : static_cast<decltype(p.note)::value_type>(arp[i]);
    fx.views["tracker.phrase"] = &p;
    context(fx, 5, "Sub Bass");
    REQUIRE(fx.shell->open("track.phrase"));
    shot(fx, "phrase");
}

TEST_CASE("manual: PHRASE chords", "[.manual]")
{
    snapshot::ShellFixture fx;
    static gui::screens::PhraseView p;
    p = {};
    p.note.fill(gui::screens::PhraseView::kNoNote);
    p.velocity.fill(110);
    for (auto& col : p.extraNote)
        col.fill(gui::screens::PhraseView::kNoNote);
    for (auto& col : p.extraVelocity)
        col.fill(110);
    p.instrument = 5;
    p.phrase = 0;
    p.phraseCount = 1;
    p.playing = 0;
    std::snprintf(p.name.data(), p.name.size(), "Pad Chords");
    p.lines = 16;
    p.lpb = 4;
    p.columns = 4;
    p.chordsPlay = true;
    // C minor 7 on line 0 and 8, F major 7 on line 4 and 12 (root, third, fifth, seventh).
    const int chords[4][4] = {{48, 51, 55, 58}, {53, 57, 60, 64}, {48, 51, 55, 58}, {53, 57, 60, 64}};
    for (int k = 0; k < 4; ++k)
        for (int c = 0; c < 4; ++c)
        {
            const auto n = static_cast<std::int8_t>(chords[k][c]);
            const auto line = static_cast<std::size_t>(k * 4);
            if (c == 0)
                p.note[line] = n;
            else
                p.extraNote[static_cast<std::size_t>(c - 1)][line] = n;
        }
    fx.views["tracker.phrase"] = &p;
    context(fx, 5, "Pad Chords");
    REQUIRE(fx.shell->open("track.phrase"));
    shot(fx, "phrase-chords");
}

TEST_CASE("manual: other pages", "[.manual]")
{
    snapshot::ShellFixture fx;
    auto& v = song();
    fx.views["tracker"] = &v;
    trackNames(fx);
    context(fx, 4, "Amen Break");
    fx.shell->state().fxInstrument = 4;
    const char* pages[][2] = {{"track.playback", "playback"},        {"track.playback.setSlice", "set-slice"},
                              {"track.ampEnvelope", "amp-envelope"}, {"track.fx1", "fx1"},
                              {"track.lfo", "lfo"},                  {"sampling.edit", "sampling"},
                              {"sampling.live", "live-sampling"},   {"track.instrument", "instrument"}};
    for (const auto& pg : pages)
    {
        // From the TRACKER through the INSTRUMENT MENU, as on the unit (the breadcrumb shows that way).
        REQUIRE(fx.shell->open("track.tracker"));
        fx.settle();
        if (std::string_view(pg[0]) != "track.instrument")
        {
            REQUIRE(fx.shell->open("instrument.menu"));
            fx.settle();
        }
        fx.shell->state().fxInstrument = 4;
        if (fx.shell->open(pg[0]))
            shot(fx, pg[1]);
    }
    fx.shell->state().fxInstrument = -1;
    REQUIRE(fx.shell->open("track.tracker"));
    fx.settle();
    const char* global[][2] = {{"mixer", "mixer"}, {"xyfx", "xyfx"}, {"project", "project"}};
    for (const auto& pg : global)
        if (fx.shell->open(pg[0]))
            shot(fx, pg[1]);
    // 0.3.0: UTILITY › ABOUT with the logo.
    static const gui::screens::utility::UtilityView about = []
    {
        gui::screens::utility::UtilityView info;
        info.version = "0.3.0";
        return info;
    }();
    fx.views[std::string(gui::screens::utility::kUtilityView)] = &about;
    if (fx.shell->open("utility.info"))
        shot(fx, "about");
    // 0.6.1: UTILITY › AUDIO with NETWORK AUDIO streaming MAIN + TRACKS (the section at the page's end).
    static const gui::screens::utility::UtilityView net = []
    {
        gui::screens::utility::UtilityView nv;
        nv.network = true;
        nv.netStatus = "DHCP 192.168.1.50";
        nv.sshStatus = "OFF";
        nv.webStatus = "OFF";
        nv.streamDest = "192.168.1.20";
        nv.streamStatus = "5 STREAMS TO 192.168.1.20:5004  38.2 Mbit/s";
        return nv;
    }();
    fx.views[std::string(gui::screens::utility::kUtilityView)] = &net;
    fx.values.set("stream.on", 0, 1.0f);
    fx.values.set("stream.channels", 0, 1.0f);
    REQUIRE(fx.shell->open("track.tracker")); // the breadcrumb: TRACKER › UTILITY › AUDIO, not via ABOUT
    fx.settle();
    if (fx.shell->open("utility") && fx.shell->open("utility.audio"))
    {
        turn(fx, sp16::Control::Selector, 30); // down to the last row (STREAM)
        shot(fx, "network-audio");
    }
}

TEST_CASE("manual: RENDER AUDIO", "[.manual]")
{
    snapshot::LocalFixture fx([](std::string_view key) {
        return snapshot::LocalColumn {gui::screens::renderColumn(key), gui::screens::renderDefault(key)};
    });
    gui::screens::RenderView view; // the song's tracks 1–4 hold notes: their stems can be rendered
    view.tracks = 0xF;
    view.freeSlots = 58;
    fx.base.views["render"] = &view;
    REQUIRE(fx.shell->open("project"));
    fx.settle();
    REQUIRE(fx.shell->open("project.renderAudio"));
    snapshot::writePpm(snapshot::render(fx.settle()), shotPath("render"));
}

// 0.10.0: MIDI instruments — LOAD INSTRUMENT with its MIDI button, the MIDI page (both knob pages), the INSTRUMENT MENU.
TEST_CASE("manual: MIDI instruments", "[.manual]")
{
    snapshot::ShellFixture fx;
    auto& v = song();
    name(v, 8, "USB Synth CH 02", TrackerView::InstrumentKind::Midi);
    auto& m = v.instrumentPlay[8].midi;
    m.port = 3; // a USB host device
    m.hostIndex = 0;
    m.hostConnected = true;
    std::snprintf(m.hostName.data(), m.hostName.size(), "USB Synth");
    m.channel = 2;
    m.program = 12;
    m.bankMsb = 1;
    m.transpose = 0;
    m.audioIn = 1;
    m.sendEarly = 74;
    m.latencyHits = 5;
    m.latencyTenths = 74;
    m.returnState = TrackerView::MidiPlay::kReturnOwn;
    m.returnTrack = 5;
    v.instrumentPlay[8].outputTrack = 5;
    v.midiHostCount = 1;
    std::snprintf(v.midiHostPorts[0].data(), v.midiHostPorts[0].size(), "USB Synth");
    fx.views["tracker"] = &v;
    trackNames(fx);

    context(fx, 9, "");
    fx.shell->state().browseInstrument = 9;
    REQUIRE(fx.shell->open("track.browseInstrument"));
    shot(fx, "load-instrument-midi");

    context(fx, 8, "USB Synth CH 02");
    fx.shell->state().poolMidi = true;
    fx.values.set("tracker.currentInstrument", 0, 8.0f);
    REQUIRE(fx.shell->open("track.instrument"));
    shot(fx, "instrument-midi");
    const auto r = gui::layout::railItemOf(4, 5); // KNOBS: page 2
    const auto lx = static_cast<std::int16_t>(std::lround((r.x + 20) / gui::touch::kToCanvas));
    const auto ly = static_cast<std::int16_t>(std::lround((r.y + 20) / gui::touch::kToCanvas));
    for (const auto phase : {gui::touch::kDown, gui::touch::kUp})
        fx.shell->dispatch({hal::ControlEvent::Kind::Touch, sp16::Control::Screen, phase, 0, 0, lx, ly}, fx.now);
    shot(fx, "instrument-midi-audio");
    REQUIRE(fx.shell->open("instrument.menu"));
    shot(fx, "instrument-menu-midi");
}
