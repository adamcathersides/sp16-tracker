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
    p.note[0] = 60;
    p.note[1] = 64;
    p.note[2] = 67;
    p.note[3] = 72;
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
    img.note[2] = PhraseImage::kNoteOff;
    img.velocity[1] = 64;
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
    b.note[1] = 70;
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
