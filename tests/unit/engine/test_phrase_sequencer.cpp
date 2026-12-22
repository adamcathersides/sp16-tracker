// Fork 0.3.0: the tracker's phrase audition (the song's phrases: test_tracker_player).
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
