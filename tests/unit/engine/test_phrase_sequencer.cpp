// Fork (tracker): a pattern step whose INSTRUMENT names an instrument with a phrase plays the phrase (not its own
// hit), transposed by the step's PITCH; the next plain step on the track ends it; stopping the transport ends it.
#include "SeqRig.h"

#include <catch_amalgamated.hpp>

using namespace seqtest;

namespace
{
engine::seq::PhraseImage arp()
{
    engine::seq::PhraseImage p;
    p.lines = 4;
    p.lpb = 4; // a line per step (16ths)
    p.note[0] = 60;
    p.note[1] = 64;
    p.note[2] = 67;
    p.note[3] = 72;
    return p;
}
} // namespace

TEST_CASE("seq.phrase: a step with a phrase instrument plays the phrase transposed by its PITCH", "[seq][phrase]")
{
    Rig r;
    const auto img = arp();
    r.seq.installPhrase(7, &img);
    auto p = pattern(16, 2, {0});
    p.setLock({0, 2, model::LockSlot::Instrument, 7.0, {}});
    p.setLock({0, 2, model::LockSlot::Pitch, 5.0, {}}); // F-4
    r.setPattern(0, 0, p);
    r.clock.play();
    r.runUntilPpq(1.0 + 0.01); // four steps' worth: the phrase's four lines (+ line 0 again at 1.0)
    const auto ons = r.of(NoteKind::On, 2);
    REQUIRE(ons.size() >= 4);
    CHECK(ons[0].e.semitones == 5);
    CHECK(ons[1].e.semitones == 9);
    CHECK(ons[2].e.semitones == 12);
    CHECK(ons[3].e.semitones == 17);
    for (int i = 0; i < 4; ++i)
        CHECK(ons[static_cast<std::size_t>(i)].frame == frameOf(i * 0.25));
    float v = -1;
    REQUIRE(ons[0].e.locks != nullptr);
    REQUIRE(ons[0].e.locks->get(static_cast<int>(model::LockSlot::Instrument), v));
    CHECK(v == 7.0f);
}

TEST_CASE("seq.phrase: a plain step on the track ends the phrase; no phrase installed = a plain hit", "[seq][phrase]")
{
    Rig r;
    const auto img = arp();
    r.seq.installPhrase(7, &img);
    auto p = pattern(16, 2, {0, 8});
    p.setLock({0, 2, model::LockSlot::Instrument, 7.0, {}}); // step 1: the phrase; step 9: a plain hit
    r.setPattern(0, 0, p);
    r.clock.play();
    r.runUntilPpq(4.0 - 0.01); // one pass
    const auto ons = r.of(NoteKind::On, 2);
    // Phrase lines at steps 0–7 (8 lines: two loops), then step 8's own hit, nothing after it until the pass ends.
    REQUIRE(ons.size() == 9);
    CHECK(ons[8].frame == frameOf(2.0));
    CHECK(ons[8].e.semitones == 0);

    r.seq.installPhrase(7, nullptr); // phrases off for instrument 7
    CHECK(r.seq.phrase(7) == nullptr);
}

TEST_CASE("seq.phrase: stopping the transport ends a running phrase", "[seq][phrase]")
{
    Rig r;
    const auto img = arp();
    r.seq.installPhrase(1, &img);
    auto p = pattern(16, 0, {0});
    p.setLock({0, 0, model::LockSlot::Instrument, 1.0, {}});
    r.setPattern(0, 0, p);
    r.clock.play();
    r.runUntilPpq(0.3);
    CHECK(r.seq.phrasePlayer().running(0));
    r.clock.stop();
    r.run(2);
    CHECK_FALSE(r.seq.phrasePlayer().running(0));
}

TEST_CASE("seq.phrase: the tracker's audition plays the instrument's phrase while stopped; a release ends it (0.3.0)",
          "[seq][phrase]")
{
    Rig r;
    const auto img = arp();
    r.seq.installPhrase(3, &img);
    engine::notes::LiveNote n;
    n.track = 5;
    n.key = 62; // D-4: the phrase two semitones up
    n.velocity = 100;
    n.instrument = 3;
    n.phrase = engine::notes::LiveNote::kInstrumentPhrase;
    REQUIRE(r.seq.auditionPhrase(n)); // the transport is stopped
    r.run(400); // 400 × 64 frames ≈ 0.53 s > 4 lines (LPB 4 at 120 BPM: a line = 125 ms)
    const auto ons = r.of(NoteKind::On, 5);
    REQUIRE(ons.size() >= 4);
    CHECK(ons[0].e.semitones == 2);
    CHECK(ons[1].e.semitones == 6);
    CHECK(ons[3].e.semitones == 14);
    r.seq.auditionStop(5);
    r.hits.clear();
    r.run(400);
    CHECK(r.of(NoteKind::On, 5).empty());
    CHECK(r.of(NoteKind::AllOff, 5).size() == 1); // the last note released

    n.phrase = 1; // its phrase 2: none installed
    CHECK_FALSE(r.seq.auditionPhrase(n));
    n.phrase = engine::notes::LiveNote::kNoPhrase;
    CHECK_FALSE(r.seq.auditionPhrase(n));
}
