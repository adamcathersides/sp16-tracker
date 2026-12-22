// Fork (tracker): engine/seq/PhrasePlayer — a phrase's lines at its own LPB from the start PPQ, transposed by the
// triggering note, carrying the instrument's INSTRUMENT lock; OFF lines; loop or one shot; stop.
#include "engine/seq/PhrasePlayer.h"

#include <catch_amalgamated.hpp>

#include <vector>

namespace
{
using engine::seq::PhraseImage;
using engine::seq::PhrasePlayer;

struct Sink
{
    std::vector<engine::notes::NoteEvent> events;
    bool push(const engine::notes::NoteEvent& e)
    {
        events.push_back(e);
        return true;
    }
};

PhraseImage arp() // C-4 E-4 G-4 C-5 at 4 lines per beat, 4 lines, looping
{
    PhraseImage p;
    p.lines = 4;
    p.lpb = 4;
    p.note[0][0] = 60;
    p.note[0][1] = 64;
    p.note[0][2] = 67;
    p.note[0][3] = 72;
    return p;
}

// Runs blocks of `ppqPerBlock` from 0 to `until`, 64 frames each.
Sink run(PhrasePlayer& pp, double until, double ppqPerBlock = 1.0 / 16.0)
{
    Sink s;
    for (double p0 = 0.0; p0 < until - 1e-9; p0 += ppqPerBlock)
        pp.process(p0, p0 + ppqPerBlock, ppqPerBlock / 64.0, s);
    return s;
}
constexpr int kInstr = static_cast<int>(model::LockSlot::Instrument);
} // namespace

TEST_CASE("phrase: lines at the phrase's LPB, transposed by the triggering note, with the instrument", "[engine][phrase]")
{
    const auto img = arp();
    PhrasePlayer pp;
    pp.start(3, &img, 5, 65, 127, 0.0); // F-4: +5 semitones
    const auto s = run(pp, 1.0);        // one quarter note = 4 lines
    REQUIRE(s.events.size() == 4);
    const int want[] = {5, 9, 12, 17}; // (60, 64, 67, 72) − 60 + 5
    for (std::size_t i = 0; i < 4; ++i)
    {
        const auto& e = s.events[i];
        CHECK(e.track == 3);
        CHECK(e.kind == engine::notes::NoteKind::On);
        CHECK(e.semitones == want[i]);
        REQUIRE(e.locks != nullptr);
        float v = -1;
        REQUIRE(e.locks->get(kInstr, v));
        CHECK(v == 5.0f);
    }
    CHECK(s.events[0].key == 65);
    CHECK(s.events[3].key == 77);
}

TEST_CASE("phrase: it loops; without loop it plays once and stops", "[engine][phrase]")
{
    auto img = arp();
    PhrasePlayer pp;
    pp.start(0, &img, 0, 60, 127, 0.0);
    CHECK(run(pp, 2.0).events.size() == 8); // two passes in two quarter notes
    CHECK(pp.running(0));

    img.loop = false;
    PhrasePlayer once;
    once.start(0, &img, 0, 60, 127, 0.0);
    CHECK(run(once, 2.0).events.size() == 4);
    CHECK_FALSE(once.running(0));
}

TEST_CASE("phrase: frames inside the block; a start mid-block; velocity scaling; OFF lines; stop", "[engine][phrase]")
{
    auto img = arp();
    img.lpb = 8;               // a line every 1/8 quarter
    img.note[0][2] = PhraseImage::kNoteOff;
    img.velocity[0][1] = 64;
    PhrasePlayer pp;
    pp.start(1, &img, 2, 60, 64, 0.25); // starts a quarter in, half velocity
    Sink s;
    pp.process(0.0, 0.5, 0.5 / 64.0, s); // one 64-frame block of half a quarter note: lines at 0.25, 0.375
    REQUIRE(s.events.size() == 2);
    CHECK(s.events[0].frame == 32);
    CHECK(s.events[1].frame == 48);
    CHECK(s.events[0].velocity == 64);  // 127 × 64 / 127
    CHECK(s.events[1].velocity == 32);  // 64 × 64 / 127, rounded
    Sink s2;
    pp.process(0.5, 1.0, 0.5 / 64.0, s2); // lines at 0.5 (OFF), 0.625, 0.75, 0.875
    REQUIRE(s2.events.size() == 4);
    CHECK(s2.events[0].kind == engine::notes::NoteKind::AllOff);
    pp.stop(1);
    Sink s3;
    pp.process(1.0, 1.5, 0.5 / 64.0, s3);
    CHECK(s3.events.empty());
}

TEST_CASE("phrase: a new start replaces the running phrase; retarget keeps the position", "[engine][phrase]")
{
    const auto a = arp();
    auto b = arp();
    b.note[0][1] = 70;
    PhrasePlayer pp;
    pp.start(0, &a, 0, 60, 127, 0.0);
    Sink s;
    pp.process(0.0, 0.25, 0.25 / 64.0, s); // line 0
    pp.retarget(&a, &b);
    pp.process(0.25, 0.5, 0.25 / 64.0, s); // line 1 from b
    REQUIRE(s.events.size() == 2);
    CHECK(s.events[1].semitones == 10);
    pp.start(0, &a, 0, 72, 127, 0.5); // a new note an octave up
    pp.process(0.5, 0.75, 0.25 / 64.0, s);
    REQUIRE(s.events.size() == 3);
    CHECK(s.events[2].semitones == 12);
}

namespace
{
PhraseImage chordImage(int columns) // line 0: C-4 E-4 G-4 (columns 0–2); line 1: column 1 OFF
{
    PhraseImage p;
    p.lines = 2;
    p.lpb = 4;
    p.columns = columns;
    p.note[0][0] = 60;
    p.note[1][0] = 64;
    p.note[2][0] = 67;
    p.note[1][1] = PhraseImage::kNoteOff;
    p.velocity[2][0] = 64;
    return p;
}
} // namespace

TEST_CASE("phrase: single column unchanged (an OFF line is an AllOff, voice 0)", "[engine][phrase][chord]")
{
    auto img = arp();
    img.note[0][2] = PhraseImage::kNoteOff;
    REQUIRE(img.columns == 1);
    PhrasePlayer pp;
    pp.start(0, &img, 3, 60, 127, 0.0);
    const auto s = run(pp, 1.0);
    REQUIRE(s.events.size() == 4);
    for (const auto& e : s.events)
        CHECK(e.voice == 0);
    CHECK(s.events[2].kind == engine::notes::NoteKind::AllOff);
    CHECK(s.events[0].semitones == 0);
    CHECK(s.events[3].semitones == 12);
}

TEST_CASE("phrase: a three-note chord is three Ons, voices 0-2, in the same frame", "[engine][phrase][chord]")
{
    const auto img = chordImage(3);
    PhrasePlayer pp;
    pp.start(2, &img, 7, 60, 127, 0.0);
    Sink s;
    pp.process(0.0, 0.25, 0.25 / 64.0, s); // line 0 only
    REQUIRE(s.events.size() == 3);
    const int want[] = {0, 4, 7};
    for (std::size_t i = 0; i < 3; ++i)
    {
        CHECK(s.events[i].kind == engine::notes::NoteKind::On);
        CHECK(s.events[i].voice == i);
        CHECK(s.events[i].frame == s.events[0].frame);
        CHECK(s.events[i].semitones == want[i]);
        CHECK(s.events[i].track == 2);
        REQUIRE(s.events[i].locks != nullptr);
        float v = -1.0f;
        CHECK(s.events[i].locks->get(kInstr, v));
        CHECK(v == 7.0f);
    }
    CHECK(s.events[2].velocity == 64);
}

TEST_CASE("phrase: columns past the image's count do not play", "[engine][phrase][chord]")
{
    const auto img = chordImage(2);
    PhrasePlayer pp;
    pp.start(0, &img, 0, 60, 127, 0.0);
    Sink s;
    pp.process(0.0, 0.25, 0.25 / 64.0, s);
    CHECK(s.events.size() == 2);
}

TEST_CASE("phrase: a column's OFF ends only its note", "[engine][phrase][chord]")
{
    const auto img = chordImage(3);
    PhrasePlayer pp;
    pp.start(0, &img, 0, 60, 127, 0.0);
    Sink s;
    pp.process(0.25, 0.5, 0.25 / 64.0, s); // line 1 (line 0 is behind the block)
    REQUIRE(s.events.size() == 1);
    CHECK(s.events[0].kind == engine::notes::NoteKind::Off);
    CHECK(s.events[0].voice == 1);
    CHECK(s.events[0].noteId == engine::notes::kNoNote);
    CHECK(s.events[0].source == engine::notes::NoteSource::Sequencer);
}

TEST_CASE("phrase: transpose applies to every column", "[engine][phrase][chord]")
{
    const auto img = chordImage(3);
    PhrasePlayer pp;
    pp.start(0, &img, 0, 62, 127, 0.0); // D-4: +2
    Sink s;
    pp.process(0.0, 0.25, 0.25 / 64.0, s);
    REQUIRE(s.events.size() == 3);
    CHECK(s.events[0].semitones == 2);
    CHECK(s.events[1].semitones == 6);
    CHECK(s.events[2].semitones == 9);
    CHECK(s.events[2].key == 69);
}

TEST_CASE("phrase: one column adds no events when replaced, stopped, retargeted or ended (final review B)",
          "[engine][phrase][chord]")
{
    auto a = arp();
    auto once = arp();
    once.loop = false;
    PhrasePlayer pp;
    Sink s;
    const double q = 0.25, f = q / 64.0;
    pp.start(0, &a, 0, 60, 127, 0.0);
    pp.process(0.0, q, f, s);           // line 0
    pp.start(0, &once, 0, 60, 127, q);  // replaced
    pp.process(q, 2 * q, f, s);         // its line 0
    pp.retarget(&once, &a);
    pp.process(2 * q, 3 * q, f, s);     // line 1 of a
    pp.stop(0, 3 * q);
    pp.process(3 * q, 4 * q, f, s);     // nothing
    pp.start(0, &once, 0, 60, 127, 4 * q);
    for (int k = 4; k < 12; ++k)       // plays its 4 lines once, then ends
        pp.process(k * q, (k + 1) * q, f, s);
    pp.retarget(&once, nullptr);
    pp.stopAll();
    pp.process(12 * q, 13 * q, f, s);
    REQUIRE(s.events.size() == 7);
    for (const auto& e : s.events)
    {
        CHECK(e.kind == engine::notes::NoteKind::On);
        CHECK(e.voice == 0);
    }
    CHECK_FALSE(pp.holding(0));
}

TEST_CASE("phrase: a chord replaced, stopped or reduced ends its columns 2-4 (Off per voice, at that time)",
          "[engine][phrase][chord]")
{
    using engine::notes::NoteKind;
    auto three = chordImage(3);
    three.note[1][1] = PhraseImage::kNoNote; // no column OFF: the chord holds
    auto one = arp();
    PhrasePlayer pp;
    Sink s;
    const double q = 0.25, f = q / 64.0;
    pp.start(0, &three, 0, 60, 127, 0.0);
    pp.process(0.0, q, f, s);
    REQUIRE(s.events.size() == 3);
    CHECK(pp.holding(0));
    s.events.clear();
    pp.start(0, &one, 0, 60, 127, q + 16 * f); // replaced 16 frames into the next block
    pp.process(q, 2 * q, f, s);
    REQUIRE(s.events.size() == 3);
    CHECK(s.events[0].kind == NoteKind::Off);
    CHECK(s.events[0].voice == 1);
    CHECK(s.events[0].frame == 16);
    CHECK(s.events[0].source == engine::notes::NoteSource::Sequencer);
    CHECK(s.events[1].kind == NoteKind::Off);
    CHECK(s.events[1].voice == 2);
    CHECK(s.events[2].kind == NoteKind::On); // then the new phrase's first line
    CHECK(s.events[2].voice == 0);
    CHECK_FALSE(pp.holding(0));

    s.events.clear();
    pp.start(0, &three, 0, 60, 127, 2 * q);
    pp.process(2 * q, 3 * q, f, s);
    pp.stop(0);
    pp.process(3 * q, 4 * q, f, s);
    REQUIRE(s.events.size() == 5);
    CHECK(s.events[3].kind == NoteKind::Off);
    CHECK(s.events[3].voice == 1);
    CHECK(s.events[4].voice == 2);

    s.events.clear();
    auto four = chordImage(3);
    four.columns = 4;
    four.note[3][0] = 72;
    four.note[1][1] = PhraseImage::kNoNote;
    auto two = four;
    two.columns = 2;
    pp.start(0, &four, 0, 60, 127, 4 * q);
    pp.process(4 * q, 5 * q, f, s);
    REQUIRE(s.events.size() == 4);
    s.events.clear();
    pp.retarget(&four, &two); // COLS 4 → 2 while it plays
    pp.process(5 * q, 6 * q, f, s);
    REQUIRE(s.events.size() >= 2);
    CHECK(s.events[0].kind == NoteKind::Off);
    CHECK(s.events[0].voice == 2);
    CHECK(s.events[1].kind == NoteKind::Off);
    CHECK(s.events[1].voice == 3);
}
