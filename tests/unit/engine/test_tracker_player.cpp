// Fork, tracker-first: engine/seq/TrackerPlayer + buildSong — rows at LPB from the start, notes with instrument and
// pitch, OFF / CUT, the order list end to end and looping, volume → velocity, delay, phrases from the instrument.
#include "engine/seq/TrackerPlayer.h"

#include "model/Project.h"
#include "model/TrackerSong.h"

#include <catch_amalgamated.hpp>

#include <algorithm>
#include <cmath>
#include <vector>

namespace
{
using engine::notes::NoteKind;
struct Sink
{
    std::vector<engine::notes::NoteEvent> events;
    bool push(const engine::notes::NoteEvent& e)
    {
        events.push_back(e);
        return true;
    }
};
model::TrkCell cell(int track, int row, int note, int instrument = -1, int volume = -1)
{
    model::TrkCell c;
    c.track = static_cast<std::uint8_t>(track);
    c.row = static_cast<std::uint16_t>(row);
    c.note = static_cast<std::int8_t>(note);
    c.instrument = static_cast<std::int16_t>(instrument);
    c.velocity = static_cast<std::int16_t>(volume);
    return c;
}
// Blocks of 1/16 quarter (64 frames each) from 0 to `until`.
Sink run(engine::seq::TrackerPlayer& tp, double until)
{
    Sink s;
    const double q = 1.0 / 16.0;
    for (double p0 = 0; p0 < until - 1e-9; p0 += q)
        tp.collect(p0, p0 + q, q / 64.0, s);
    return s;
}
constexpr int kInstr = static_cast<int>(model::LockSlot::Instrument);
} // namespace

TEST_CASE("tracker player: rows at LPB, note pitch, instrument on any track, OFF / CUT, volume", "[engine][trkplay]")
{
    model::TrackerSong song;
    song.lpb = 4;
    song.patterns.resize(1);
    song.patterns[0].rows = 16;
    song.patterns[0].cells = {cell(0, 0, 60, 3), cell(5, 1, 67, 3, 64), cell(5, 2, model::trk::kNoteOff),
                              cell(0, 3, 72), cell(0, 4, model::trk::kNoteCut)};
    song.order = {0};
    const auto img = engine::seq::buildSong(song);
    REQUIRE(img->totalRows == 16);
    engine::seq::TrackerPlayer tp;
    tp.install(img.get());
    tp.start(0.0);
    const auto s = run(tp, 1.25); // rows 0–4
    REQUIRE(s.events.size() == 5);
    CHECK(s.events[0].kind == NoteKind::On);
    CHECK(s.events[0].track == 0);
    CHECK(s.events[0].semitones == 0);
    float v = -1;
    REQUIRE(s.events[0].locks != nullptr);
    REQUIRE(s.events[0].locks->get(kInstr, v));
    CHECK(v == 3.0f);
    CHECK(s.events[1].track == 5); // the same instrument on another track
    CHECK(s.events[1].semitones == 7);
    CHECK(s.events[1].velocity == 63); // volume 64 of 128
    CHECK(s.events[2].kind == NoteKind::AllOff);
    REQUIRE(s.events[3].locks != nullptr); // no instrument: the track's last one (classic tracker)
    REQUIRE(s.events[3].locks->get(kInstr, v));
    CHECK(v == 3.0f);
    CHECK(s.events[3].semitones == 12);
    CHECK(s.events[4].kind == NoteKind::Choke);
    CHECK(tp.rowAt(1.0) == 4);
}

TEST_CASE("tracker player: the order list end to end, then it loops; delay moves a note inside its row", "[engine][trkplay]")
{
    model::TrackerSong song;
    song.lpb = 4;
    song.patterns.resize(2);
    song.patterns[0].rows = 4;
    song.patterns[0].cells = {cell(0, 0, 60)};
    song.patterns[1].rows = 8;
    auto late = cell(1, 2, 62);
    late.delay = 12; // half a row late
    song.patterns[1].cells = {late};
    song.order = {0, 1, 0}; // 4 + 8 + 4 = 16 rows = 4 quarters
    const auto img = engine::seq::buildSong(song);
    REQUIRE(img->totalRows == 16);
    CHECK(img->orderStart == std::vector<std::int32_t> {0, 4, 12});
    engine::seq::TrackerPlayer tp;
    tp.install(img.get());
    tp.start(0.0);
    Sink s;
    const double q = 1.0 / 16.0;
    for (double p0 = 0; p0 < 8.0 - 1e-9; p0 += q) // two passes
        tp.collect(p0, p0 + q, q / 64.0, s);
    REQUIRE(s.events.size() == 6); // per pass: pattern 0, pattern 1's note, pattern 0 again
    // Pattern 1's note: song row 4 + 2 = 6, half a row late → 6.5 rows = 1.625 quarters: frame 0 of that block? It
    // lands at 1.625 exactly, the start of a 1/16-quarter block.
    CHECK(s.events[1].track == 1);
    CHECK(tp.rowAt(4.0) == 0); // looped
}

TEST_CASE("tracker player: an instrument with a phrase plays the phrase, transposed by the note", "[engine][trkplay]")
{
    engine::seq::PhraseImage arp;
    arp.lines = 2;
    arp.lpb = 8;
    arp.note[0][0] = 60;
    arp.note[0][1] = 67;
    std::array<const engine::seq::PhraseImage*, engine::seq::kPhraseInstruments> table {};
    table[9] = &arp;
    model::TrackerSong song;
    song.patterns.resize(1);
    song.patterns[0].rows = 4;
    song.patterns[0].cells = {cell(2, 0, 65, 9)};
    song.order = {0};
    const auto img = engine::seq::buildSong(song);
    engine::seq::TrackerPlayer tp;
    tp.setPhraseTable(table.data(), engine::seq::kPhraseInstruments);
    tp.install(img.get());
    tp.start(0.0);
    const auto s = run(tp, 0.25); // one row = two phrase lines at LPB 8
    REQUIRE(s.events.size() == 2);
    CHECK(s.events[0].semitones == 5);  // 60 − 60 + (65 − 60)
    CHECK(s.events[1].semitones == 12); // 67 − 60 + 5
}

TEST_CASE("tracker player: Zxx — no Z = the instrument's phrase, Z00 = a plain hit, Z02 = its phrase 2", "[engine][trkplay]")
{
    engine::seq::PhraseImage def, second;
    def.lines = second.lines = 2;
    def.lpb = second.lpb = 8;
    def.note[0][0] = 60, def.note[0][1] = 67;       // the instrument's phrase: +0, +7
    second.note[0][0] = 60, second.note[0][1] = 72; // its phrase 2: +0, +12
    std::array<const engine::seq::PhraseImage*, engine::seq::kPhraseInstruments> table {};
    std::array<const engine::seq::PhraseImage*, engine::seq::kPhraseAll> all {};
    table[9] = &def;
    all[9 * engine::seq::kPhrasesPerInstrument + 0] = &def;
    all[9 * engine::seq::kPhrasesPerInstrument + 1] = &second;
    model::TrackerSong song;
    song.patterns.resize(1);
    song.patterns[0].rows = 4;
    auto z00 = cell(0, 1, 60, 9);
    z00.fx1 = {'Z', 0x00};
    auto z02 = cell(0, 2, 60, 9);
    z02.fx1 = {'Z', 0x02};
    song.patterns[0].cells = {cell(0, 0, 60, 9), z00, z02};
    song.order = {0};
    const auto img = engine::seq::buildSong(song);
    engine::seq::TrackerPlayer tp;
    tp.setPhraseTable(table.data(), engine::seq::kPhraseInstruments);
    tp.setPhraseAll(all.data());
    tp.install(img.get());
    tp.start(0.0);
    std::vector<int> ons;
    for (const auto& e : run(tp, 0.75).events) // rows 0–2
        if (e.kind == NoteKind::On)
            ons.push_back(e.semitones);
    CHECK(ons == std::vector<int> {0, 7, 0, 0, 12}); // phrase · plain hit · phrase 2
}

TEST_CASE("tracker player: an empty song is silent", "[engine][trkplay]")
{
    model::TrackerSong song;
    const auto img = engine::seq::buildSong(song);
    engine::seq::TrackerPlayer tp;
    tp.install(img.get());
    tp.start(0.0);
    CHECK(run(tp, 2.0).events.empty());
    CHECK(tp.rowAt(1.0) == -1);
}

TEST_CASE("tracker player: an empty INS repeats the track's last instrument, across patterns and the loop", "[engine][trkplay]")
{
    model::TrackerSong song;
    song.patterns.resize(2);
    song.patterns[0].rows = 4;
    song.patterns[1].rows = 4;
    // Track 0: a note with no INS first (before any instrument), then INS 2, then no INS; pattern 1 switches to 7.
    // Track 1 never names an instrument: instrument 01 (P1 one pool). Track 2: OFF does not change the instrument.
    song.patterns[0].cells = {cell(0, 0, 60), cell(0, 1, 60, 2), cell(0, 2, 62), cell(1, 0, 60),
                              cell(2, 0, 60, 4), cell(2, 1, model::trk::kNoteOff), cell(2, 2, 60)};
    song.patterns[1].cells = {cell(0, 0, 64), cell(0, 1, 64, 7), cell(0, 2, 65)};
    song.order = {0, 1};
    const auto img = engine::seq::buildSong(song);
    auto instrumentAt = [&](int row, int track) {
        for (const auto& e : img->events)
            if (e.row == row && e.track == track)
                return static_cast<int>(e.instrument);
        return -99;
    };
    CHECK(instrumentAt(0, 0) == 7); // before the first: the one track 0 ends the song with (it loops)
    CHECK(instrumentAt(1, 0) == 2);
    CHECK(instrumentAt(2, 0) == 2);
    CHECK(instrumentAt(4, 0) == 2); // pattern 1 row 0: still 2
    CHECK(instrumentAt(5, 0) == 7);
    CHECK(instrumentAt(6, 0) == 7);
    CHECK(instrumentAt(0, 1) == 0); // never named: instrument 01 (P1 one pool)
    CHECK(instrumentAt(1, 2) == -1); // OFF: no instrument of its own
    CHECK(instrumentAt(2, 2) == 4);
}

TEST_CASE("tracker player: a queued image starts where the playing one's pass ends, mid-block (P3c)", "[engine][trkplay]")
{
    model::TrackerSong song;
    song.lpb = 4;
    song.patterns.resize(2);
    song.patterns[0].rows = 6; // 1.5 quarters
    song.patterns[0].cells = {cell(0, 0, 60)};
    song.patterns[1].rows = 4;
    song.patterns[1].cells = {cell(1, 0, 62)};
    song.order = {0};
    const auto a = engine::seq::buildSong(song);
    song.order = {1};
    auto b = engine::seq::buildSong(song);
    b->livePattern = 1;
    engine::seq::TrackerPlayer tp;
    tp.install(a.get());
    tp.start(0.0);
    Sink s;
    const double q = 0.1; // blocks of 0.1 quarter
    tp.collect(0.0, 0.3, q / 64.0, s); // pattern A's row 0
    tp.queue(b.get());
    CHECK(tp.queued() == b.get());
    for (double p0 = 0.3; p0 < 1.35; p0 += 0.1) // up to 1.3–1.4: still A (its pass ends at 1.5)
        tp.collect(p0, p0 + q, q / 64.0, s);
    CHECK(tp.image() == a.get());
    tp.collect(1.47, 1.57, q / 64.0, s); // the block holding 1.5: A until 1.5, B from 1.5 (row 0 there)
    CHECK(tp.image() == b.get());
    CHECK(tp.queued() == nullptr);
    CHECK(tp.swaps() == 1);
    REQUIRE(s.events.size() == 2);
    CHECK(s.events[0].track == 0);
    CHECK(s.events[1].track == 1);
    CHECK(s.events[1].frame == static_cast<std::uint8_t>(std::lround((1.5 - 1.47) / (q / 64.0)))); // at 1.5
    CHECK(tp.rowAt(1.5) == 0);
    // Stopped: swapNow makes the queued one the song at once.
    tp.queue(a.get());
    tp.swapNow();
    CHECK(tp.image() == a.get());
    CHECK(tp.swaps() == 2);
}

TEST_CASE("tracker player: VOL and Wxx hold per track until changed, with or without a note; STOP lets go "
          "(Developer 2026-12-12)",
          "[engine][trkplay]")
{
    model::TrackerSong song;
    song.lpb = 4;
    song.patterns.resize(1);
    song.patterns[0].rows = 16;
    auto vol = cell(2, 0, 60);
    vol.level = 64; // a note with VOL
    auto volOnly = cell(2, 2, model::trk::kNoteNone);
    volOnly.level = 32; // VOL alone: no note
    auto send = cell(3, 1, model::trk::kNoteNone);
    send.fx1 = {'W', 0xFF};
    auto sendHalf = cell(3, 3, model::trk::kNoteNone);
    sendHalf.fx2 = {'W', 0x80};
    song.patterns[0].cells = {vol, send, volOnly, sendHalf};
    song.order = {0};
    const auto img = engine::seq::buildSong(song);
    engine::seq::TrackerPlayer tp;
    tp.install(img.get());
    tp.start(0.0);
    CHECK(tp.level(2) == -1);
    auto s = run(tp, 0.25); // row 0
    CHECK(tp.level(2) == 64);
    CHECK(tp.send(3) == -1);
    REQUIRE(s.events.size() == 1); // the note
    s = run(tp, 0.5); // rows 0–1 again from the start: the controls stay as set
    CHECK(tp.send(3) == 127); // FF → 127
    engine::seq::TrackerPlayer tp2;
    tp2.install(img.get());
    tp2.start(0.0);
    s = run(tp2, 1.0); // rows 0–3
    CHECK(s.events.size() == 1); // VOL / Wxx alone play no note
    CHECK(tp2.level(2) == 32);
    CHECK(tp2.level(0) == -1); // other tracks untouched
    CHECK(tp2.send(3) == 64); // 80 → 64
    tp2.stop();
    CHECK(tp2.level(2) == -1);
    CHECK(tp2.send(3) == -1);
}

namespace
{
// Four positions of one quarter each (4 rows at LPB 4), position n plays pattern n: a note on track n at its row 0.
model::TrackerSong fourPositions()
{
    model::TrackerSong song;
    song.lpb = 4;
    song.patterns.resize(4);
    for (int p = 0; p < 4; ++p)
    {
        song.patterns[static_cast<std::size_t>(p)].rows = 4;
        song.patterns[static_cast<std::size_t>(p)].cells = {cell(p, 0, 60)};
    }
    song.order = {0, 1, 2, 3};
    return song;
}
std::vector<int> tracksOf(const Sink& s)
{
    std::vector<int> t;
    for (const auto& e : s.events)
        t.push_back(e.track);
    return t;
}
} // namespace

TEST_CASE("tracker player: an ARRANGER LOOP range repeats once reached; from past it the song wraps first", "[engine][trkplay]")
{
    auto song = fourPositions();
    song.loopStart = 1;
    song.loopEnd = 2;
    const auto img = engine::seq::buildSong(song);
    CHECK(img->loopStart == 4);
    CHECK(img->loopEnd == 12);
    engine::seq::TrackerPlayer tp;
    tp.install(img.get());
    tp.start(0.0);
    auto s = run(tp, 5.0);
    CHECK(tracksOf(s) == std::vector<int> {0, 1, 2, 1, 2}); // position 0, then 1–2 over and over
    CHECK(tp.rowAt(2.75) == 11);
    CHECK(tp.rowAt(3.0) == 4);
    CHECK(tp.rowAt(4.5) == 10);

    // Stopped, locate() cues the next start: position 3 lies past the loop: 3, the song wraps, 0, then the loop.
    engine::seq::TrackerPlayer tp2;
    tp2.install(img.get());
    tp2.locate(12);
    CHECK(tp2.cued() == 12);
    tp2.start(0.0);
    CHECK(tp2.cued() == 12); // the start point stays (Developer 2026-12-12)
    CHECK(tp2.rowAt(0.0) == 12);
    s = run(tp2, 6.0);
    CHECK(tracksOf(s) == std::vector<int> {3, 0, 1, 2, 1, 2});
    tp2.stop();
    tp2.locate(4); // playing now? no: stopped — a new start point
    tp2.start(10.0);
    CHECK(tp2.rowAt(10.0) == 4);
    tp2.locate(0); // a jump while playing keeps the start point
    tp2.stop();
    tp2.start(20.0);
    CHECK(tp2.rowAt(20.0) == 4);
    tp2.stop();
    tp2.locate(0); // stopped, position 00: back to the top
    tp2.start(30.0);
    CHECK(tp2.rowAt(30.0) == 0);

    // A loop of one position; a bad range (past the order list) plays the whole song.
    song.loopStart = song.loopEnd = 3;
    const auto one = engine::seq::buildSong(song);
    CHECK(one->loopStart == 12);
    CHECK(one->loopEnd == 16);
    song.loopEnd = 7;
    CHECK(engine::seq::buildSong(song)->loopEnd == 0);
}

TEST_CASE("tracker player: locate() while playing jumps at the next row tick; the playhead follows", "[engine][trkplay]")
{
    const auto img = engine::seq::buildSong(fourPositions());
    engine::seq::TrackerPlayer tp;
    tp.install(img.get());
    tp.start(0.0);
    Sink s;
    const double q = 0.1; // blocks of 0.1 quarter: row ticks every 0.25
    tp.collect(0.0, 0.6, q / 64.0, s); // position 0, rows 0–2
    tp.locate(12);                      // position 3's row 0
    CHECK(tp.cued() == -1);             // playing: not a cue
    tp.collect(0.6, 0.7, q / 64.0, s);  // before the tick (0.75): still position 0
    CHECK(tp.rowAt(0.6) == 2);
    tp.collect(0.7, 0.8, q / 64.0, s);  // the tick: position 3 from 0.75
    REQUIRE(s.events.size() == 2);
    CHECK(s.events[1].track == 3);
    CHECK(s.events[1].frame == static_cast<std::uint8_t>(std::lround((0.75 - 0.7) / (q / 64.0))));
    CHECK(tp.rowAt(0.75) == 12);
    CHECK(tp.rowAt(1.0) == 13);
    for (double p0 = 0.8; p0 < 1.95 - 1e-9; p0 += q) // the song's end at 1.75: row 0 again
        tp.collect(p0, p0 + q, q / 64.0, s);
    CHECK(tracksOf(s) == std::vector<int> {0, 3, 0});
    CHECK(tp.rowAt(1.75) == 0);
    // Past the song's end: row 0.
    tp.locate(99);
    tp.collect(1.95, 2.05, q / 64.0, s);
    CHECK(tp.rowAt(2.0) == 0);
}

TEST_CASE("tracker player: a new image while playing goes on from the row playing (loop turned off mid-loop)", "[engine][trkplay]")
{
    auto song = fourPositions();
    song.loopStart = 1;
    song.loopEnd = 2;
    const auto looped = engine::seq::buildSong(song);
    song.loopStart = song.loopEnd = -1;
    const auto plain = engine::seq::buildSong(song);
    engine::seq::TrackerPlayer tp;
    tp.install(looped.get());
    tp.start(0.0);
    const auto s = run(tp, 3.125); // 0, 1, 2, 1 (the loop's second pass: row 4 at 3.0)
    CHECK(tracksOf(s) == std::vector<int> {0, 1, 2, 1});
    CHECK(tp.rowAt(3.0) == 4);
    tp.install(plain.get());
    CHECK(tp.rowAt(3.0) == 4); // the anchor: the row playing
    CHECK(tp.rowAt(3.25) == 5);
    Sink rest;
    const double q = 1.0 / 16.0;
    for (double p0 = 3.125; p0 < 6.25 - 1e-9; p0 += q)
        tp.collect(p0, p0 + q, q / 64.0, rest);
    CHECK(tracksOf(rest) == std::vector<int> {2, 3, 0}); // positions 2, 3, then the song wraps
    CHECK(tp.rowAt(5.0) == 12);
}

TEST_CASE("tracker player: a queued image starts at the end of the loop range's pass (P3c with a LOOP)", "[engine][trkplay]")
{
    auto song = fourPositions();
    song.loopStart = song.loopEnd = 0;
    const auto a = engine::seq::buildSong(song); // position 0 loops: 1 quarter
    song.loopStart = song.loopEnd = -1;
    song.order = {3};
    const auto b = engine::seq::buildSong(song);
    engine::seq::TrackerPlayer tp;
    tp.install(a.get());
    tp.start(0.0);
    Sink s;
    const double q = 0.1;
    tp.collect(0.0, 0.3, q / 64.0, s);
    tp.queue(b.get());
    for (double p0 = 0.3; p0 < 1.15; p0 += q)
        tp.collect(p0, p0 + q, q / 64.0, s);
    CHECK(tp.image() == b.get()); // swapped at 1.0, not at the song's end (4.0)
    CHECK(tracksOf(s) == std::vector<int> {0, 3});
    CHECK(tp.rowAt(1.0) == 0);
}

TEST_CASE("poolSettings: a MIDI instrument maps to PoolMidi; a sample one does not", "[trkplay][poolmidi]")
{
    model::TrackerInstrument plain;
    CHECK_FALSE(engine::seq::poolSettings(plain, nullptr, {}).midi.on);

    model::TrackerInstrument i;
    i.midi.enabled = true;
    i.midi.port = model::MidiPortSel::Din;
    i.midi.channel = 1;
    auto m = engine::seq::poolSettings(i, nullptr, {}).midi;
    CHECK(m.on);
    CHECK(m.portMask == 1);
    CHECK(m.channel == 0);
    CHECK(m.program == -1);
    CHECK_FALSE(m.mono);

    i.midi.port = model::MidiPortSel::Usb;
    i.midi.channel = 16;
    i.midi.voices = model::MidiVoices::Mono;
    i.midi.program = 12;
    i.midi.bankMsb = 3;
    i.midi.bankLsb = 4;
    i.midi.transpose = -7;
    i.midi.audioIn = model::AudioReturn::Left;
    i.midi.sendEarlyTenthsMs = 250;
    m = engine::seq::poolSettings(i, nullptr, {}).midi;
    CHECK(m.portMask == 2);
    CHECK(m.channel == 15);
    CHECK(m.mono);
    CHECK(m.program == 12);
    CHECK(m.bankMsb == 3);
    CHECK(m.bankLsb == 4);
    CHECK(m.transpose == -7);
    CHECK(m.audioIn == 2);
    CHECK(m.sendEarlyTenthsMs == 250);

    i.midi.port = model::MidiPortSel::Both;
    CHECK(engine::seq::poolSettings(i, nullptr, {}).midi.portMask == 3);
}

// ---- SEND EARLY (fork 0.10.0, design §6.3) ----
namespace
{
using engine::notes::SongLane;
constexpr double kRate = 44100.0;
constexpr double kPpf = 120.0 / (60.0 * kRate); // 120 bpm: PPQ per frame
struct Timed
{
    long frame = 0; // from the start
    engine::notes::NoteEvent e {};
};
struct Timeline
{
    long block = 0;
    std::vector<Timed> events;
    bool push(const engine::notes::NoteEvent& e)
    {
        events.push_back({block * 64 + e.frame, e});
        return true;
    }
    std::vector<long> frames(int track, SongLane lane, NoteKind kind = NoteKind::On) const
    {
        std::vector<long> f;
        for (const auto& t : events)
            if (t.e.track == track && t.e.lane == lane && t.e.kind == kind)
                f.push_back(t.frame);
        return f;
    }
};
// Blocks of 64 frames at 120 bpm from the timeline's current block up to `untilFrame`.
void play(engine::seq::TrackerPlayer& tp, Timeline& tl, long untilFrame)
{
    for (; tl.block * 64 < untilFrame; ++tl.block)
    {
        const double p0 = static_cast<double>(tl.block * 64) * kPpf;
        tp.collect(p0, p0 + 64 * kPpf, kPpf, tl);
    }
}
constexpr long kEarly = 441;     // 10 ms
engine::seq::TrackerPlayer& early(engine::seq::TrackerPlayer& tp)
{
    tp.setSampleRate(kRate);
    tp.setEarly(2, 100); // slot 03 = a MIDI slot sending 10 ms early
    return tp;
}
} // namespace

TEST_CASE("tracker player: SEND EARLY — an early note leaves 10 ms before its row; its Shadow plays the row",
          "[engine][trkplay][early]")
{
    model::TrackerSong song;
    song.lpb = 4;
    song.patterns.resize(1);
    song.patterns[0].rows = 16;
    song.patterns[0].cells = {cell(0, 4, 60, 2), cell(0, 8, 62, 2), cell(0, 12, model::trk::kNoteOff)};
    song.order = {0};
    const auto img = engine::seq::buildSong(song);
    engine::seq::TrackerPlayer tp;
    early(tp).install(img.get());
    tp.start(0.0);
    Timeline tl;
    play(tp, tl, 4 * 22050);
    CHECK(tl.frames(0, SongLane::Early) == std::vector<long> {22050 - kEarly, 44100 - kEarly});
    CHECK(tl.frames(0, SongLane::Shadow) == std::vector<long> {22050, 44100});
    CHECK(tl.frames(0, SongLane::OnTime).empty()); // no plain On for it
    // The OFF ends the note as early (the note keeps its length); the OFF itself plays the row (the track's sample).
    CHECK(tl.frames(0, SongLane::Early, NoteKind::AllOff) == std::vector<long> {66150 - kEarly});
    CHECK(tl.frames(0, SongLane::OnTime, NoteKind::AllOff) == std::vector<long> {66150});
    for (const auto& t : tl.events) // every song event carries its row's time
        if (t.e.lane == SongLane::Early && t.e.kind == NoteKind::On)
            CHECK(std::abs(t.e.songTime - (t.frame + kEarly) * kPpf) < 1e-6);
}

TEST_CASE("tracker player: SEND EARLY — samples stay on time; early 0 changes nothing", "[engine][trkplay][early]")
{
    model::TrackerSong song;
    song.lpb = 4;
    song.patterns.resize(1);
    song.patterns[0].rows = 16;
    song.patterns[0].cells = {cell(1, 4, 60, 3), cell(0, 4, 60, 2)};
    song.order = {0};
    const auto img = engine::seq::buildSong(song);
    engine::seq::TrackerPlayer tp;
    early(tp).install(img.get());
    tp.start(0.0);
    Timeline tl;
    play(tp, tl, 2 * 22050);
    CHECK(tl.frames(1, SongLane::OnTime) == std::vector<long> {22050});
    CHECK(tl.frames(1, SongLane::Early).empty());
    tp.setEarly(2, 0); // stopped and started again: no SEND EARLY at all
    tp.stop();
    tp.start(0.0);
    Timeline plain;
    play(tp, plain, 2 * 22050);
    CHECK(plain.frames(0, SongLane::OnTime) == std::vector<long> {22050});
    CHECK(plain.frames(1, SongLane::OnTime) == std::vector<long> {22050});
    for (const auto& t : plain.events)
        CHECK(t.e.lane == SongLane::OnTime);
}

TEST_CASE("tracker player: SEND EARLY — a note at the start goes out at the start, once", "[engine][trkplay][early]")
{
    model::TrackerSong song;
    song.lpb = 4;
    song.patterns.resize(1);
    song.patterns[0].rows = 16;
    song.patterns[0].cells = {cell(0, 0, 60, 2)};
    song.order = {0};
    const auto img = engine::seq::buildSong(song);
    engine::seq::TrackerPlayer tp;
    early(tp).install(img.get());
    tp.start(0.0);
    Timeline tl;
    play(tp, tl, 22050);
    CHECK(tl.frames(0, SongLane::Early) == std::vector<long> {0});
    CHECK(tl.frames(0, SongLane::Shadow) == std::vector<long> {0});
}

TEST_CASE("tracker player: SEND EARLY — at a loop wrap the loop's first note goes out early, once per pass",
          "[engine][trkplay][early]")
{
    model::TrackerSong song;
    song.lpb = 4;
    song.patterns.resize(2);
    song.patterns[0].rows = 4;
    song.patterns[1].rows = 4;
    song.patterns[1].cells = {cell(0, 0, 60, 2)};
    song.order = {0, 1};
    song.loopStart = song.loopEnd = 1; // position 1 repeats
    const auto img = engine::seq::buildSong(song);
    engine::seq::TrackerPlayer tp;
    early(tp).install(img.get());
    tp.start(0.0);
    Timeline tl;
    play(tp, tl, 66150 + 64);
    CHECK(tl.frames(0, SongLane::Early) == std::vector<long> {22050 - kEarly, 44100 - kEarly, 66150 - kEarly});
    CHECK(tl.frames(0, SongLane::Shadow) == std::vector<long> {22050, 44100, 66150});
}

TEST_CASE("tracker player: SEND EARLY — a queued pattern's first note goes out early, once", "[engine][trkplay][early]")
{
    model::TrackerSong song;
    song.lpb = 4;
    song.patterns.resize(2);
    song.patterns[0].rows = 6; // 1.5 quarters: its pass ends at frame 33075
    song.patterns[0].cells = {cell(1, 0, 60, 3)};
    song.patterns[1].rows = 4;
    song.patterns[1].cells = {cell(0, 0, 62, 2)};
    song.order = {0};
    const auto a = engine::seq::buildSong(song);
    song.order = {1};
    const auto b = engine::seq::buildSong(song);
    const bool late = GENERATE(false, true); // queued well before / inside the 10 ms before the boundary
    engine::seq::TrackerPlayer tp;
    early(tp).install(a.get());
    tp.start(0.0);
    Timeline tl;
    play(tp, tl, late ? 33075 - 200 : 6000);
    tp.queue(b.get());
    play(tp, tl, 33075 + 11025); // (before its second pass)
    if (late) // its early time had passed: at the next block's start
        CHECK(tl.frames(0, SongLane::Early) == std::vector<long> {(33075 - 200 + 63) / 64 * 64});
    else
        CHECK(tl.frames(0, SongLane::Early) == std::vector<long> {33075 - kEarly});
    CHECK(tl.frames(0, SongLane::Shadow) == std::vector<long> {33075});
    CHECK(tl.frames(1, SongLane::OnTime) == std::vector<long> {0});
    CHECK(tl.frames(0, SongLane::Cancel, NoteKind::AllOff).empty());
}

TEST_CASE("tracker player: SEND EARLY — a JUMP cancels an early note whose row will not play", "[engine][trkplay][early]")
{
    model::TrackerSong song;
    song.lpb = 4;
    song.patterns.resize(1);
    song.patterns[0].rows = 16;
    song.patterns[0].cells = {cell(0, 8, 60, 2), cell(1, 12, 64, 2)};
    song.order = {0};
    const auto img = engine::seq::buildSong(song);
    engine::seq::TrackerPlayer tp;
    early(tp).install(img.get());
    tp.start(0.0);
    Timeline tl;
    play(tp, tl, 44100 - kEarly + 64); // row 8's note (frame 44100) went out early
    REQUIRE(tl.frames(0, SongLane::Early) == std::vector<long> {44100 - kEarly});
    const long block = tl.block * 64;
    tp.locate(10); // the next row tick is row 8's: row 10 plays there instead
    play(tp, tl, 44100 + 22050);
    REQUIRE(tl.frames(0, SongLane::Cancel, NoteKind::AllOff) == std::vector<long> {block}); // at once
    CHECK(tl.frames(0, SongLane::Shadow).empty()); // row 8 never played
    // Row 12 (track 1) now plays two rows after the jump (frame 44100 + 2 rows): early, once.
    CHECK(tl.frames(1, SongLane::Early) == std::vector<long> {44100 + 11025 - kEarly});
    // An edit that keeps a sent note keeps it (no Cancel, not sent twice).
    engine::seq::TrackerPlayer tp2;
    early(tp2).install(img.get());
    tp2.start(0.0);
    Timeline tl2;
    play(tp2, tl2, 44100 - kEarly + 64);
    const auto same = engine::seq::buildSong(song);
    tp2.install(same.get());
    play(tp2, tl2, 44100 + 64);
    CHECK(tl2.frames(0, SongLane::Early) == std::vector<long> {44100 - kEarly});
    CHECK(tl2.frames(0, SongLane::Cancel, NoteKind::AllOff).empty());
    CHECK(tl2.frames(0, SongLane::Shadow) == std::vector<long> {44100});
}

TEST_CASE("tracker player: SEND EARLY — a phrase started by an early note runs early as a whole", "[engine][trkplay][early]")
{
    engine::seq::PhraseImage arp;
    arp.lines = 2;
    arp.lpb = 8;
    arp.loop = false;
    arp.note[0][0] = 60;
    arp.note[0][1] = 67;
    std::array<const engine::seq::PhraseImage*, engine::seq::kPhraseInstruments> table {};
    table[2] = &arp;
    model::TrackerSong song;
    song.lpb = 4;
    song.patterns.resize(1);
    song.patterns[0].rows = 16;
    song.patterns[0].cells = {cell(0, 4, 60, 2)};
    song.order = {0};
    const auto img = engine::seq::buildSong(song);
    engine::seq::TrackerPlayer tp;
    tp.setPhraseTable(table.data(), engine::seq::kPhraseInstruments);
    early(tp).install(img.get());
    tp.start(0.0);
    Timeline tl;
    play(tp, tl, 2 * 22050);
    // Lines at row 4 and half a row later (LPB 8), both 10 ms early; the row's Shadow cuts the track's sample.
    CHECK(tl.frames(0, SongLane::Early) == std::vector<long> {22050 - kEarly, 22050 + 2756 - kEarly});
    CHECK(tl.frames(0, SongLane::Shadow) == std::vector<long> {22050});
}

TEST_CASE("tracker player: SEND EARLY — at PLAY an early phrase whose lines fall before the start sends every line, once, "
          "in order",
          "[engine][trkplay][early]")
{
    engine::seq::PhraseImage run;
    run.lines = 4;
    run.lpb = 16; // a line = 1378.125 frames at 120 bpm
    run.loop = false;
    for (int i = 0; i < 4; ++i)
        run.note[0][static_cast<std::size_t>(i)] = static_cast<std::int8_t>(60 + i);
    std::array<const engine::seq::PhraseImage*, engine::seq::kPhraseInstruments> table {};
    table[2] = &run;
    model::TrackerSong song;
    song.lpb = 4;
    song.patterns.resize(1);
    song.patterns[0].rows = 16;
    song.patterns[0].cells = {cell(0, 0, 60, 2)};
    song.order = {0};
    const auto img = engine::seq::buildSong(song);
    engine::seq::TrackerPlayer tp;
    tp.setPhraseTable(table.data(), engine::seq::kPhraseInstruments);
    tp.setSampleRate(kRate);
    tp.setEarly(2, 1000); // 100 ms: all four lines are due before the start
    tp.install(img.get());
    tp.start(0.0);
    Timeline tl;
    play(tp, tl, 22050);
    CHECK(tl.frames(0, SongLane::Early) == std::vector<long> {0, 1378, 2756, 4134}); // shifted to the start, whole
    std::vector<int> keys;
    for (const auto& t : tl.events)
        if (t.e.lane == SongLane::Early && t.e.kind == NoteKind::On)
            keys.push_back(t.e.key);
    CHECK(keys == std::vector<int> {60, 61, 62, 63});
}

// ---- SEND EARLY under a moving tempo; catch-up spacing; on-time phrases after a backward locate (final review A) ----
namespace
{
// Events with their PPQ (blocks of any length / rate).
struct PpqLine
{
    double p0 = 0.0, ppf = kPpf;
    struct Ev
    {
        double ppq = 0.0;
        engine::notes::NoteEvent e {};
    };
    std::vector<Ev> events;
    bool push(const engine::notes::NoteEvent& e)
    {
        events.push_back({p0 + e.frame * ppf, e});
        return true;
    }
    // One block [p0, p1) at ppqPerFrame `ppf` (its frames: (p1 − p0) / ppf ≤ 255).
    void block(engine::seq::TrackerPlayer& tp, double from, double to, double rate)
    {
        p0 = from, ppf = rate;
        tp.collect(from, to, rate, *this);
    }
    std::vector<double> songTimes(int track, SongLane lane, NoteKind kind = NoteKind::On) const
    {
        std::vector<double> t;
        for (const auto& v : events)
            if (v.e.track == track && v.e.lane == lane && v.e.kind == kind)
                t.push_back(v.e.songTime);
        return t;
    }
    std::vector<double> ppqs(int track, SongLane lane, NoteKind kind = NoteKind::On) const
    {
        std::vector<double> t;
        for (const auto& v : events)
            if (v.e.track == track && v.e.lane == lane && v.e.kind == kind)
                t.push_back(v.ppq);
        return t;
    }
};
// Blocks of 64 frames at `rate` from `from` until `to` (the last one shortened to end at `to`).
double blocksTo(engine::seq::TrackerPlayer& tp, PpqLine& line, double from, double to, double rate)
{
    while (from < to - 1e-12)
    {
        const double next = std::min(to, from + 64 * rate);
        line.block(tp, from, next, rate);
        from = next;
    }
    return from;
}
} // namespace

TEST_CASE("tracker player: SEND EARLY — a tempo rise at a block edge does not drop an early note or its phrase",
          "[engine][trkplay][early][tempo]")
{
    engine::seq::PhraseImage arp;
    arp.lines = 2;
    arp.lpb = 8;
    arp.loop = false;
    arp.note[0][0] = 60;
    arp.note[0][1] = 67;
    std::array<const engine::seq::PhraseImage*, engine::seq::kPhraseInstruments> table {};
    const bool phrase = GENERATE(false, true);
    if (phrase)
        table[2] = &arp;
    model::TrackerSong song;
    song.lpb = 4;
    song.patterns.resize(1);
    song.patterns[0].rows = 16;
    song.patterns[0].cells = {cell(0, 8, 60, 2)}; // row 8 = 2.0 quarters
    song.order = {0};
    const auto img = engine::seq::buildSong(song);
    engine::seq::TrackerPlayer tp;
    tp.setPhraseTable(table.data(), engine::seq::kPhraseInstruments);
    early(tp).install(img.get());
    tp.start(0.0);
    PpqLine line;
    // At 120 bpm 10 ms = 0.02 quarters: the note is due at 1.98. A block ends at 1.9795 (not yet due); the next runs
    // 5 % faster, where 10 ms = 0.021 quarters: due at 1.979 — before that block's start.
    const double edge = blocksTo(tp, line, 0.0, 1.9795, kPpf);
    REQUIRE(line.songTimes(0, SongLane::Early).empty());
    blocksTo(tp, line, edge, 2.5, kPpf * 1.05);
    const auto sent = line.songTimes(0, SongLane::Early);
    if (phrase) // both lines of the phrase, once each
        CHECK(sent == std::vector<double> {2.0, 2.0 + 0.125});
    else
        CHECK(sent == std::vector<double> {2.0});
    const auto at = line.ppqs(0, SongLane::Early);
    REQUIRE_FALSE(at.empty());
    CHECK(std::abs(at[0] - edge) < 1e-9); // late by a hair, at the block's start: not lost
    CHECK(line.songTimes(0, SongLane::Shadow) == std::vector<double> {2.0});
}

TEST_CASE("tracker player: SEND EARLY — a tempo drop at a block edge does not send an early note twice",
          "[engine][trkplay][early][tempo]")
{
    engine::seq::PhraseImage arp;
    arp.lines = 2;
    arp.lpb = 8;
    arp.loop = false;
    arp.note[0][0] = 60;
    arp.note[0][1] = 67;
    std::array<const engine::seq::PhraseImage*, engine::seq::kPhraseInstruments> table {};
    const bool phrase = GENERATE(false, true);
    if (phrase)
        table[2] = &arp;
    model::TrackerSong song;
    song.lpb = 4;
    song.patterns.resize(1);
    song.patterns[0].rows = 16;
    song.patterns[0].cells = {cell(0, 8, 60, 2)};
    song.order = {0};
    const auto img = engine::seq::buildSong(song);
    engine::seq::TrackerPlayer tp;
    tp.setPhraseTable(table.data(), engine::seq::kPhraseInstruments);
    early(tp).install(img.get());
    tp.start(0.0);
    PpqLine line;
    // Due at 1.98: the block [1.9799, 1.9802) sends it. The next runs 5 % slower, where 10 ms = 0.019 quarters: due
    // at 1.981 — inside that next block.
    double p = blocksTo(tp, line, 0.0, 1.9799, kPpf);
    p = blocksTo(tp, line, p, 1.9802, kPpf);
    REQUIRE(line.songTimes(0, SongLane::Early).size() == 1);
    blocksTo(tp, line, p, 2.5, kPpf * 0.95);
    if (phrase)
        CHECK(line.songTimes(0, SongLane::Early) == std::vector<double> {2.0, 2.0 + 0.125});
    else
        CHECK(line.songTimes(0, SongLane::Early) == std::vector<double> {2.0});
}

TEST_CASE("tracker player: SEND EARLY — under a ±5 % tempo wobble every early note goes out exactly once",
          "[engine][trkplay][early][tempo]")
{
    model::TrackerSong song;
    song.lpb = 4;
    song.patterns.resize(1);
    song.patterns[0].rows = 64;
    for (int r = 0; r < 64; ++r)
        for (int t = 0; t < 4; ++t)
            song.patterns[0].cells.push_back(cell(t, r, 60 + t, 2));
    song.order = {0};
    const auto img = engine::seq::buildSong(song);
    engine::seq::TrackerPlayer tp;
    tp.setSampleRate(kRate);
    tp.setEarly(2, GENERATE(100, 1000)); // 10 ms, 100 ms
    tp.install(img.get());
    tp.start(0.0);
    PpqLine line;
    std::uint32_t lcg = 7u;
    double p = 0.0;
    const double until = 15.0; // 60 rows
    while (p < until)
    {
        lcg = lcg * 1664525u + 1013904223u;
        const double wobble = (static_cast<double>(lcg >> 8) / static_cast<double>(1u << 24) * 2.0 - 1.0) * 0.05;
        const double rate = kPpf * (1.0 + wobble);
        line.block(tp, p, p + 64 * rate, rate);
        p += 64 * rate;
    }
    for (int t = 0; t < 4; ++t)
    {
        auto sent = line.songTimes(t, SongLane::Early);
        std::vector<double> want;
        for (int r = 0; r < 60; ++r)
            want.push_back(r * 0.25);
        REQUIRE(sent.size() >= want.size());
        sent.resize(want.size()); // (later rows: whatever was due by the end)
        CHECK(sent == want);
        const auto all = line.songTimes(t, SongLane::Early);
        for (std::size_t i = 1; i < all.size(); ++i)
            CHECK(all[i] > all[i - 1]); // no row twice, in row order
    }
}

TEST_CASE("tracker player: SEND EARLY — at PLAY overdue early notes of a track keep their spacing (shifted late)",
          "[engine][trkplay][early]")
{
    model::TrackerSong song;
    song.lpb = 16; // a row = 1378.125 frames at 120 bpm
    song.patterns.resize(1);
    song.patterns[0].rows = 64;
    const bool room = GENERATE(true, false);
    if (room) // rows 0 and 1 are overdue (100 ms early); the next note (row 12) leaves room to shift them whole
        song.patterns[0].cells = {cell(0, 0, 60, 2), cell(0, 1, 62, 2), cell(0, 12, 64, 2)};
    else // rows 0–3 overdue; row 6's note is due 3858.75 frames in: they are spread before it, spacing kept in ratio
        song.patterns[0].cells = {cell(0, 0, 60, 2), cell(0, 1, 61, 2), cell(0, 2, 62, 2), cell(0, 3, 63, 2),
                                  cell(0, 6, 66, 2)};
    song.order = {0};
    const auto img = engine::seq::buildSong(song);
    engine::seq::TrackerPlayer tp;
    tp.setSampleRate(kRate);
    tp.setEarly(2, 1000); // 100 ms = 4410 frames
    tp.install(img.get());
    tp.start(0.0);
    Timeline tl;
    play(tp, tl, 20000);
    const auto f = tl.frames(0, SongLane::Early);
    if (room)
        CHECK(f == std::vector<long> {0, 1378, 16537 - 4410}); // shifted by 4410 frames as a whole; row 12 on time
    else
    {
        REQUIRE(f.size() == 5);
        CHECK(f[0] == 0);
        const double scale = 3858.75 / (3858.75 + 4410.0); // [−4410, 3858.75) onto [0, 3858.75)
        for (int i = 1; i < 4; ++i)
            CHECK(std::abs(static_cast<double>(f[static_cast<std::size_t>(i)]) - 1378.125 * i * scale) <= 1.0);
        CHECK(f[4] == 3858);
    }
    std::vector<int> keys;
    for (const auto& t : tl.events)
        if (t.e.lane == SongLane::Early && t.e.kind == NoteKind::On)
            keys.push_back(t.e.key);
    CHECK(std::is_sorted(keys.begin(), keys.end())); // row order
}

TEST_CASE("tracker player: with no MIDI slot, after the position goes back a new phrase replaces the running one",
          "[engine][trkplay]")
{
    engine::seq::PhraseImage hold;
    hold.lines = 4;
    hold.lpb = 4;
    hold.loop = true;
    hold.note[0][0] = 60;
    std::array<const engine::seq::PhraseImage*, engine::seq::kPhraseInstruments> table {};
    table[2] = &hold;
    model::TrackerSong song;
    song.lpb = 4;
    song.patterns.resize(1);
    song.patterns[0].rows = 16;
    song.patterns[0].cells = {cell(0, 2, 62, 2), cell(0, 6, 66, 2)};
    song.order = {0};
    const auto img = engine::seq::buildSong(song);
    engine::seq::TrackerPlayer tp; // no SEND EARLY anywhere
    tp.setPhraseTable(table.data(), engine::seq::kPhraseInstruments);
    tp.install(img.get());
    tp.start(0.0);
    run(tp, 2.0); // row 6's phrase runs (key 66)
    // The song position goes back to 0.25 (row 1) without a restart (SPP, a big clock correction): row 2 plays again.
    Sink s;
    const double q = 1.0 / 16.0;
    for (double p0 = 0.25; p0 < 1.5 - 1e-9; p0 += q)
        tp.collect(p0, p0 + q, q / 64.0, s);
    std::vector<int> keys;
    for (const auto& e : s.events)
        if (e.kind == NoteKind::On)
            keys.push_back(e.key);
    REQUIRE_FALSE(keys.empty());
    CHECK(keys.front() == 62); // row 2's phrase took over at once
    CHECK(std::count(keys.begin(), keys.end(), 66) == 0);
}
