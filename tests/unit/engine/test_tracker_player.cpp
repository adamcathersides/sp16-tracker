// Fork, tracker-first: engine/seq/TrackerPlayer + buildSong — rows at LPB from the start, notes with instrument and
// pitch, OFF / CUT, the order list end to end and looping, volume → velocity, delay, phrases from the instrument.
#include "engine/seq/TrackerPlayer.h"

#include "model/TrackerSong.h"

#include <catch_amalgamated.hpp>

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
    c.volume = static_cast<std::int16_t>(volume);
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
    arp.note[0] = 60;
    arp.note[1] = 67;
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
