// TRACKER (fork: sp16-tracker, DESIGN-v2.md): the instrument pool's edits (load, settings, kit, duplicate, sampling
// into a slot, sound parameters on an instrument) and the phrases. The song's own edits are domain/TrackerSong.h; the
// B1-era edits of the old step patterns went in the 0.9.0 clean-up. Every edit is one undo step.
#pragma once

#include "domain/SampleEdits.h"
#include <optional>
#include <string_view>
#include "params/Params.h"

#include <cstdint>
#include <string>
#include <vector>

namespace edit
{
class CommandBus;
}
namespace model
{
struct Project;
struct SampleRef;
}

namespace domain
{
inline constexpr int kTrackerMaxNote = 119; // a note's top (B-9)
inline constexpr int kNoOffset = -128;      // a song note's delay: keep the cell's
inline constexpr int kMaxOffset = 23;       // a song note's delay, 1/24 row (−23…+23)
inline constexpr int kNoInstrument = -2;    // a song note: leave the cell's INS as it is (−1 clears it)

// The project's instrument `index` (0–127) plays the pool sample `sampleId` ("" = empty slot); the list grows to
// hold it and trailing empty slots are dropped. One undo step. False when nothing changed or the index is invalid.
bool trackerSetInstrument(edit::CommandBus&, int index, const std::string& sampleId, const std::string& name = {});
// Fork, tracker-first: BROWSE loaded a file into instrument `index`: the file joins the project's sample pool (when new)
// and the slot becomes a fresh sample instrument playing it (the old one's settings and phrases go). One undo step
// "LOAD INSTRUMENT". False when the ref has no id, the index is invalid, or the slot already is exactly that.
// P1c: as freesp16's track load (domain::assignSample) — the region is the whole file (`frames`, 0 = unknown: to the
// end) and LOOP START the file's own loop point when it has one; `sliced` (LOAD TO SLICES) turns SLICED notes on with
// the default grid.
bool trackerLoadInstrument(edit::CommandBus&, int index, const model::SampleRef& ref, std::int64_t frames = 0,
                           std::optional<std::int64_t> loopStart = {}, bool sliced = false);
// Fork, tracker-first M3: LOAD INSTRUMENT picked a CLAP plug-in: the slot becomes a fresh PLUGIN instrument hosting
// `pluginId` (its defaults; `name` shown, `pathHint` where its binary was) heard on `outputTrack` (0–15). One undo
// step "LOAD INSTRUMENT". False when the id is empty, the index invalid, or nothing changed.
bool trackerLoadPluginInstrument(edit::CommandBus&, int index, const std::string& pluginId, const std::string& name,
                                 int outputTrack);
// 0.10.0: LOAD MIDI — the slot becomes a MIDI instrument (DIN, CH 1, program none, AUDIO IN STEREO) heard on
// `outputTrack` (0–15); its sample / plug-in go. One undo step "LOAD MIDI". False when the index is invalid or the slot
// already is exactly that.
bool trackerLoadMidiInstrument(edit::CommandBus&, int index, int outputTrack);
// The autosave's record of a PLUGIN instrument's state (clap::StateStore content id), no undo step (as
// domain::plugins::recordPluginState). False when nothing changed or the slot holds no plug-in.
bool trackerRecordInstrumentState(edit::CommandBus&, int index, const std::string& stateId);
// Fork, tracker-first M2: one of an instrument's playback settings (INSTRUMENT page knobs; a knob's turns coalesce
// into one undo step), written into its freesp16 Playback / AmpEnvelope / SliceSettings (P1 one pool). Positions are frames of its sample; `frames` = the loaded sample's length (0 = unknown: no
// clamping against it). START keeps the END where it was; END and LOOP START stay inside [START, END).
enum class InstrumentField : int
{
    Start,
    End,
    LoopStart,
    Loop,      // 0 / 1
    Reverse,   // 0 / 1
    Transpose, // semitones −24…+24 (Playback.pitchCents, PLY-020)
    Fine,      // cents −99…+99
    Volume,    // 0–127
    Envelope,  // 0 / 1: the envelope on (0 = AmpEnvelope.bypass)
    Attack,    // 0–127
    Hold,      // 0–128 (128 = INFINITY)
    Release,   // 0–128 (128 = INFINITY)
    Slices,    // 0 = SLICED notes off, else on with that grid count (snapped to 2 / 4 / 8 / 16 / 32 / 64)
    OutputTrack, // M3: a PLUGIN / MIDI instrument's OUTPUT TRACK 0–15
    // 0.10.0: a MIDI instrument (refused on other slots)
    MidiPort,      // 0 DIN, 1 USB, 2 BOTH (forgets a host device)
    MidiChannel,   // 1–16
    MidiProgram,   // −1 = none, 0–127
    MidiBankMsb,   // −1 = none, 0–127
    MidiBankLsb,   // −1 = none, 0–127
    MidiTranspose, // −48…+48
    MidiVoices,    // 0 POLY, 1 MONO
    MidiAudioIn,   // 0 OFF, 1 STEREO, 2 L, 3 R
    MidiSendEarly, // 0–1000 tenths of a millisecond
    MidiHostPort,  // A7b: a USB host device — by name only (trackerSetMidiHostPort); refused here
};
bool trackerSetInstrumentField(edit::CommandBus&, int instrument, InstrumentField, std::int64_t value,
                               std::int64_t frames = 0);
// 0.10.0 MEASURE (design §6.4): a MIDI slot's SEND EARLY from a good measurement (0.1 ms, clamped to 0–100 ms). Its own
// undo step "MEASURE" (never merged with a SEND EARLY knob turn); false when unchanged or not a MIDI slot.
bool trackerSetMeasuredSendEarly(edit::CommandBus&, int instrument, int tenthsMs);
// 0.10.0 A7b: a MIDI slot sends to a further MIDI port (a USB device on the unit's USB-A host port, a desktop port),
// named as the port list shows it (MidiPortSel::Host + hostPort). Coalesces with the PORT knob's turns ("INSTRUMENT").
// False when not a MIDI slot, the name is empty or nothing changed.
bool trackerSetMidiHostPort(edit::CommandBus&, int instrument, const std::string& portName);
// P2 POOL: an instrument's label (its own name, else the sample's / plug-in's), "" for an empty or missing slot.
std::string trackerInstrumentLabel(const model::Project&, int index);
// DUPLICATE: instrument `index` copied into the first empty slot after it (wrapping, below `limit`). Returns that
// slot (one undo step), −1 when the slot is empty or no slot is free.
int trackerDuplicateInstrument(edit::CommandBus&, int index, int limit = 64);
// P3 JAM KIT: pad `pad` (0–15) plays `instrument` (0–127; −1 = slot n, the default). One undo step "KIT"; false when
// nothing changed or out of range.
bool trackerSetKit(edit::CommandBus&, int pad, int instrument);
// The instrument pad `pad` plays (the kit's, else slot n).
int trackerKitInstrument(const model::Project&, int pad) noexcept;
// P1d (SAMPLING into the pool): a sample onto instrument `index` as freesp16's domain::assignSample puts one on a
// track — the instrument keeps its other settings (envelope, pitch, phrases …); the region is the whole file (or kept
// and clamped with keepRegion: NORMALIZE / FADE), LOOP START the file's loop point, resetSlices = the default grid. An
// empty slot becomes a fresh instrument named after the file. One undo step "LOAD SAMPLE"; false when nothing changed.
bool trackerAssignSample(edit::CommandBus&, int index, const SampleLoad&);
// DISCARD of an unsaved take: the slot back to `before` (an empty instrument empties it). One undo step `label`.
bool trackerRestoreInstrument(edit::CommandBus&, int index, const model::TrackerInstrument& before, std::string_view label);
// P1 one pool (DESIGN-v2 §2a): freesp16's sound parameters (playback.*, env.*: the PLAYBACK and AMP ENVELOPE pages)
// read and written on a pool instrument instead of a track — the same catalogue keys, ranges and units. A sound
// parameter is one whose model field lives in Playback or AmpEnvelope.
bool isSoundParam(params::ParamId) noexcept;
// DESIGN-v2 §2b: an LFO parameter (lfo.*): the instrument's own LFO when the INSTRUMENT MENU targets it.
bool isLfoParam(params::ParamId) noexcept;
// Null when the slot holds no sample instrument or the parameter is not a sound / LFO parameter (0.10.0: a MIDI slot
// has its LFO only).
std::optional<double> instrumentParam(const model::Project&, int instrument, params::ParamId) noexcept;
// A knob's turns coalesce into one undo step. False when nothing changed / not a sample instrument.
bool setInstrumentParam(edit::CommandBus&, int instrument, params::ParamId, double value);
// ---- phrases (fork, DESIGN-v2.md appendix A2): instrument `instrument`'s phrase `phrase`; one undo step each ----
// A new phrase (16 empty lines, LPB 4, loop, base C-4) at the end of the instrument's list; returns its index (−1 when
// the instrument is empty or already holds kPhrasesPerInstrument). It becomes the instrument's playing phrase.
int trackerAddPhrase(edit::CommandBus&, int instrument);
// The phrase the instrument's notes play (−1 = phrases off: a plain hit).
bool trackerSelectPhrase(edit::CommandBus&, int instrument, int phrase);
// A line: note 0–119, model::kPhraseNoNote (clear) or model::kPhraseNoteOff; velocity 1–127 (0 = keep).
bool trackerSetPhraseLine(edit::CommandBus&, int instrument, int phrase, int line, int note, int velocity = 0, int column = 0);
// Fork 0.3.0: insert an empty line at `line` (the lines below move down, the last falls off) or delete it (they
// move up, an empty line comes in at the end). One undo step.
bool trackerShiftPhraseLines(edit::CommandBus&, int instrument, int phrase, int line, bool insert);
// Note columns of the phrase, 1–4 (clamped); notes in columns past it are kept. Undo step "COLUMNS";
// a knob's turns coalesce into one.
bool trackerSetPhraseColumns(edit::CommandBus&, int instrument, int phrase, int columns);
// LINES 1–64, LPB 1–16, LOOP, BASE note 0–119 (a value < 0 leaves that property).
bool trackerSetPhraseProps(edit::CommandBus&, int instrument, int phrase, int lines, int lpb, int loop, int baseNote);

} // namespace domain
