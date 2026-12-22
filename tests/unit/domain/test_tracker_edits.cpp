// domain/TrackerEdits (fork: freesp16-tracker): the instrument pool (sample / plug-in slots, playback settings),
// phrases, POOL helpers and the JAM kit. Each edit is one undo step and undoes exactly.
#include "domain/SliceEdits.h"
#include "domain/TrackerEdits.h"
#include "domain/TrackerEngine.h"
#include "params/Params.h"

#include "domain/ModelSlots.h"
#include "edit/CommandBus.h"
#include "edit/SetValue.h"
#include "model/Project.h"

#include <catch_amalgamated.hpp>

#include <algorithm>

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

TEST_CASE("tracker: a PLUGIN slot makes, selects and edits phrases like a sample slot (B5)", "[domain][tracker][phrase][chord]")
{
    edit::CommandBus bus;
    REQUIRE(domain::trackerLoadPluginInstrument(bus, 2, "org.example.synth", "Synth", 0));
    REQUIRE(domain::trackerAddPhrase(bus, 2) == 0);
    CHECK(domain::trackerAddPhrase(bus, 2) == 1);
    CHECK(bus.project().instruments[2].phrase == 1);
    CHECK(domain::trackerSelectPhrase(bus, 2, 0));
    CHECK(domain::trackerSetPhraseColumns(bus, 2, 0, 3));
    CHECK(domain::trackerSetPhraseLine(bus, 2, 0, 0, 64, 100, 1));
    CHECK(bus.project().instruments[2].phrases[0].columns == 3);
    // The engine gets the plug-in's phrase too (3 columns).
    const auto* ph = domain::trk::enginePhrase(bus.project(), 2, 0);
    REQUIRE(ph != nullptr);
    CHECK(ph->columns == 3);
}

TEST_CASE("tracker: phrase columns — set a note in column 2 + undo, COLUMNS clamps, lines shift every column",
          "[domain][tracker][phrase]")
{
    edit::CommandBus bus;
    REQUIRE(domain::trackerSetInstrument(bus, 0, "sha256:aa", "Pad"));
    REQUIRE(domain::trackerAddPhrase(bus, 0) == 0);
    const auto phrase = [&]() -> const model::Phrase& { return bus.project().instruments[0].phrases[0]; };
    CHECK(phrase().columns == 1);

    REQUIRE(domain::trackerSetPhraseLine(bus, 0, 0, 1, 64, 90, 2));
    CHECK(phrase().rows[1].note3 == 64);
    CHECK(phrase().rows[1].velocity3 == 90);
    CHECK(phrase().rows[1].note == model::kPhraseNoNote); // column 0 untouched
    REQUIRE(bus.undo());
    CHECK(phrase().rows[1].note3 == model::kPhraseNoNote);
    CHECK(phrase().rows[1].velocity3 == 127);

    REQUIRE(domain::trackerSetPhraseColumns(bus, 0, 0, 9));
    CHECK(phrase().columns == 4);
    REQUIRE(domain::trackerSetPhraseColumns(bus, 0, 0, 0));
    CHECK(phrase().columns == 1);
    REQUIRE(domain::trackerSetPhraseColumns(bus, 0, 0, 3));
    REQUIRE(domain::trackerSetPhraseLine(bus, 0, 0, 2, 70, 0, 3));
    REQUIRE(domain::trackerSetPhraseColumns(bus, 0, 0, 1)); // reducing keeps the hidden notes
    CHECK(phrase().columns == 1);
    CHECK(phrase().rows[2].note4 == 70);
    CHECK_FALSE(domain::trackerSetPhraseColumns(bus, 0, 5, 2));
    REQUIRE(bus.undo());
    CHECK(phrase().columns == 3);

    REQUIRE(domain::trackerSetPhraseLine(bus, 0, 0, 2, 60, 0, 0));
    REQUIRE(domain::trackerSetPhraseLine(bus, 0, 0, 2, 64, 0, 1));
    REQUIRE(domain::trackerShiftPhraseLines(bus, 0, 0, 2, true));
    CHECK(phrase().rows[2].note == model::kPhraseNoNote);
    CHECK(phrase().rows[3].note == 60);
    CHECK(phrase().rows[3].note2 == 64);
    CHECK(phrase().rows[3].note4 == 70);
    REQUIRE(domain::trackerShiftPhraseLines(bus, 0, 0, 2, false));
    CHECK(phrase().rows[2].note == 60);
    CHECK(phrase().rows[2].note2 == 64);
    CHECK(phrase().rows[2].note4 == 70);
}

TEST_CASE("tracker: a MIDI instrument (0.10.0) — load, fields, label, replaced by a sample", "[domain][tracker][trk][midi]")
{
    edit::CommandBus bus;
    REQUIRE(domain::trackerLoadMidiInstrument(bus, 4, 2));
    {
        const auto& in = bus.project().instruments[4];
        CHECK(in.isMidi());
        CHECK(in.used());
        CHECK(in.outputTrack == 2);
        CHECK(in.playback.sample.empty());
        CHECK_FALSE(in.isPlugin());
        CHECK(in.midi.port == model::MidiPortSel::Din);
        CHECK(in.midi.channel == 1);
        CHECK(in.midi.program == -1);
        CHECK(in.midi.audioIn == model::AudioReturn::Stereo);
    }
    CHECK(domain::trackerInstrumentLabel(bus.project(), 4) == "DIN CH 01");
    CHECK_FALSE(domain::trackerLoadMidiInstrument(bus, 4, 2)); // nothing changed
    CHECK_FALSE(domain::trackerLoadMidiInstrument(bus, 128, 2));
    REQUIRE(bus.undo());
    CHECK(bus.project().instruments.empty());
    REQUIRE(bus.redo());

    using F = domain::InstrumentField;
    REQUIRE(domain::trackerSetInstrumentField(bus, 4, F::MidiChannel, 17));
    CHECK(bus.project().instruments[4].midi.channel == 16);
    CHECK(domain::trackerInstrumentLabel(bus.project(), 4) == "DIN CH 16");
    REQUIRE(domain::trackerSetInstrumentField(bus, 4, F::MidiPort, 2));
    CHECK(domain::trackerInstrumentLabel(bus.project(), 4) == "BOTH CH 16");
    REQUIRE(domain::trackerSetInstrumentField(bus, 4, F::MidiPort, 1));
    CHECK(domain::trackerInstrumentLabel(bus.project(), 4) == "USB CH 16");
    REQUIRE(domain::trackerSetInstrumentField(bus, 4, F::MidiProgram, 300));
    CHECK(bus.project().instruments[4].midi.program == 127);
    REQUIRE(domain::trackerSetInstrumentField(bus, 4, F::MidiProgram, -5));
    CHECK(bus.project().instruments[4].midi.program == -1);
    REQUIRE(domain::trackerSetInstrumentField(bus, 4, F::MidiBankMsb, 200));
    CHECK(bus.project().instruments[4].midi.bankMsb == 127);
    REQUIRE(domain::trackerSetInstrumentField(bus, 4, F::MidiBankLsb, 9));
    CHECK(bus.project().instruments[4].midi.bankLsb == 9);
    REQUIRE(domain::trackerSetInstrumentField(bus, 4, F::MidiTranspose, -99));
    CHECK(bus.project().instruments[4].midi.transpose == -48);
    REQUIRE(domain::trackerSetInstrumentField(bus, 4, F::MidiVoices, 1));
    CHECK(bus.project().instruments[4].midi.voices == model::MidiVoices::Mono);
    REQUIRE(domain::trackerSetInstrumentField(bus, 4, F::MidiAudioIn, 3));
    CHECK(bus.project().instruments[4].midi.audioIn == model::AudioReturn::Right);
    REQUIRE(domain::trackerSetInstrumentField(bus, 4, F::MidiSendEarly, 5000));
    CHECK(bus.project().instruments[4].midi.sendEarlyTenthsMs == 1000);
    // a name wins over the default label
    bus.execute(edit::makeSetValue("x", domain::instrumentsValue(), [&] { auto l = bus.project().instruments; l[4].name = "Bass"; return l; }(),
                                   edit::Coalesce::No));
    CHECK(domain::trackerInstrumentLabel(bus.project(), 4) == "Bass");

    // the MIDI fields do nothing on a sample slot
    REQUIRE(domain::trackerSetInstrument(bus, 6, "sha256:cc", "Hat"));
    const auto before = bus.project().instruments;
    CHECK_FALSE(domain::trackerSetInstrumentField(bus, 6, F::MidiChannel, 5));
    CHECK(bus.project().instruments == before);

    // loading a sample or a plug-in makes the slot a plain one again
    REQUIRE(domain::trackerSetInstrument(bus, 4, "sha256:aa", "Kick"));
    CHECK_FALSE(bus.project().instruments[4].isMidi());
    REQUIRE(domain::trackerLoadMidiInstrument(bus, 4, 2));
    REQUIRE(domain::trackerLoadPluginInstrument(bus, 4, "org.example.synth", "Synth", 2));
    CHECK_FALSE(bus.project().instruments[4].isMidi());
    REQUIRE(domain::trackerLoadMidiInstrument(bus, 4, 2));
    domain::SampleLoad load;
    load.ref.id = "sha256:bb";
    load.ref.name = "Snare";
    load.frames = 1000;
    REQUIRE(domain::trackerAssignSample(bus, 4, load));
    CHECK_FALSE(bus.project().instruments[4].isMidi());
    CHECK(bus.project().instruments[4].sample() == "sha256:bb");
}

TEST_CASE("tracker: a MIDI slot on a USB host device (0.10.0 A7b) — PORT by name, label, back to DIN",
          "[domain][tracker][trk][midi]")
{
    edit::CommandBus bus;
    REQUIRE(domain::trackerLoadMidiInstrument(bus, 2, 0));
    using F = domain::InstrumentField;
    REQUIRE(domain::trackerSetInstrumentField(bus, 2, F::MidiChannel, 2));
    REQUIRE(domain::trackerSetMidiHostPort(bus, 2, "  USB Synth  "));
    {
        const auto& m = bus.project().instruments[2].midi;
        CHECK(m.port == model::MidiPortSel::Host);
        CHECK(m.hostPort == "  USB Synth  "); // the ALSA name as listed (matched exactly first)
    }
    CHECK(domain::trackerInstrumentLabel(bus.project(), 2) == "USB Synth CH 02"); // trimmed + the channel
    REQUIRE(domain::trackerSetMidiHostPort(bus, 2, "Grand Workstation 88 MIDI 1"));
    const auto label = domain::trackerInstrumentLabel(bus.project(), 2);
    CHECK(label == "Grand Wor CH 02"); // short: fits the 15 characters a slot's name shows
    CHECK(label.size() <= 15);
    CHECK_FALSE(domain::trackerSetMidiHostPort(bus, 2, "Grand Workstation 88 MIDI 1")); // unchanged
    CHECK_FALSE(domain::trackerSetMidiHostPort(bus, 2, ""));                            // no name
    CHECK_FALSE(domain::trackerSetMidiHostPort(bus, 3, "USB Synth"));                   // not a MIDI slot
    // the field number alone cannot name a device (trackerSetMidiHostPort does)
    CHECK_FALSE(domain::trackerSetInstrumentField(bus, 2, F::MidiHostPort, 0));
    // DIN / USB / BOTH again: the host device is forgotten
    REQUIRE(domain::trackerSetInstrumentField(bus, 2, F::MidiPort, 0));
    CHECK(bus.project().instruments[2].midi.port == model::MidiPortSel::Din);
    CHECK(bus.project().instruments[2].midi.hostPort.empty());
    CHECK(domain::trackerInstrumentLabel(bus.project(), 2) == "DIN CH 02");
    // the PORT knob's values stay 0–2 (HOST only by name)
    REQUIRE(domain::trackerSetInstrumentField(bus, 2, F::MidiPort, 3));
    CHECK(bus.project().instruments[2].midi.port == model::MidiPortSel::Both);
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

TEST_CASE("tracker: COLUMNS knob turns coalesce into one undo step (final review B, minor 7)", "[domain][tracker][phrase][chord]")
{
    edit::CommandBus bus;
    REQUIRE(domain::trackerSetInstrument(bus, 0, "sha256:aa", "Pad"));
    REQUIRE(domain::trackerAddPhrase(bus, 0) == 0);
    REQUIRE(domain::trackerSetPhraseLine(bus, 0, 0, 0, 60, 0, 0)); // an edit of its own before the turns
    REQUIRE(domain::trackerSetPhraseColumns(bus, 0, 0, 2));
    REQUIRE(domain::trackerSetPhraseColumns(bus, 0, 0, 3));
    REQUIRE(domain::trackerSetPhraseColumns(bus, 0, 0, 4));
    CHECK(bus.project().instruments[0].phrases[0].columns == 4);
    REQUIRE(bus.undo()); // the whole turn
    CHECK(bus.project().instruments[0].phrases[0].columns == 1);
    CHECK(bus.project().instruments[0].phrases[0].rows[0].note == 60); // the line edit is its own step
}

TEST_CASE("tracker: a MIDI slot (0.10.0) takes phrases and its own LFO; MEASURE writes SEND EARLY as its own undo step",
          "[domain][tracker][trk][midi]")
{
    edit::CommandBus bus;
    REQUIRE(domain::trackerLoadMidiInstrument(bus, 4, 2));
    // Phrases: as on a sample slot (the engine gets them too).
    REQUIRE(domain::trackerAddPhrase(bus, 4) == 0);
    REQUIRE(domain::trackerSetPhraseLine(bus, 4, 0, 0, 64, 100));
    CHECK(bus.project().instruments[4].phrases.size() == 1);
    CHECK(domain::trk::enginePhrase(bus.project(), 4, 0) != nullptr);
    CHECK(domain::trk::enginePhrase(bus.project(), 4, 1) != nullptr);
    // Its LFO (the INSTRUMENT MENU's LFO card); the sample's sound parameters stay off.
    const auto* speed = params::find("lfo.speed");
    REQUIRE(speed != nullptr);
    REQUIRE(domain::setInstrumentParam(bus, 4, speed->id, 3.0));
    CHECK(domain::instrumentParam(bus.project(), 4, speed->id).has_value());
    const auto* start = params::find("playback.start");
    REQUIRE(start != nullptr);
    CHECK_FALSE(domain::instrumentParam(bus.project(), 4, start->id).has_value());
    CHECK_FALSE(domain::setInstrumentParam(bus, 4, start->id, 100.0));
    // MEASURE's result: one undo step of its own, even right after a SEND EARLY knob turn.
    REQUIRE(domain::trackerSetInstrumentField(bus, 4, domain::InstrumentField::MidiSendEarly, 20));
    REQUIRE(domain::trackerSetMeasuredSendEarly(bus, 4, 74));
    CHECK(bus.project().instruments[4].midi.sendEarlyTenthsMs == 74);
    CHECK_FALSE(domain::trackerSetMeasuredSendEarly(bus, 4, 74)); // unchanged
    REQUIRE(domain::trackerSetMeasuredSendEarly(bus, 4, 1400));    // clamped to the most
    CHECK(bus.project().instruments[4].midi.sendEarlyTenthsMs == 1000);
    REQUIRE(bus.undo());
    REQUIRE(bus.undo());
    CHECK(bus.project().instruments[4].midi.sendEarlyTenthsMs == 20);
    REQUIRE(domain::trackerSetInstrument(bus, 6, "sha256:cc", "Hat"));
    CHECK_FALSE(domain::trackerSetMeasuredSendEarly(bus, 6, 74)); // not a MIDI slot
}
