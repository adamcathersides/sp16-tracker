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
    p.note[0][0] = 60;
    p.note[0][1] = 64;
    p.note[0][2] = 67;
    p.note[0][3] = 72;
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

// Developer 2026-12-22 (the 0.9.0 pre-merge build: "all of the instruments are being cut short", pads too): installing
// a phrase into an empty slot started it on every idle track — PhrasePlayer::retarget(nullptr, image) matched the idle
// runs (their image is null) — and the audition player's clock always runs, so all 16 tracks played the phrase.
TEST_CASE("seq.phrase: installing a phrase starts nothing; an edit reaches only the runs that play it", "[seq][phrase]")
{
    Rig r;
    const auto img = arp();
    r.seq.installPhrase(3, &img); // the slot was empty
    r.seq.installPhraseAll(3 * engine::seq::kPhrasesPerInstrument, &img);
    r.run(400);
    CHECK(r.hits.empty());
    for (int t = 0; t < engine::kTracks; ++t)
        CHECK_FALSE(r.seq.auditioning(t));

    engine::notes::LiveNote n;
    n.track = 5;
    n.key = 60;
    n.velocity = 100;
    n.instrument = 3;
    n.phrase = engine::notes::LiveNote::kInstrumentPhrase;
    REQUIRE(r.seq.auditionPhrase(n));
    const auto edited = arp();
    r.seq.installPhrase(3, &edited); // an edit: track 5 follows it, the others stay idle
    r.hits.clear();
    r.run(400);
    CHECK_FALSE(r.of(NoteKind::On, 5).empty());
    CHECK(r.hits.size() == r.of(NoteKind::On, 5).size());
}

// 0.10.0 chords: the TRACKER's phrase audition uses the same player, so a 3-column phrase auditions as three notes
// (voices 0-2) on the audition track; the instrument (a pool plug-in or any slot) is carried by each note's lock.
TEST_CASE("seq.phrase: the audition of a three-column phrase plays three notes, voices 0-2 (0.10.0)", "[seq][phrase][chord]")
{
    Rig r;
    engine::seq::PhraseImage img;
    img.lines = 1;
    img.lpb = 4;
    img.columns = 3;
    img.note[0][0] = 60;
    img.note[1][0] = 64;
    img.note[2][0] = 67;
    r.seq.installPhrase(3, &img);
    engine::notes::LiveNote n;
    n.track = 2;
    n.key = 60;
    n.velocity = 100;
    n.instrument = 3;
    n.phrase = engine::notes::LiveNote::kInstrumentPhrase;
    REQUIRE(r.seq.auditionPhrase(n));
    r.run(40);
    const auto ons = r.of(NoteKind::On, 2);
    REQUIRE(ons.size() >= 3);
    for (int i = 0; i < 3; ++i)
        CHECK(ons[static_cast<std::size_t>(i)].e.voice == i);
    CHECK(ons[0].e.semitones == 0);
    CHECK(ons[1].e.semitones == 4);
    CHECK(ons[2].e.semitones == 7);
}
