// Fork, tracker-first: with a song installed the sequencer plays the song (TrackerPlayer) instead of the patterns'
// steps; installing null returns to the step sequencer; the song row follows the transport.
#include "SeqRig.h"

#include "engine/seq/TrackerPlayer.h"
#include "model/TrackerSong.h"

#include <catch_amalgamated.hpp>

using namespace seqtest;

TEST_CASE("seq.trackermode: a song replaces the steps; null brings them back", "[seq][trkplay]")
{
    Rig r;
    r.setPattern(0, 0, pattern(16, 0, {0, 4, 8, 12})); // the old step pattern on track 1
    model::TrackerSong song;
    song.patterns.resize(1);
    song.patterns[0].rows = 16;
    model::TrkCell c;
    c.track = 7;
    c.row = 2;
    c.note = 64;
    c.instrument = 1;
    song.patterns[0].cells = {c};
    song.order = {0};
    const auto img = engine::seq::buildSong(song);
    r.seq.installSong(img.get());
    CHECK(r.seq.trackerMode());
    r.clock.play();
    r.runUntilPpq(4.0 - 0.01); // one 16-row pass at LPB 4
    CHECK(r.of(NoteKind::On, 0).empty()); // no steps
    const auto ons = r.of(NoteKind::On, 7);
    REQUIRE(ons.size() == 1);
    CHECK(ons[0].frame == frameOf(0.5)); // row 2
    CHECK(ons[0].e.semitones == 4);
    CHECK(r.seq.trackerRow() == 15);

    r.clock.stop();
    r.run(1);
    r.seq.installSong(nullptr);
    CHECK_FALSE(r.seq.trackerMode());
    r.hits.clear();
    r.clock.play(8.0);
    r.runUntilPpq(12.0 - 0.01);
    CHECK(r.of(NoteKind::On, 0).size() == 4); // the steps again
}

TEST_CASE("seq.trackermode: Sxx adds a SLICE lock beside the INSTRUMENT lock", "[seq][trkplay]")
{
    model::TrackerSong song;
    song.patterns.resize(1);
    song.patterns[0].rows = 16;
    model::TrkCell a, b;
    a.note = b.note = 60;
    a.instrument = b.instrument = 2;
    b.row = 4;
    a.fx1 = {'S', 3};
    song.patterns[0].cells = {a, b};
    song.order = {0};
    const auto img = engine::seq::buildSong(song);
    REQUIRE(img->events.size() == 2);
    const auto& sa = img->lockSets[img->events[0].locks];
    const auto& sb = img->lockSets[img->events[1].locks];
    constexpr int kInstr = static_cast<int>(model::LockSlot::Instrument);
    CHECK(img->events[0].slice == 3);
    CHECK((sa.mask >> engine::voice::kLockSlotSlice & 1u) == 1u);
    CHECK(sa.values[engine::voice::kLockSlotSlice] == 3.0f);
    CHECK(sa.values[kInstr] == 2.0f);
    CHECK((sb.mask >> engine::voice::kLockSlotSlice & 1u) == 0u); // no S: the whole sample
}
