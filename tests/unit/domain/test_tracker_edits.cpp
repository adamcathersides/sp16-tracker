// domain/TrackerEdits (fork: freesp16-tracker): a tracker NOTE is a trigger plus the track's note lock (PITCH around
// C-4 on sample tracks, NOTE on MIDI / AS-1 / Plugin tracks); VEL is the cell's velocity; CLEAR empties the row (cell
// and locks). Each edit is one undo step and undoes to the exact pattern.
#include "domain/SliceEdits.h"
#include "domain/TrackerEdits.h"

#include "edit/CommandBus.h"
#include "model/Project.h"

#include <catch_amalgamated.hpp>

#include <algorithm>

namespace
{
model::Project& proj(edit::CommandBus& bus)
{
    return const_cast<model::Project&>(bus.project());
}
model::Pattern& pat(edit::CommandBus& bus)
{
    return proj(bus).scenes[1].patterns[2];
}
constexpr domain::TrackPattern kAt {1, 2, 5};
} // namespace

TEST_CASE("tracker: a note on a sample track is a FULL trigger and a PITCH lock around C-4", "[domain][tracker]")
{
    edit::CommandBus bus;
    proj(bus).scenes[1].tracks[5].type = model::TrackType::Sample;
    const auto before = pat(bus);

    REQUIRE(domain::trackerSetNote(bus, kAt, 3, 64, 90)); // E-4: +4 semitones
    const auto& p = bus.project().scenes[1].patterns[2];
    CHECK(p.cells[5][3].trig == model::Trig::Full);
    CHECK(p.cells[5][3].velocity == 90);
    REQUIRE(p.lock(3, 5, model::LockSlot::Pitch) != nullptr);
    CHECK(p.lock(3, 5, model::LockSlot::Pitch)->value == 4.0);
    CHECK(domain::trackerNoteAt(bus.project(), kAt, 3) == 64);
    CHECK(domain::trackerNoteAt(bus.project(), kAt, 4) == -1);

    // Out of the PITCH range: clamped to ±24.
    REQUIRE(domain::trackerSetNote(bus, kAt, 4, 100));
    CHECK(domain::trackerNoteAt(bus.project(), kAt, 4) == domain::kTrackerRootNote + domain::kTrackerPitchRange);
    CHECK(bus.project().scenes[1].patterns[2].cells[5][4].velocity == 127); // a new step: full velocity

    // The same note again: nothing to do.
    CHECK_FALSE(domain::trackerSetNote(bus, kAt, 3, 64, 90));

    REQUIRE(bus.undo());
    REQUIRE(bus.undo());
    CHECK(bus.project().scenes[1].patterns[2] == before);
}

TEST_CASE("tracker: a note on a MIDI or plugin track is a NOTE lock", "[domain][tracker]")
{
    edit::CommandBus bus;
    for (auto type : {model::TrackType::Midi, model::TrackType::Plugin, model::TrackType::As1})
    {
        proj(bus).scenes[1].tracks[5].type = type;
        REQUIRE(domain::trackerMidiNotes(bus.project(), kAt));
        CHECK(domain::trackerNoteMin(bus.project(), kAt) == 0);
        CHECK(domain::trackerNoteMax(bus.project(), kAt) == domain::kTrackerMaxNote);
        domain::trackerClearStep(bus, kAt, 0);
        REQUIRE(domain::trackerSetNote(bus, kAt, 0, 37));
        const auto& p = bus.project().scenes[1].patterns[2];
        REQUIRE(p.lock(0, 5, model::LockSlot::MidiNote) != nullptr);
        CHECK(p.lock(0, 5, model::LockSlot::MidiNote)->value == 37.0);
        CHECK(p.lock(0, 5, model::LockSlot::Pitch) == nullptr);
        CHECK(domain::trackerNoteAt(bus.project(), kAt, 0) == 37);
    }
}

TEST_CASE("tracker: an unlocked trigger shows the track's own note", "[domain][tracker]")
{
    edit::CommandBus bus;
    proj(bus).scenes[1].tracks[5].type = model::TrackType::Sample;
    proj(bus).scenes[1].tracks[5].playback.pitchCents = -300;
    pat(bus).cells[5][7].trig = model::Trig::Full;
    CHECK(domain::trackerNoteAt(bus.project(), kAt, 7) == 57); // A-3
    pat(bus).cells[5][8].trig = model::Trig::Param; // a PARAM step plays no note
    CHECK(domain::trackerNoteAt(bus.project(), kAt, 8) == -1);

    proj(bus).scenes[1].tracks[5].type = model::TrackType::Midi;
    proj(bus).scenes[1].tracks[5].midi.notes[0] = 48;
    CHECK(domain::trackerNoteAt(bus.project(), kAt, 7) == 48);
}

TEST_CASE("tracker: VEL edits a trigger's velocity only", "[domain][tracker]")
{
    edit::CommandBus bus;
    CHECK_FALSE(domain::trackerSetVelocity(bus, kAt, 2, 50)); // empty step
    REQUIRE(domain::trackerSetNote(bus, kAt, 2, 60));
    REQUIRE(domain::trackerSetVelocity(bus, kAt, 2, 50));
    CHECK(bus.project().scenes[1].patterns[2].cells[5][2].velocity == 50);
    REQUIRE(domain::trackerSetVelocity(bus, kAt, 2, 500)); // clamped
    CHECK(bus.project().scenes[1].patterns[2].cells[5][2].velocity == 127);
    CHECK_FALSE(domain::trackerSetVelocity(bus, kAt, 2, 127));
}

TEST_CASE("tracker: CLEAR empties the row's cell and every lock, other tracks untouched", "[domain][tracker]")
{
    edit::CommandBus bus;
    pat(bus).cells[5][9].trig = model::Trig::Full;
    pat(bus).cells[6][9].trig = model::Trig::Full;
    pat(bus).setLock({9, 5, model::LockSlot::Pitch, 2.0, {}});
    pat(bus).setLock({9, 5, model::LockSlot::Pan, 10.0, {}});
    pat(bus).setLock({9, 6, model::LockSlot::Pan, 10.0, {}});
    const auto before = pat(bus);

    REQUIRE(domain::trackerClearStep(bus, kAt, 9));
    const auto& p = bus.project().scenes[1].patterns[2];
    CHECK(p.cells[5][9].empty());
    CHECK(p.lock(9, 5, model::LockSlot::Pitch) == nullptr);
    CHECK(p.lock(9, 5, model::LockSlot::Pan) == nullptr);
    CHECK_FALSE(p.cells[6][9].empty());
    CHECK(p.lock(9, 6, model::LockSlot::Pan) != nullptr);
    CHECK(std::is_sorted(p.locks.begin(), p.locks.end(), model::StepLock::before));
    CHECK_FALSE(domain::trackerClearStep(bus, kAt, 9)); // already empty

    REQUIRE(bus.undo());
    CHECK(bus.project().scenes[1].patterns[2] == before);
}

TEST_CASE("tracker: rows outside 0–63 are refused", "[domain][tracker]")
{
    edit::CommandBus bus;
    CHECK_FALSE(domain::trackerSetNote(bus, kAt, -1, 60));
    CHECK_FALSE(domain::trackerSetNote(bus, kAt, core::kStepsPerPattern, 60));
    CHECK_FALSE(domain::trackerClearStep(bus, kAt, 64));
    CHECK(domain::trackerNoteAt(bus.project(), kAt, 99) == -1);
}

TEST_CASE("tracker: a block copies cells and locks, pastes over the target (clipped) and clears", "[domain][tracker]")
{
    edit::CommandBus bus;
    auto& p0 = pat(bus);
    p0.cells[2][4].trig = model::Trig::Full;
    p0.cells[2][4].velocity = 50;
    p0.cells[3][5].trig = model::Trig::Half;
    p0.setLock({4, 2, model::LockSlot::Pitch, 3.0, {}});
    p0.setLock({5, 3, model::LockSlot::Pan, -8.0, {}});
    p0.cells[10][21].trig = model::Trig::Full; // in the paste target: overwritten by the clip's empty cell
    p0.setLock({21, 10, model::LockSlot::Pan, 1.0, {}});
    const auto before = pat(bus);

    const auto block = domain::trackerBlock(3, 5, 2, 4); // corners in any order
    CHECK(block.track0 == 2);
    CHECK(block.row1 == 5);
    const auto clip = domain::trackerCopy(bus.project().scenes[1].patterns[2], block);
    REQUIRE(clip.tracks == 2);
    REQUIRE(clip.rows == 2);
    CHECK(clip.locks.size() == 2);

    REQUIRE(domain::trackerPaste(bus, {1, 2, 9}, 20, clip)); // tracks 9–10, rows 20–21
    const auto& p = bus.project().scenes[1].patterns[2];
    CHECK(p.cells[9][20].velocity == 50);
    CHECK(p.cells[10][21].trig == model::Trig::Half);
    REQUIRE(p.lock(20, 9, model::LockSlot::Pitch) != nullptr);
    CHECK(p.lock(21, 10, model::LockSlot::Pan)->value == -8.0);
    CHECK(std::is_sorted(p.locks.begin(), p.locks.end(), model::StepLock::before));

    // Clipped at the pattern's edge: track 15, row 63.
    REQUIRE(domain::trackerPaste(bus, {1, 2, 15}, 63, clip));
    CHECK(bus.project().scenes[1].patterns[2].cells[15][63].velocity == 50);

    REQUIRE(domain::trackerClearBlock(bus, {1, 2, 0}, domain::trackerBlock(9, 20, 10, 21)) > 0);
    CHECK(bus.project().scenes[1].patterns[2].cells[9][20].empty());
    CHECK(bus.project().scenes[1].patterns[2].lock(21, 10, model::LockSlot::Pan) == nullptr);

    REQUIRE(bus.undo());
    REQUIRE(bus.undo());
    REQUIRE(bus.undo());
    CHECK(bus.project().scenes[1].patterns[2] == before);
}

TEST_CASE("tracker: live recording keeps where in the row the note was played", "[domain][tracker]")
{
    edit::CommandBus bus;
    REQUIRE(domain::trackerSetNote(bus, kAt, 6, 60, 100, -7));
    CHECK(bus.project().scenes[1].patterns[2].cells[5][6].offset == -7);
    REQUIRE(domain::trackerSetNote(bus, kAt, 6, 62, 100)); // kNoOffset: the timing stays
    CHECK(bus.project().scenes[1].patterns[2].cells[5][6].offset == -7);
    REQUIRE(domain::trackerSetNote(bus, kAt, 7, 60, 100, 99)); // clamped
    CHECK(bus.project().scenes[1].patterns[2].cells[5][7].offset == domain::kMaxOffset);
}

TEST_CASE("tracker: INSERT / DELETE a row move the track's rows and locks within its length", "[domain][tracker]")
{
    edit::CommandBus bus;
    pat(bus).length = 16;
    for (int r : {2, 5, 15})
    {
        pat(bus).cells[5][static_cast<std::size_t>(r)].trig = model::Trig::Full;
        pat(bus).cells[5][static_cast<std::size_t>(r)].velocity = static_cast<std::uint8_t>(r + 1);
    }
    pat(bus).setLock({5, 5, model::LockSlot::Pitch, 2.0, {}});
    pat(bus).setLock({15, 5, model::LockSlot::Pan, 1.0, {}});
    pat(bus).cells[6][5].trig = model::Trig::Full; // another track: untouched
    const auto before = pat(bus);

    REQUIRE(domain::trackerShiftRows(bus, kAt, 3, true)); // insert at row 3
    const auto& p = bus.project().scenes[1].patterns[2];
    CHECK(p.cells[5][2].velocity == 3);
    CHECK(p.cells[5][3].empty());
    CHECK(p.cells[5][6].velocity == 6); // row 5 → 6
    CHECK(p.lock(6, 5, model::LockSlot::Pitch) != nullptr);
    CHECK(p.lock(15, 5, model::LockSlot::Pan) == nullptr); // row 15 fell off the 16-row track
    CHECK(p.cells[5][15].empty());
    CHECK_FALSE(p.cells[6][5].empty());

    REQUIRE(domain::trackerShiftRows(bus, kAt, 2, false)); // delete row 2: the rest moves up
    CHECK(bus.project().scenes[1].patterns[2].cells[5][2].empty()); // the inserted blank came up
    CHECK(bus.project().scenes[1].patterns[2].cells[5][5].velocity == 6);
    CHECK(bus.project().scenes[1].patterns[2].lock(5, 5, model::LockSlot::Pitch) != nullptr);
    CHECK(std::is_sorted(bus.project().scenes[1].patterns[2].locks.begin(),
                         bus.project().scenes[1].patterns[2].locks.end(), model::StepLock::before));
    CHECK_FALSE(domain::trackerShiftRows(bus, kAt, 16, true)); // past the track's length

    REQUIRE(bus.undo());
    REQUIRE(bus.undo());
    CHECK(bus.project().scenes[1].patterns[2] == before);
}

TEST_CASE("tracker: an instrument slot takes a pool sample, grows the list, trims trailing empties, undoes", "[domain][tracker]")
{
    edit::CommandBus bus;
    REQUIRE(domain::trackerSetInstrument(bus, 3, "sha256:aa", "Kick"));
    REQUIRE(bus.project().instruments.size() == 4);
    CHECK(bus.project().instruments[3].sample() == "sha256:aa");
    CHECK(bus.project().instruments[3].name == "Kick");
    CHECK(bus.project().instruments[0].sample().empty());
    CHECK_FALSE(domain::trackerSetInstrument(bus, 3, "sha256:aa", "Kick")); // no change
    CHECK_FALSE(domain::trackerSetInstrument(bus, 128, "sha256:bb"));     // out of range
    CHECK_FALSE(domain::trackerSetInstrument(bus, 9, ""));                // clearing past the end
    REQUIRE(domain::trackerSetInstrument(bus, 3, ""));                    // clear: the list trims to nothing
    CHECK(bus.project().instruments.empty());
    REQUIRE(bus.undo());
    CHECK(bus.project().instruments.size() == 4);
    REQUIRE(bus.undo());
    CHECK(bus.project().instruments.empty());
}

TEST_CASE("tracker: LOAD INSTRUMENT adds the file to the pool and makes the slot a fresh instrument, one undo", "[domain][tracker]")
{
    edit::CommandBus bus;
    REQUIRE(domain::trackerSetInstrument(bus, 2, "sha256:old", "Old"));
    REQUIRE(domain::trackerSetInstrumentField(bus, 2, domain::InstrumentField::Transpose, 7, 0));
    REQUIRE(bus.project().instruments[2].playback.pitchCents == 700);
    model::SampleRef ref {"sha256:kick", "$Lib/Kick.wav", "Kick"};
    REQUIRE(domain::trackerLoadInstrument(bus, 2, ref));
    const auto& p = bus.project();
    REQUIRE(p.sample("sha256:kick") != nullptr);
    CHECK(p.sample("sha256:kick")->path == "$Lib/Kick.wav");
    CHECK(p.instruments[2].sample() == "sha256:kick");
    CHECK(p.instruments[2].name == "Kick");
    CHECK(p.instruments[2].playback.pitchCents == 0); // a fresh instrument
    CHECK_FALSE(domain::trackerLoadInstrument(bus, 2, ref)); // the same: no change
    REQUIRE(domain::trackerLoadInstrument(bus, 40, ref));     // the pool keeps one entry
    CHECK(std::count_if(bus.project().samples.begin(), bus.project().samples.end(),
                        [](const model::SampleRef& r) { return r.id == "sha256:kick"; }) == 1);
    CHECK_FALSE(domain::trackerLoadInstrument(bus, 2, model::SampleRef {}));
    CHECK_FALSE(domain::trackerLoadInstrument(bus, 128, ref));
    REQUIRE(bus.undo());
    REQUIRE(bus.undo()); // one step: the slot and the pool entry together
    CHECK(bus.project().instruments[2].sample() == "sha256:old");
    CHECK(bus.project().instruments[2].playback.pitchCents == 700);
    CHECK(bus.project().sample("sha256:kick") == nullptr);
}

TEST_CASE("tracker: a PLUGIN instrument (M3) — load, OUTPUT TRACK, its state recorded without undo, clear", "[domain][tracker]")
{
    edit::CommandBus bus;
    REQUIRE(domain::trackerLoadPluginInstrument(bus, 4, "org.example.synth", "Synth", 9));
    const auto& in = bus.project().instruments[4];
    CHECK(in.isPlugin());
    CHECK(in.used());
    CHECK(in.sample().empty());
    CHECK(in.plugin.name == "Synth");
    CHECK(in.outputTrack == 9);
    CHECK_FALSE(domain::trackerLoadPluginInstrument(bus, 4, "", "x", 0));
    REQUIRE(domain::trackerSetInstrumentField(bus, 4, domain::InstrumentField::OutputTrack, 30));
    CHECK(bus.project().instruments[4].outputTrack == 15); // clamped to the tracks
    REQUIRE(domain::trackerRecordInstrumentState(bus, 4, "sha256:s1"));
    CHECK(bus.project().instruments[4].plugin.state == "sha256:s1");
    CHECK_FALSE(domain::trackerRecordInstrumentState(bus, 4, "sha256:s1"));
    CHECK_FALSE(domain::trackerRecordInstrumentState(bus, 0, "sha256:s1")); // no plug-in there
    REQUIRE(bus.undo()); // the OUTPUT TRACK turn (the state record is no step of its own)
    CHECK(bus.project().instruments[4].outputTrack == 9);
    // The undo restores the list as it was, state id included: the host does not mount a pool plug-in again for a
    // state id alone (only a new plug-in id); its next autosave records the live state again (app/PluginHost).
    CHECK(bus.project().instruments[4].plugin.state.empty());
    // A sample loaded into the slot replaces the plug-in; clearing empties the slot entirely.
    REQUIRE(domain::trackerSetInstrument(bus, 4, "sha256:aa", "Kick"));
    CHECK_FALSE(bus.project().instruments[4].isPlugin());
    REQUIRE(domain::trackerLoadPluginInstrument(bus, 4, "org.example.synth", "Synth", 2));
    REQUIRE(domain::trackerSetInstrument(bus, 4, ""));
    CHECK(bus.project().instruments.empty());
}

TEST_CASE("tracker: a note can carry its INSTR; −1 clears it, kNoInstrument leaves it", "[domain][tracker]")
{
    edit::CommandBus bus;
    REQUIRE(domain::trackerSetNote(bus, kAt, 4, 60, 100, domain::kNoOffset, 5));
    CHECK(domain::trackerInstrumentAt(bus.project(), kAt, 4) == 5);
    REQUIRE(domain::trackerSetNote(bus, kAt, 4, 62)); // another note, INSTR kept
    CHECK(domain::trackerInstrumentAt(bus.project(), kAt, 4) == 5);
    REQUIRE(domain::trackerSetNote(bus, kAt, 4, 62, 0, domain::kNoOffset, -1));
    CHECK(domain::trackerInstrumentAt(bus.project(), kAt, 4) == -1);
    REQUIRE(domain::trackerSetNote(bus, kAt, 5, 60, 0, domain::kNoOffset, 999)); // clamped to 7F
    CHECK(domain::trackerInstrumentAt(bus.project(), kAt, 5) == 127);
}

TEST_CASE("tracker: phrases — add, select, lines, properties, undo", "[domain][tracker][phrase]")
{
    edit::CommandBus bus;
    CHECK(domain::trackerAddPhrase(bus, 0) == -1); // no instrument yet
    REQUIRE(domain::trackerSetInstrument(bus, 0, "sha256:aa", "Bass"));
    REQUIRE(domain::trackerAddPhrase(bus, 0) == 0);
    const auto& inst = [&]() -> const model::TrackerInstrument& { return bus.project().instruments[0]; };
    CHECK(inst().phrase == 0); // a new phrase plays
    CHECK(inst().phrases[0].rows.size() == 16);

    REQUIRE(domain::trackerSetPhraseLine(bus, 0, 0, 2, 64, 90));
    CHECK(inst().phrases[0].rows[2].note == 64);
    CHECK(inst().phrases[0].rows[2].velocity == 90);
    REQUIRE(domain::trackerSetPhraseLine(bus, 0, 0, 3, model::kPhraseNoteOff));
    CHECK(inst().phrases[0].rows[3].note == model::kPhraseNoteOff);
    CHECK_FALSE(domain::trackerSetPhraseLine(bus, 0, 0, 16, 60)); // past its 16 lines

    // 0.3.0: insert / delete a line at line 2 (E-4 there, OFF on 3).
    REQUIRE(domain::trackerShiftPhraseLines(bus, 0, 0, 2, true));
    CHECK(inst().phrases[0].rows[2].note == model::kPhraseNoNote);
    CHECK(inst().phrases[0].rows[3].note == 64);
    CHECK(inst().phrases[0].rows[4].note == model::kPhraseNoteOff);
    CHECK(inst().phrases[0].rows.size() == 16);
    REQUIRE(domain::trackerShiftPhraseLines(bus, 0, 0, 0, false));
    CHECK(inst().phrases[0].rows[2].note == 64);
    CHECK(inst().phrases[0].rows[3].note == model::kPhraseNoteOff);
    CHECK(inst().phrases[0].rows[15].note == model::kPhraseNoNote);
    CHECK_FALSE(domain::trackerShiftPhraseLines(bus, 0, 0, 16, true));
    bus.undo();
    bus.undo();
    CHECK(inst().phrases[0].rows[2].note == 64); // back as before the two shifts

    REQUIRE(domain::trackerSetPhraseProps(bus, 0, 0, 8, 8, 0, 48));
    CHECK(inst().phrases[0].lines == 8);
    CHECK(inst().phrases[0].rows.size() == 8);
    CHECK(inst().phrases[0].lpb == 8);
    CHECK_FALSE(inst().phrases[0].loop);
    CHECK(inst().phrases[0].baseNote == 48);
    REQUIRE(domain::trackerSetPhraseProps(bus, 0, 0, 200, -1, -1, -1)); // clamped to 64
    CHECK(inst().phrases[0].lines == model::kPhraseMaxLines);

    REQUIRE(domain::trackerSelectPhrase(bus, 0, -1));
    CHECK(inst().phrase == -1);
    REQUIRE(bus.undo());
    CHECK(inst().phrase == 0);
}

TEST_CASE("tracker: an instrument's playback settings — the knobs write freesp16's Playback / AmpEnvelope / slices (P1)",
          "[domain][tracker]")
{
    using F = domain::InstrumentField;
    constexpr std::int64_t kFrames = 10000;
    edit::CommandBus bus;
    CHECK_FALSE(domain::trackerSetInstrumentField(bus, 2, F::Start, 100, kFrames)); // an empty slot
    REQUIRE(domain::trackerSetInstrument(bus, 2, "sha256:aa", "Pad"));
    const auto& in = [&]() -> const model::Playback& { return bus.project().instruments[2].playback; };
    const auto& env = [&]() -> const model::AmpEnvelope& { return bus.project().instruments[2].ampEnv; };
    const auto& inst = [&]() -> const model::TrackerInstrument& { return bus.project().instruments[2]; };

    REQUIRE(domain::trackerSetInstrumentField(bus, 2, F::Start, 1000, kFrames));
    CHECK(in().start == 1000);
    CHECK(in().length == model::playback::kWholeSample); // still to the end
    REQUIRE(domain::trackerSetInstrumentField(bus, 2, F::End, 8000, kFrames));
    CHECK(in().length == 7000);
    REQUIRE(domain::trackerSetInstrumentField(bus, 2, F::Start, 3000, kFrames)); // END stays at 8000
    CHECK(in().start == 3000);
    CHECK(in().length == 5000);
    REQUIRE(domain::trackerSetInstrumentField(bus, 2, F::Start, 99999, kFrames)); // past END: the last frame before it
    CHECK(in().start == 7999);
    CHECK(in().length == 1);
    REQUIRE(domain::trackerSetInstrumentField(bus, 2, F::Start, 0, kFrames));
    REQUIRE(domain::trackerSetInstrumentField(bus, 2, F::End, kFrames, kFrames)); // to the end again
    CHECK(in().length == model::playback::kWholeSample);
    REQUIRE(domain::trackerSetInstrumentField(bus, 2, F::LoopStart, 20000, kFrames));
    CHECK(in().loopStart == kFrames - 1);
    REQUIRE(domain::trackerSetInstrumentField(bus, 2, F::Loop, 1));
    REQUIRE(domain::trackerSetInstrumentField(bus, 2, F::Reverse, 1));
    REQUIRE(domain::trackerSetInstrumentField(bus, 2, F::Transpose, -60)); // clamped to −24 st (PLY-020)
    REQUIRE(domain::trackerSetInstrumentField(bus, 2, F::Fine, 250));      // −99 … +99 cents
    REQUIRE(domain::trackerSetInstrumentField(bus, 2, F::Volume, 64));
    CHECK(in().loop);
    CHECK(in().reverse);
    CHECK(in().pitchCents == -2400 + 99);
    CHECK(env().volume == 64);
    CHECK_FALSE(domain::trackerSetInstrumentField(bus, 2, F::Volume, 64)); // no change
    REQUIRE(domain::trackerSetInstrumentField(bus, 2, F::Envelope, 0));    // envelope off = bypass
    CHECK(env().bypass);
    REQUIRE(domain::trackerSetInstrumentField(bus, 2, F::Envelope, 1));
    REQUIRE(domain::trackerSetInstrumentField(bus, 2, F::Attack, 300));
    REQUIRE(domain::trackerSetInstrumentField(bus, 2, F::Hold, 64));
    CHECK(env().hold == 0.5);
    REQUIRE(domain::trackerSetInstrumentField(bus, 2, F::Hold, 300)); // clamped to INFINITY
    REQUIRE(domain::trackerSetInstrumentField(bus, 2, F::Release, 32));
    CHECK_FALSE(env().bypass);
    CHECK(env().attack == 1.0);
    CHECK(env().hold == 1.0);
    CHECK(env().release == 0.25);
    REQUIRE(domain::trackerSetInstrumentField(bus, 2, F::Slices, 99));
    CHECK(inst().sliceNotes);
    CHECK(inst().slices.gridCount == 64);
    REQUIRE(domain::trackerSetInstrumentField(bus, 2, F::Slices, 5)); // a grid count of the list
    CHECK(inst().slices.gridCount == domain::slice::validCount(5));
    REQUIRE(domain::trackerSetInstrumentField(bus, 2, F::Slices, 1)); // below 2: SLICED notes off, the grid kept
    CHECK_FALSE(inst().sliceNotes);
    REQUIRE(bus.undo()); // the knob edits coalesce: one step back to the bare instrument
    CHECK(in().start == 0);
    CHECK(env().volume == 127);
    CHECK_FALSE(in().loop);
}

TEST_CASE("tracker: POOL — an instrument's label, DUPLICATE into the next empty slot (P2)", "[domain][tracker]")
{
    edit::CommandBus bus;
    CHECK(domain::trackerInstrumentLabel(bus.project(), 0).empty());
    CHECK(domain::trackerDuplicateInstrument(bus, 0) == -1); // empty: nothing to copy
    REQUIRE(domain::trackerSetInstrument(bus, 0, "sha256:aa", "Kick"));
    REQUIRE(domain::trackerSetInstrument(bus, 1, "sha256:bb", "Snare"));
    REQUIRE(domain::trackerSetInstrumentField(bus, 0, domain::InstrumentField::Transpose, 3));
    CHECK(domain::trackerInstrumentLabel(bus.project(), 0) == "Kick");
    REQUIRE(domain::trackerLoadPluginInstrument(bus, 5, "org.example.synth", "Synth", 2));
    CHECK(domain::trackerInstrumentLabel(bus.project(), 5) == "Synth");
    CHECK(domain::trackerDuplicateInstrument(bus, 0) == 2); // 01 → 03 (02 is used)
    REQUIRE(bus.project().instruments.size() >= 3);
    CHECK(bus.project().instruments[2] == bus.project().instruments[0]);
    CHECK(domain::trackerDuplicateInstrument(bus, 5, 6) == 3); // wraps inside the first 6: 06 → 04
    REQUIRE(bus.undo());
    REQUIRE(bus.undo());
    CHECK_FALSE(bus.project().instruments[2].used());
}

TEST_CASE("tracker: JAM KIT — a pad's instrument (default slot n), one undo step each (P3)", "[domain][tracker]")
{
    edit::CommandBus bus;
    CHECK(domain::trackerKitInstrument(bus.project(), 4) == 4); // default: slot n
    REQUIRE(domain::trackerSetKit(bus, 4, 20));
    CHECK(domain::trackerKitInstrument(bus.project(), 4) == 20);
    CHECK(bus.project().song.kit.size() == 5);
    CHECK_FALSE(domain::trackerSetKit(bus, 4, 20)); // no change
    CHECK_FALSE(domain::trackerSetKit(bus, 16, 1)); // no such pad
    CHECK_FALSE(domain::trackerSetKit(bus, 2, 128)); // no such instrument
    REQUIRE(domain::trackerSetKit(bus, 4, 4));      // back to its own slot: the default, the list trims
    CHECK(bus.project().song.kit.empty());
    REQUIRE(bus.undo());
    CHECK(domain::trackerKitInstrument(bus.project(), 4) == 20);
}
