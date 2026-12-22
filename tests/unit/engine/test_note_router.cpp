// NoteRouter + SourceBank (TRK-010/011/020, SEQ-011/015, PAD-001/004; ported from v1 test_router): frame order,
// choke groups with the 2 ms fade, GATE release at the event frame, sequencer events ignoring GATE, pad routing by
// pad mode, MIDI notes, Thru pass-through without an envelope, live-hit sink, ducks flags.
#include "NoteRig.h"

#include <catch_amalgamated.hpp>

#include <algorithm>
#include <cmath>

using namespace notetest;

namespace
{
constexpr int kFade = 88; // 2 ms at 44.1 kHz (TrackVoice::fadeFrames)

float at(const Rig& r, int track, int block, int frame)
{
    return r.history[static_cast<std::size_t>(track)][static_cast<std::size_t>(block * kBlockFrames + frame)];
}

struct Sink final : LiveHitSink
{
    int hits = 0;
    NoteEvent last {};
    bool pitched = false;
    void onLiveHit(const NoteEvent& e, bool p) noexcept override
    {
        ++hits;
        last = e;
        pitched = p;
    }
};
} // namespace

TEST_CASE("notes.router: pad 5 in PLAY mode starts track 5 at the block's frame 0", "[notes]")
{
    TestBuffer buf(dc(20000));
    auto r = makeRig();
    r->src(4).setSample(buf.get());
    REQUIRE(r->router.pushLive(live(4, 100, 60, 4)));
    const auto active = r->block();
    CHECK(active == 1u << 4);
    CHECK(at(*r, 4, 0, 0) > 0.0f); // sounding from frame 0
    REQUIRE(r->router.blockEvents().size() == 1);
    const auto& e = r->router.blockEvents()[0];
    CHECK(e.track == 4);
    CHECK(e.frame == 0);
    CHECK(e.kind == NoteKind::On);
    CHECK(e.source == NoteSource::Pad);
    CHECK(e.ducks);
    CHECK((r->router.duckMask() & (1u << 4)) != 0);
    CHECK(r->src(4).voice().mainActive());
}

TEST_CASE("notes.router: events are applied in frame order (stable), whatever order they arrive in", "[notes]")
{
    auto r = makeRig();
    REQUIRE(r->router.push(Rig::event(3, NoteKind::On, 40)));
    REQUIRE(r->router.push(Rig::event(1, NoteKind::On, 5)));
    REQUIRE(r->router.push(Rig::event(2, NoteKind::On, 40)));
    REQUIRE(r->router.push(Rig::event(0, NoteKind::On, 0)));
    r->block();
    const auto ev = r->router.blockEvents();
    REQUIRE(ev.size() == 4);
    CHECK(ev[0].track == 0);
    CHECK(ev[1].track == 1);
    CHECK(ev[2].track == 3); // same frame: arrival order kept
    CHECK(ev[3].track == 2);
    CHECK(r->router.duckFrame(3) == 40);
    // 64 per block, then refused (and counted).
    for (int i = 0; i < NoteRouter::kMaxEvents; ++i)
        REQUIRE(r->router.push(Rig::event(i & 15, NoteKind::On, 63 - i)));
    CHECK_FALSE(r->router.push(Rig::event(0, NoteKind::On, 0)));
    CHECK(r->router.dropped() == 1);
    r->block();
    for (std::size_t i = 1; i < r->router.blockEvents().size(); ++i)
        CHECK(r->router.blockEvents()[i - 1].frame <= r->router.blockEvents()[i].frame);
}

TEST_CASE("notes.router: choke group 1 on tracks 1-3 leaves exactly one sounding, with a 2 ms fade", "[notes]")
{
    TestBuffer buf(dc(100000));
    auto r = makeRig();
    for (int t = 0; t < 3; ++t)
    {
        r->src(t).setSample(buf.get());
        r->param(t, TrackField::ChokeGroup, 1.0f);
    }
    CHECK(r->router.chokeMask(0, 1) == 0b111);
    r->router.push(Rig::event(0, NoteKind::On, 0));
    r->blocks(2);
    const float level = at(*r, 0, 1, 10);
    REQUIRE(level > 0.0f);
    r->router.push(Rig::event(1, NoteKind::On, 10)); // block 2, frame 10
    r->blocks(3);
    CHECK(at(*r, 0, 2, 9) == Catch::Approx(level));          // untouched before the choke frame
    CHECK(at(*r, 0, 2, 10 + kFade / 2) < 0.75f * level);       // fading …
    CHECK(at(*r, 0, 2, 10 + kFade / 2) > 0.25f * level);       // … linearly, not cut
    CHECK(at(*r, 0, 3, 10 + kFade - kBlockFrames) == 0.0f);    // silent 2 ms after the choke
    CHECK(at(*r, 1, 2, 10) > 0.0f);                            // the new hit sounds from its frame
    CHECK(at(*r, 1, 2, 9) == 0.0f);
    r->router.push(Rig::event(2, NoteKind::On, 0));
    r->blocks(4);
    int sounding = 0;
    for (int t = 0; t < 3; ++t)
        sounding += r->src(t).voice().active() ? 1 : 0;
    CHECK(sounding == 1);
    CHECK(r->src(2).voice().mainActive());
    // A track outside the group keeps playing; group "--" chokes nothing.
    r->src(5).setSample(buf.get());
    r->router.push(Rig::event(5, NoteKind::On, 0));
    r->blocks(1);
    r->router.push(Rig::event(1, NoteKind::On, 0));
    r->blocks(4);
    CHECK(r->src(5).voice().mainActive());
    CHECK(r->src(1).voice().mainActive());
    CHECK_FALSE(r->src(2).voice().active());
    // Leaving the group removes the track from the mask.
    r->param(2, TrackField::ChokeGroup, 0.0f);
    CHECK(r->router.chokeMask(0, 1) == 0b011);
}

TEST_CASE("notes.router: GATE release enters the envelope's release at the event frame", "[notes]")
{
    TestBuffer buf(dc(100000));
    auto r = makeRig();
    r->src(0).setSample(buf.get());
    engine::mod::AmpEnvParams p;
    p.release = 80; // ≈ 0.1 s
    r->env(0, p);
    r->param(0, TrackField::TriggerMode, 1.0f); // GATE
    REQUIRE(r->router.pushLive(live(0, 127, 60, 0)));
    r->blocks(3);
    const float held = at(*r, 0, 2, 63);
    REQUIRE(held > 0.0f);
    // Pad up arrives at frame 0 of the next block (live); a frame-accurate release (e.g. MIDI) at frame 20.
    r->router.push(Rig::event(0, NoteKind::Off, 20, NoteSource::Midi, 0));
    r->block();
    CHECK(at(*r, 0, 3, 19) == Catch::Approx(held));
    CHECK(at(*r, 0, 3, 20) <= held);
    CHECK(at(*r, 0, 3, 40) < held);
    CHECK(r->bank().stage(0) == engine::mod::AmpEnvStage::Release);
}

TEST_CASE("notes.router: a sequencer-sourced event ignores GATE (SEQ-015)", "[notes]")
{
    TestBuffer buf(dc(100000));
    auto r = makeRig();
    r->src(0).setSample(buf.get());
    engine::mod::AmpEnvParams p;
    p.release = 80;
    r->env(0, p);
    r->param(0, TrackField::TriggerMode, 1.0f); // GATE
    r->router.push(Rig::event(0, NoteKind::On, 0, NoteSource::Sequencer));
    r->blocks(2);
    const float held = at(*r, 0, 1, 63);
    r->router.push(Rig::event(0, NoteKind::Off, 20, NoteSource::Pad, 0));
    r->block();
    CHECK(at(*r, 0, 2, 40) == Catch::Approx(held)); // One Shot: the hold (INFINITY) continues
    CHECK(r->bank().stage(0) == engine::mod::AmpEnvStage::Hold);
    // The same track's pad hit is gated.
    r->router.pushLive(live(0, 127, 60, 0));
    r->blocks(2);
    r->router.pushLive(live(0, 0, 60, 0));
    r->block();
    CHECK(r->bank().stage(0) == engine::mod::AmpEnvStage::Release);
}

TEST_CASE("notes.router: HALF restarts the envelope only on a sounding voice and never restarts the sample", "[notes]")
{
    TestBuffer buf(voicetest::ramp(100000, 0.0f, 1e-5f));
    auto r = makeRig();
    r->src(0).setSample(buf.get());
    r->router.push(Rig::event(1, NoteKind::Half, 0)); // idle track 2: nothing starts (SEQ-011)
    r->block();
    CHECK((r->active & 2u) == 0);
    r->router.push(Rig::event(0, NoteKind::On, 0));
    r->blocks(4);
    const auto before = r->src(0).voice().position();
    r->router.push(Rig::event(0, NoteKind::Half, 0));
    r->block();
    CHECK(r->src(0).voice().position() == before + kBlockFrames); // the sample continues
}

TEST_CASE("notes.router: pad modes route pad hits (PAD-001/004), releases follow their press", "[notes]")
{
    auto r = makeRig();
    Sink sink;
    r->router.setLiveHitSink(&sink);
    r->router.setSelected(6);

    r->router.setPadMode(PadMode::Track);
    r->router.pushLive(live(2, 100, 60, 2));
    r->block();
    REQUIRE(r->router.blockEvents().size() == 1); // TRACK: plays the pad's track, as PLAY (the first live hit)
    CHECK(r->router.blockEvents()[0].track == 2);
    r->router.pushLive(live(2, 0, 60, 2));
    r->block();
    r->router.setPadMode(PadMode::Mute);
    r->router.pushLive(live(2, 100, 60, 2));
    r->block();
    CHECK(r->router.blockEvents().empty()); // MUTE: no sound

    r->router.setPadMode(PadMode::Scale);
    r->param(6, TrackField::ScaleType, 1.0f);      // IONIAN (major) on the selected track
    r->router.pushLive(live(7, 90, 60, 7)); // pad 8 = degree 7 = the octave
    r->block();
    REQUIRE(r->router.blockEvents().size() == 1);
    CHECK(r->router.blockEvents()[0].track == 6);
    CHECK(r->router.blockEvents()[0].semitones == 12);
    CHECK(sink.hits == 2);
    CHECK(sink.last.track == 6);
    CHECK(sink.pitched); // a SCALE pad: the recorder keeps its semitones

    // The mode changes while pad 8 is held: its release still goes to track 7 (index 6), with its pitch.
    r->router.setPadMode(PadMode::Play);
    r->router.pushLive(live(7, 0, 60, 7));
    r->block();
    REQUIRE(r->router.blockEvents().size() == 1);
    CHECK(r->router.blockEvents()[0].kind == NoteKind::Off);
    CHECK(r->router.blockEvents()[0].track == 6);
    CHECK(sink.hits == 2); // releases are not live hits
    r->router.pushLive(live(7, 0, 60, 7)); // a second release (no press held): nothing
    r->block();
    CHECK(r->router.blockEvents().empty());

    r->router.setPadMode(PadMode::Slice);
    r->router.pushLive(live(3, 90, 60, 3));
    r->block();
    REQUIRE(r->router.blockEvents().size() == 1);
    CHECK(r->router.blockEvents()[0].track == 6); // SLICE plays the selected track (the slice lock picks the slice)

    r->router.setPadMode(PadMode::Play);
    r->router.setShift(true);
    r->router.pushLive(live(3, 90, 60, 3));
    r->block();
    REQUIRE(r->router.blockEvents().size() == 1); // SHIFT + pad pauses that track (A p.89), no new note
    CHECK(r->router.blockEvents()[0].kind == NoteKind::Choke);
    CHECK(r->router.blockEvents()[0].track == 3);
}

TEST_CASE("notes.router: SCALE pads of a MIDI track play SET SCALE (MIDI) from its root over NOTE 1 (PAD-020)",
          "[notes]")
{
    auto r = makeRig();
    Sink sink;
    r->router.setLiveHitSink(&sink);
    r->router.setSelected(3);
    r->router.setPadMode(PadMode::Scale);
    r->param(3, TrackField::ScaleType, 1.0f);       // SET SCALE (Sample) IONIAN: not used by a MIDI track
    r->param(3, TrackField::Type, 2.0f);            // MIDI
    r->param(3, TrackField::MidiScaleType, 6.0f);   // AEOLIAN (C D Eb F G Ab Bb)
    r->param(3, TrackField::MidiScaleRoot, 62.0f);  // D4
    r->param(3, TrackField::MidiNote1, 60.0f);     // NOTE 1 = C4
    r->router.pushLive(live(2, 100, 60, 2)); // pad 3 = degree 2 = a minor third over the root: F4 (65)
    r->block();
    REQUIRE(r->router.blockEvents().size() == 1);
    CHECK(r->router.blockEvents()[0].track == 3);
    CHECK(r->router.blockEvents()[0].semitones == 65 - 60); // NOTE 1 (C4) + 5 = F4; harmony notes follow
    CHECK(sink.pitched);

    r->param(3, TrackField::MidiScaleArea, 9.0f);   // AREA 9: pad 1 = degree 9 = an octave + a 3rd
    r->router.pushLive(live(0, 100, 60, 0));
    r->block();
    REQUIRE(r->router.blockEvents().size() == 1);
    CHECK(r->router.blockEvents()[0].semitones == 62 + 12 + 3 - 60);

    r->param(3, TrackField::Type, 0.0f);            // back to SAMPLE: SET SCALE (Sample) again
    r->router.pushLive(live(7, 100, 60, 7)); // MAJOR, pad 8 = the octave
    r->block();
    REQUIRE(r->router.blockEvents().size() == 1);
    CHECK(r->router.blockEvents()[0].semitones == 12);
}

TEST_CASE("notes.router: SLICE pads are silent on a MIDI or AS-1 track (the manual: no SLICE mode there)",
          "[notes]")
{
    auto r = makeRig();
    r->router.setSelected(5);
    r->router.setPadMode(PadMode::Slice);
    for (const float type : {2.0f, 3.0f}) // MIDI, AS-1
    {
        r->param(5, TrackField::Type, type);
        r->router.pushLive(live(1, 100, 60, 1));
        r->block();
        CHECK(r->router.blockEvents().empty());
    }
    r->param(5, TrackField::Type, 0.0f); // a Sample track plays its slices
    r->router.pushLive(live(1, 100, 60, 1));
    r->block();
    CHECK(r->router.blockEvents().size() == 1);
}

TEST_CASE("notes.router: MIDI notes (pad -1) play their track; note offset and note off", "[notes]")
{
    auto r = makeRig();
    Sink sink;
    r->router.setLiveHitSink(&sink);
    r->router.pushLive(live(9, 80, 67, -1));
    r->block();
    REQUIRE(r->router.blockEvents().size() == 1);
    const auto e = r->router.blockEvents()[0];
    CHECK(e.track == 9);
    CHECK(e.source == NoteSource::Midi);
    CHECK(e.semitones == 7);
    CHECK(e.velocity == 80);
    CHECK(sink.hits == 1);
    CHECK(sink.pitched); // a MIDI note: the recorder keeps its semitones
    r->router.pushLive(live(9, 0, 67, -1));
    r->block();
    REQUIRE(r->router.blockEvents().size() == 1);
    CHECK(r->router.blockEvents()[0].kind == NoteKind::Off);
}

TEST_CASE("notes.router: muted tracks do not duck; mixer locks are applied per trigger", "[notes]")
{
    auto r = makeRig();
    engine::mix::StripParams sp;
    sp.mute = true;
    r->mixer.setStrip(0, 3, sp, 0);
    r->router.push(Rig::event(3, NoteKind::On, 0));
    r->router.push(Rig::event(4, NoteKind::On, 0));
    r->router.push(Rig::event(4, NoteKind::LockOnly, 1));
    r->block();
    const auto ev = r->router.blockEvents();
    REQUIRE(ev.size() == 3);
    CHECK_FALSE(ev[0].ducks);
    CHECK(ev[1].ducks);
    CHECK_FALSE(ev[2].ducks);
}

TEST_CASE("notes.source: Thru passes the input through bit-exactly with no envelope; type changes fade", "[notes]")
{
    auto r = makeRig();
    alignas(16) float inL[kBlockFrames], inR[kBlockFrames];
    for (int i = 0; i < kBlockFrames; ++i)
    {
        inL[i] = 0.3f * std::sin(0.1f * static_cast<float>(i));
        inR[i] = -0.2f;
    }
    r->param(2, TrackField::Type, 1.0f); // THRU
    r->block(inL, inR); // fade in (2 ms)
    r->block(inL, inR);
    r->block(inL, inR);
    REQUIRE((r->active & 4u) != 0);
    for (int i = 0; i < kBlockFrames; ++i)
    {
        REQUIRE(r->out[2].l[i] == inL[i]);
        REQUIRE(r->out[2].r[i] == inR[i]);
    }
    CHECK(r->bank().finished(2)); // no envelope runs on a Thru track
    // Triggers do not gate a Thru track.
    r->router.push(Rig::event(2, NoteKind::On, 0));
    r->block(inL, inR);
    CHECK(r->out[2].l[10] == inL[10]);
    // INPUT SOURCE L: the left channel on both sides.
    r->param(2, TrackField::Input, 1.0f);
    r->block(inL, inR);
    CHECK(r->out[2].r[5] == inL[5]);
    // Back to SAMPLE: the input fades out over 2 ms, then the track is silent.
    r->param(2, TrackField::Type, 0.0f);
    r->block(inL, inR);
    CHECK(std::fabs(r->out[2].l[63]) < std::fabs(inL[63]) + 1e-6f);
    r->block(inL, inR);
    r->block(inL, inR);
    CHECK((r->active & 4u) == 0);
}

TEST_CASE("notes.source: changing the type stops a sounding sample with a 2 ms fade (TRK-002)", "[notes]")
{
    TestBuffer buf(dc(100000));
    auto r = makeRig();
    r->src(0).setSample(buf.get());
    r->router.push(Rig::event(0, NoteKind::On, 0));
    r->blocks(2);
    const float level = at(*r, 0, 1, 63);
    r->param(0, TrackField::Type, 2.0f); // MIDI
    r->blocks(2);
    CHECK(at(*r, 0, 2, 0) == Catch::Approx(level).epsilon(0.05));
    CHECK(at(*r, 0, 2, kFade / 2) < level);
    CHECK(at(*r, 0, 3, kFade - kBlockFrames) == 0.0f);
    CHECK_FALSE(r->src(0).voice().active());
    r->router.push(Rig::event(0, NoteKind::On, 0)); // MIDI track: no audio source
    r->block();
    CHECK((r->active & 1u) == 0);
}

TEST_CASE("notes.source: the voice ends with a non-looping sample, its envelope is reset", "[notes]")
{
    TestBuffer buf(dc(100));
    auto r = makeRig();
    r->src(0).setSample(buf.get());
    r->router.push(Rig::event(0, NoteKind::On, 0));
    r->blocks(4);
    CHECK_FALSE(r->src(0).voice().active());
    CHECK(r->bank().finished(0));
    CHECK((r->active & 1u) == 0);
}

TEST_CASE("notes.router: MUTE MODE STOP STEPS skips a muted track's steps; pads still sound", "[notes]")
{
    TestBuffer buf(dc(100000));
    auto r = makeRig();
    r->src(0).setSample(buf.get());
    engine::mix::StripParams muted;
    muted.mute = true;
    r->mixer.setStrip(0, 0, muted, 0);
    // STOP SOUND (default): the step starts the voice (the mixer's gate silences the strip).
    CHECK_FALSE(r->mixer.stepsMuted(0));
    r->router.push(Rig::event(0, NoteKind::On, 0, NoteSource::Sequencer));
    CHECK((r->block() & 1u) != 0);
    r->src(0).choke(0);
    r->blocks(4);
    // STOP STEPS (this track's own mode): the muted track's sequencer step does nothing; a pad hit on it plays, and
    // its strip stays open.
    muted.stopSteps = true;
    r->mixer.setStrip(0, 0, muted, 0);
    CHECK(r->mixer.stepsMuted(0));
    CHECK_FALSE(r->mixer.stepsMuted(1));
    CHECK((r->mixer.audibleMask() & 1u) != 0);
    r->router.push(Rig::event(0, NoteKind::On, 0, NoteSource::Sequencer));
    CHECK((r->block() & 1u) == 0);
    r->router.pushLive(live(0, 127, 60, 0));
    CHECK((r->block() & 1u) != 0);
    // Unmuted: the steps play again.
    engine::mix::StripParams open;
    open.stopSteps = true;
    r->mixer.setStrip(0, 0, open, 0);
    CHECK_FALSE(r->mixer.stepsMuted(0));
}

// The pad-flash feed (PlayheadFeed::trackHits): every Full / Half trigger a track takes counts, from any source; a
// release, a lock-only event and a muted track's skipped step (STOP STEPS) do not.
TEST_CASE("notes.router: hits(t) counts each track's applied hits for the pad flashes", "[notes]")
{
    TestBuffer buf(dc(100000));
    auto r = makeRig();
    r->src(0).setSample(buf.get());
    r->src(1).setSample(buf.get());
    CHECK(r->router.hits(0) == 0);
    r->router.push(Rig::event(0, NoteKind::On, 0, NoteSource::Sequencer));
    r->router.push(Rig::event(0, NoteKind::Half, 32, NoteSource::Sequencer));
    r->router.push(Rig::event(1, NoteKind::LockOnly, 10, NoteSource::Sequencer));
    r->block();
    CHECK(r->router.hits(0) == 2);
    CHECK(r->router.hits(1) == 0);
    REQUIRE(r->router.pushLive(live(1, 100, 60, 1))); // a pad
    r->block();
    CHECK(r->router.hits(1) == 1);
    REQUIRE(r->router.pushLive(live(1, 0, 60, 1))); // its release
    r->block();
    CHECK(r->router.hits(1) == 1);
    engine::mix::StripParams muted;
    muted.mute = true;
    muted.stopSteps = true; // STOP STEPS: the step is skipped
    r->mixer.setStrip(0, 0, muted, 0);
    r->router.push(Rig::event(0, NoteKind::On, 0, NoteSource::Sequencer));
    r->block();
    CHECK(r->router.hits(0) == 2);
}

TEST_CASE("mixer: MUTE MODE is per track — STOP SOUND and STOP STEPS tracks side by side, under mute and solo",
          "[notes][mixer]")
{
    engine::mix::Mixer m;
    engine::mix::StripParams sound, steps;
    steps.stopSteps = true;
    // Track 1 STOP SOUND muted: gated, steps run. Track 2 STOP STEPS muted: open, steps skipped.
    sound.mute = steps.mute = true;
    m.setStrip(0, 0, sound, 0);
    m.setStrip(0, 1, steps, 0);
    CHECK((m.audibleMask() & 0b11u) == 0b10u);
    CHECK_FALSE(m.stepsMuted(0));
    CHECK(m.stepsMuted(1));
    // Unmuted, track 3 soloed: track 1 (STOP SOUND) gated, track 2 (STOP STEPS) sounds with its steps skipped.
    sound.mute = steps.mute = false;
    m.setStrip(0, 0, sound, 0);
    m.setStrip(0, 1, steps, 0);
    engine::mix::StripParams solo;
    solo.solo = true;
    m.setStrip(0, 2, solo, 0);
    CHECK((m.audibleMask() & 0b111u) == 0b110u);
    CHECK_FALSE(m.stepsMuted(0));
    CHECK(m.stepsMuted(1));
    CHECK_FALSE(m.stepsMuted(2));
}

TEST_CASE("notes.router: a live note with an instrument carries the INSTRUMENT lock (fork, tracker-first)", "[notes]")
{
    constexpr int kInstr = static_cast<int>(model::LockSlot::Instrument);
    auto r = makeRig();
    auto n = live(2, 100, 64, -1); // the tracker's audition: a MIDI-style note on track 3
    n.instrument = 7;
    REQUIRE(r->router.pushLive(n));
    auto p = live(5, 100, 60, 5); // pad 6 in PLAY mode, instrument 9
    p.instrument = 9;
    REQUIRE(r->router.pushLive(p));
    REQUIRE(r->router.pushLive(live(1, 100, 60, 1))); // no instrument: no locks (the track's own sound)
    r->block();
    const auto ev = r->router.blockEvents();
    REQUIRE(ev.size() == 3);
    float v = -1.0f;
    REQUIRE(ev[0].locks != nullptr);
    CHECK(ev[0].locks->get(kInstr, v));
    CHECK(v == 7.0f);
    CHECK(ev[0].semitones == 4);
    REQUIRE(ev[1].locks != nullptr);
    CHECK(ev[1].locks->get(kInstr, v));
    CHECK(v == 9.0f);
    CHECK(ev[2].locks == nullptr);

    // The release ends the press's note (no lock needed); a block of many instrument notes keeps each its own.
    auto off = n;
    off.velocity = 0;
    REQUIRE(r->router.pushLive(off));
    for (int i = 0; i < 16; ++i)
    {
        auto m = live(i, 100, 60, -1);
        m.channel = static_cast<std::uint8_t>(i);
        m.instrument = static_cast<std::int16_t>(i + 20);
        REQUIRE(r->router.pushLive(m));
    }
    r->block();
    const auto ev2 = r->router.blockEvents();
    REQUIRE(ev2.size() == 17);
    int ons = 0;
    for (const auto& e : ev2)
    {
        if (e.kind != NoteKind::On)
        {
            CHECK(e.locks == nullptr);
            continue;
        }
        REQUIRE(e.locks != nullptr);
        CHECK(e.locks->get(kInstr, v));
        CHECK(v == static_cast<float>(e.track + 20));
        ++ons;
    }
    CHECK(ons == 16);
}

TEST_CASE("notes.router + sampler: a pool instrument plays with its own settings (fork, P1 one pool)", "[notes][tracker]")
{
    // One ramp buffer as instruments 3–7: 3 plain, 4 from frame 10000, 5 an octave up, 6 at half volume, 7 with its
    // own slow attack (M2.2).
    TestBuffer buf(voicetest::ramp(40000, 0.0f, 1e-5f));
    std::array<const engine::voice::SampleBuffer*, 8> pool {};
    std::array<engine::voice::PoolSettings, 8> settings {};
    for (int i = 3; i <= 7; ++i)
        pool[static_cast<std::size_t>(i)] = buf.get();
    settings[4].playback.region.start = 10000;
    settings[5].playback.pitchCents = 1200.0f;
    settings[6].env.velocity = 64;
    settings[7].env.attack = 100; // a long attack: still rising at frame 200
    auto r = makeRig();
    for (int t = 0; t < 5; ++t)
    {
        r->src(t).setPool(pool.data(), settings.data(), 8);
        auto n = live(t, 127, 60, -1);
        n.channel = static_cast<std::uint8_t>(t);
        n.instrument = static_cast<std::int16_t>(3 + t);
        REQUIRE(r->router.pushLive(n));
    }
    r->blocks(5);
    const int f = 200;
    const float plain = at(*r, 0, 0, f), late = at(*r, 1, 0, f), up = at(*r, 2, 0, f), soft = at(*r, 3, 0, f),
                slow = at(*r, 4, 0, f);
    REQUIRE(plain > 0.0f);
    CHECK(late > 40.0f * plain);                       // ≈ (10000 + 200) / 200
    CHECK(up == Catch::Approx(2.0f * plain).epsilon(0.05)); // twice the speed: twice as far along the ramp
    CHECK(soft > 0.0f);
    CHECK(soft < 0.9f * plain);
    CHECK(slow > 0.0f);
    CHECK(slow < 0.5f * plain); // its own attack, not the track's instant one
}

namespace
{
// A slice table of `frames` frames with the given slice starts (P1 one pool: freesp16's table, moved points included).
engine::voice::SliceMap sliceTable(std::int64_t frames, std::initializer_list<std::int64_t> starts)
{
    engine::voice::SliceMap m;
    m.frames = frames;
    for (const auto p : starts)
        m.points[static_cast<std::size_t>(m.slices++)] = p;
    m.points[static_cast<std::size_t>(m.slices)] = frames;
    return m;
}
} // namespace

TEST_CASE("notes.router + sampler: SLICED notes — the note picks a slice of the table, untransposed (fork, P1 one pool)",
          "[notes][tracker]")
{
    TestBuffer buf(voicetest::ramp(40000, 0.0f, 1e-5f));
    std::array<const engine::voice::SampleBuffer*, 2> pool {buf.get(), nullptr};
    std::array<engine::voice::PoolSettings, 2> settings {};
    settings[0].sliceNotes = true;
    settings[0].slices = sliceTable(40000, {0, 10000, 20000, 30000}); // 4 slices
    auto r = makeRig();
    const int keys[4] = {60, 62, 59, 64}; // slice 1, slice 3, below C-4: silent, past the 4th slice: silent
    for (int t = 0; t < 4; ++t)
    {
        r->src(t).setPool(pool.data(), settings.data(), 2);
        auto n = live(t, 127, keys[t], -1);
        n.channel = static_cast<std::uint8_t>(t);
        n.instrument = 0;
        REQUIRE(r->router.pushLive(n));
    }
    r->blocks(5);
    const int f = 200;
    const float first = at(*r, 0, 0, f), third = at(*r, 1, 0, f);
    REQUIRE(first > 0.0f);
    CHECK(third == Catch::Approx(first * (20000.0f + f) / f).epsilon(0.05)); // from frame 20000, not faster
    CHECK(at(*r, 2, 0, f) == 0.0f);
    CHECK(at(*r, 3, 0, f) == 0.0f);
}

TEST_CASE("notes.router + sampler: SLICED notes follow moved slice points (fork, P1 one pool)", "[notes][tracker]")
{
    TestBuffer buf(voicetest::ramp(40000, 0.0f, 1e-5f));
    std::array<const engine::voice::SampleBuffer*, 1> pool {buf.get()};
    std::array<engine::voice::PoolSettings, 1> settings {};
    settings[0].sliceNotes = true;
    settings[0].slices = sliceTable(40000, {0, 1000, 25000}); // a moved 2nd point: slice 2 starts at 1000
    auto r = makeRig();
    const int keys[2] = {60, 61};
    for (int t = 0; t < 2; ++t)
    {
        r->src(t).setPool(pool.data(), settings.data(), 1);
        auto n = live(t, 127, keys[t], -1);
        n.channel = static_cast<std::uint8_t>(t);
        n.instrument = 0;
        REQUIRE(r->router.pushLive(n));
    }
    r->blocks(5);
    const int f = 200;
    const float first = at(*r, 0, 0, f), second = at(*r, 1, 0, f);
    REQUIRE(first > 0.0f);
    CHECK(second == Catch::Approx(first * (1000.0f + f) / f).epsilon(0.05));
}

TEST_CASE("notes.router + sampler: a sounding pool note follows its instrument's new settings (fork, P1 one pool)",
          "[notes][tracker]")
{
    TestBuffer buf(voicetest::ramp(40000, 0.0f, 1e-5f));
    std::array<const engine::voice::SampleBuffer*, 1> pool {buf.get()};
    std::array<engine::voice::PoolSettings, 1> settings {};
    settings[0].playback.region.loop = true;
    auto r = makeRig();
    r->src(0).setPool(pool.data(), settings.data(), 1);
    auto n = live(0, 127, 60, -1);
    n.instrument = 0;
    REQUIRE(r->router.pushLive(n));
    r->blocks(2);
    REQUIRE(r->src(0).poolNote() == 0);
    const float before = std::abs(r->src(0).basePitchCents());
    CHECK(before == 0.0f);
    settings[0].playback.pitchCents = 700.0f;
    r->src(0).poolChanged(0);
    CHECK(r->src(0).basePitchCents() == 700.0f);
    r->src(0).poolChanged(1); // another instrument: nothing
    CHECK(r->src(0).basePitchCents() == 700.0f);
}

TEST_CASE("notes.router + sampler: a pool note's envelope is the instrument's; the track's comes back (fork, P1 one pool)",
          "[notes][tracker]")
{
    TestBuffer buf(voicetest::ramp(40000, 0.0f, 1e-5f));
    std::array<const engine::voice::SampleBuffer*, 1> pool {buf.get()};
    std::array<engine::voice::PoolSettings, 1> settings {};
    settings[0].env.attack = 90;
    settings[0].env.attackCurve = engine::mod::EnvCurve::Curve;
    auto r = makeRig();
    auto& bank = r->bank();
    const auto track = bank.params(0);
    r->src(0).setPool(pool.data(), settings.data(), 1);
    auto n = live(0, 127, 60, -1);
    n.instrument = 0;
    REQUIRE(r->router.pushLive(n));
    r->blocks(1);
    CHECK(bank.params(0).attack == 90);
    CHECK(bank.params(0).attackCurve == engine::mod::EnvCurve::Curve);
    auto own = live(0, 127, 60, -1); // the track's own sound: its envelope again
    REQUIRE(r->router.pushLive(own));
    r->blocks(1);
    CHECK(bank.params(0) == track);
}

TEST_CASE("notes.router: JAM — KIT pads play their kit instrument on their track, KEYS pads the selected one (P3)",
          "[notes][tracker]")
{
    constexpr int kInstr = static_cast<int>(model::LockSlot::Instrument);
    using engine::notes::NoteRouter;
    auto r = makeRig();
    r->router.setPadInstrument(4, 12);                        // pad 5 → instrument 13
    r->router.setPadInstrument(NoteRouter::kKeysInstrument, 3); // KEYS → instrument 04
    r->router.setPadInstrument(99, 1);                        // out of range: ignored
    REQUIRE(r->router.pushLive(live(4, 100, 60, 4)));         // PLAY mode, pad 5: the kit's
    REQUIRE(r->router.pushLive(live(5, 100, 60, 5)));         // pad 6: none set (the track's own sound)
    auto own = live(6, 100, 60, 6);                           // a note with its own instrument keeps it
    own.instrument = 30;
    REQUIRE(r->router.pushLive(own));
    r->block();
    auto ev = r->router.blockEvents();
    REQUIRE(ev.size() == 3);
    float v = -1;
    REQUIRE(ev[0].locks != nullptr);
    CHECK(ev[0].track == 4);
    CHECK(ev[0].locks->get(kInstr, v));
    CHECK(v == 12.0f);
    CHECK(ev[1].locks == nullptr);
    REQUIRE(ev[2].locks != nullptr);
    CHECK(ev[2].locks->get(kInstr, v));
    CHECK(v == 30.0f);

    // SCALE mode (KEYS): every pad plays the selected instrument on the selected track.
    for (int pad : {4, 5, 6})
    {
        auto off = live(pad, 0, 60, pad);
        REQUIRE(r->router.pushLive(off));
    }
    r->router.setPadMode(engine::notes::PadMode::Scale);
    r->router.setSelected(9);
    REQUIRE(r->router.pushLive(live(0, 100, 60, 0)));
    r->block();
    ev = r->router.blockEvents();
    const auto on = std::find_if(ev.begin(), ev.end(), [](const auto& e) { return e.kind == NoteKind::On; });
    REQUIRE(on != ev.end());
    CHECK(on->track == 9);
    REQUIRE(on->locks != nullptr);
    CHECK(on->locks->get(kInstr, v));
    CHECK(v == 3.0f);
    r->router.setPadInstrument(NoteRouter::kKeysInstrument, -1); // step mode: none again
}

TEST_CASE("notes.router: JAM — SLICE pads play the selected instrument's slices from its AREA (P3)", "[notes][tracker]")
{
    constexpr int kInstr = static_cast<int>(model::LockSlot::Instrument);
    using engine::notes::NoteRouter;
    auto r = makeRig();
    r->router.setPadInstrument(NoteRouter::kKeysInstrument, 5);
    r->router.setPadInstrument(NoteRouter::kSliceArea, 1); // the second 16 slices
    r->router.setPadMode(engine::notes::PadMode::Slice);
    r->router.setSelected(2);
    REQUIRE(r->router.pushLive(live(3, 100, 60, 3))); // pad 4
    r->block();
    const auto ev = r->router.blockEvents();
    REQUIRE(ev.size() == 1);
    CHECK(ev[0].track == 2);
    REQUIRE(ev[0].locks != nullptr);
    float v = -1;
    CHECK(ev[0].locks->get(kInstr, v));
    CHECK(v == 5.0f);
    CHECK(ev[0].locks->get(engine::voice::kLockSlotSlice, v));
    CHECK(v == 16.0f + 3.0f);
}

TEST_CASE("notes.router + sampler: a SLICE pad on a pool instrument plays that slice of its table (P3)", "[notes][tracker]")
{
    TestBuffer buf(voicetest::ramp(40000, 0.0f, 1e-5f));
    std::array<const engine::voice::SampleBuffer*, 1> pool {buf.get()};
    std::array<engine::voice::PoolSettings, 1> settings {};
    settings[0].slices = sliceTable(40000, {0, 1000, 25000}); // a moved point: slice 2 from 1000
    auto r = makeRig();
    r->src(0).setPool(pool.data(), settings.data(), 1);
    r->src(1).setPool(pool.data(), settings.data(), 1);
    r->router.setPadInstrument(engine::notes::NoteRouter::kKeysInstrument, 0);
    r->router.setPadMode(engine::notes::PadMode::Slice);
    r->router.setSelected(0);
    REQUIRE(r->router.pushLive(live(0, 127, 60, 0))); // pad 1: slice 1
    r->router.setSelected(1);
    REQUIRE(r->router.pushLive(live(1, 127, 60, 1))); // pad 2 on track 2: slice 2
    r->blocks(5);
    const int f = 200;
    const float first = at(*r, 0, 0, f), second = at(*r, 1, 0, f);
    REQUIRE(first > 0.0f);
    CHECK(second == Catch::Approx(first * (1000.0f + f) / f).epsilon(0.05));
}

TEST_CASE("voice.pool: a MIDI slot's note starts no voice; a sample slot's does", "[voice][poolmidi]")
{
    TestBuffer own(voicetest::ramp(40000, 0.1f, 1e-5f));
    TestBuffer smp(voicetest::ramp(40000, 0.1f, 1e-5f));
    std::array<const engine::voice::SampleBuffer*, 4> pool {};
    pool[2] = smp.get();
    std::array<engine::voice::PoolSettings, 4> settings {};
    settings[3].midi.on = true; // a MIDI slot holds no sample; the track has its own sound
    auto r = makeRig();
    r->src(0).setSample(own.get());
    r->src(1).setSample(own.get());
    r->src(0).setPool(pool.data(), settings.data(), 4);
    r->src(1).setPool(pool.data(), settings.data(), 4);
    auto m = live(0, 127, 60, -1);
    m.instrument = 3;
    REQUIRE(r->router.pushLive(m));
    auto s = live(1, 127, 60, -1);
    s.channel = 1;
    s.instrument = 2;
    REQUIRE(r->router.pushLive(s));
    r->blocks(3);
    CHECK_FALSE(r->src(0).voice().mainActive());
    CHECK(r->src(1).voice().mainActive());
}

TEST_CASE("voice.pool: a MIDI slot's note cuts the track's sounding sample", "[voice][poolmidi]")
{
    TestBuffer own(voicetest::ramp(40000, 0.1f, 1e-5f));
    std::array<const engine::voice::SampleBuffer*, 2> pool {};
    std::array<engine::voice::PoolSettings, 2> settings {};
    settings[1].midi.on = true;
    auto r = makeRig();
    r->src(0).setSample(own.get());
    r->src(0).setPool(pool.data(), settings.data(), 2);
    REQUIRE(r->router.pushLive(live(0, 127, 60, -1)));
    r->blocks(3);
    REQUIRE(r->src(0).voice().mainActive());
    auto m = live(0, 127, 60, -1);
    m.instrument = 1;
    REQUIRE(r->router.pushLive(m));
    r->blocks(20);
    CHECK_FALSE(r->src(0).voice().mainActive());
}

TEST_CASE("notes.router: a full block never drops an end — the newest pending On makes room (fork 0.10.0)",
          "[notes][poolmidi]")
{
    auto r = makeRig();
    // A MIDI-in note held from the last block: its Off must reach the sinks (else the external note hangs).
    REQUIRE(r->router.pushMidi(2, 0, 64, 0, 0, 100, 0));
    r->block();
    for (int i = 0; i < NoteRouter::kMaxEvents; ++i) // the sequencer fills the block (key = its order)
    {
        auto e = Rig::event(i & 15, NoteKind::On, i * engine::kBlockFrames / NoteRouter::kMaxEvents);
        e.key = static_cast<std::uint8_t>(i);
        REQUIRE(r->router.push(e));
    }
    r->router.midiOff(10, 64, 0, 0);
    CHECK(r->router.push(Rig::event(5, NoteKind::AllOff, 20)));
    CHECK(r->router.push(Rig::event(6, NoteKind::Choke, 30)));
    CHECK(r->router.dropped() == 3); // three Ons made room
    r->block();
    const auto ev = r->router.blockEvents();
    REQUIRE(ev.size() == static_cast<std::size_t>(NoteRouter::kMaxEvents));
    int offs = 0, allOffs = 0, chokes = 0, ons = 0;
    for (const auto& e : ev)
    {
        offs += e.kind == NoteKind::Off && e.track == 2 && e.source == NoteSource::Midi ? 1 : 0;
        allOffs += e.kind == NoteKind::AllOff ? 1 : 0;
        chokes += e.kind == NoteKind::Choke ? 1 : 0;
        ons += e.kind == NoteKind::On ? 1 : 0;
    }
    CHECK(offs == 1);
    CHECK(allOffs == 1);
    CHECK(chokes == 1);
    CHECK(ons == NoteRouter::kMaxEvents - 3);
    for (const auto& e : ev) // the newest three Ons went
        CHECK((e.kind != NoteKind::On || e.key < NoteRouter::kMaxEvents - 3));
    // Only ends in the block: a further end is refused (counted).
    for (int i = 0; i < NoteRouter::kMaxEvents; ++i)
        REQUIRE(r->router.push(Rig::event(i & 15, NoteKind::AllOff, 0)));
    CHECK_FALSE(r->router.push(Rig::event(0, NoteKind::Off, 0)));
}
