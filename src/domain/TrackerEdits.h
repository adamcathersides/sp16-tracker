// TRACKER (fork: freesp16-tracker, DESIGN-v2.md): the tracker screen's edits over the existing pattern model.
//
// A tracker row is a pattern step. Its NOTE is the step's trigger plus the note lock of the track's kind:
//   - Sample / Thru tracks: the PITCH lock (semitones, −24…+24) around a root of C-4 (MIDI 60): note = 60 + pitch;
//   - MIDI / AS-1 / Plugin tracks: the NOTE lock (MIDI note 0–119).
// VEL is the cell's velocity (1–127). Every edit is one undo step (the pattern exchanged as a whole, as StepEdits).
#pragma once

#include "domain/SampleEdits.h"
#include <optional>
#include <string_view>
#include "params/Params.h"
#include "domain/StepEdits.h"
#include "model/Pattern.h"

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
struct Pattern;
}

namespace domain
{
inline constexpr int kTrackerRootNote = 60;           // C-4: a sample track's pitch 0
inline constexpr int kTrackerPitchRange = 24;         // the PITCH lock's range (semitones each way)
inline constexpr int kTrackerMaxNote = 119;           // the NOTE lock's top (B-9)
inline constexpr int kNoOffset = -128;                 // trackerSetNote: keep the cell's micro timing
inline constexpr int kMaxOffset = 23;                  // a cell's micro timing, 1/24 step (−23…+23)
inline constexpr int kNoInstrument = -2;               // trackerSetNote: leave the step's INSTR as it is (−1 clears it)

// True when the track's notes are MIDI notes (NOTE lock), false when they are a sample's pitch (PITCH lock).
bool trackerMidiNotes(const model::Project&, TrackPattern at) noexcept;
// The note step `step` plays (MIDI number), or −1 when the step holds no trigger.
int trackerNoteAt(const model::Project&, TrackPattern at, int step) noexcept;
// The lowest and highest note the track can hold.
int trackerNoteMin(const model::Project&, TrackPattern at) noexcept;
int trackerNoteMax(const model::Project&, TrackPattern at) noexcept;

// Sets the step's trigger (FULL, keeping a HALF/PARAM's kind as FULL) and its note lock; the note is clamped to the
// track's range. `velocity` 1–127 sets the cell's velocity too (0 = keep it). False when nothing changed.
bool trackerSetNote(edit::CommandBus&, TrackPattern at, int step, int note, int velocity = 0, int offset = kNoOffset,
                    int instrument = kNoInstrument);
// The INSTR a step plays (its INSTRUMENT lock), −1 = none (the track's own sound).
int trackerInstrumentAt(const model::Project&, TrackPattern at, int step) noexcept;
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
    OutputTrack, // M3: a PLUGIN instrument's OUTPUT TRACK 0–15
};
bool trackerSetInstrumentField(edit::CommandBus&, int instrument, InstrumentField, std::int64_t value,
                               std::int64_t frames = 0);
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
// Null when the slot holds no sample instrument or the parameter is not a sound / LFO parameter.
std::optional<double> instrumentParam(const model::Project&, int instrument, params::ParamId) noexcept;
// A knob's turns coalesce into one undo step. False when nothing changed / not a sample instrument.
bool setInstrumentParam(edit::CommandBus&, int instrument, params::ParamId, double value);
// Sets the velocity of a step that holds a trigger (1–127). False when the step is empty or nothing changed.
bool trackerSetVelocity(edit::CommandBus&, TrackPattern at, int step, int velocity);
// Clears the step: its trigger and every lock it holds. False when it was already empty.
bool trackerClearStep(edit::CommandBus&, TrackPattern at, int step);

// A block of rows × tracks (BLOCK: copy / cut / paste / clear). Cells and their locks, relative to the
// block's first track and row; a paste writes the whole block (empty cells too) over what is there, clipped to the
// pattern's 16 tracks × 64 rows.
struct TrackerBlock
{
    int track0 = 0, track1 = -1, row0 = 0, row1 = -1; // inclusive; empty when track1 < track0
    bool empty() const noexcept { return track1 < track0 || row1 < row0; }
    int tracks() const noexcept { return empty() ? 0 : track1 - track0 + 1; }
    int rows() const noexcept { return empty() ? 0 : row1 - row0 + 1; }
};
struct TrackerClip
{
    int tracks = 0, rows = 0;
    std::vector<model::StepCell> cells;  // [track][row], tracks × rows
    std::vector<model::StepLock> locks;  // step / track relative to the block
    bool empty() const noexcept { return tracks == 0 || rows == 0; }
};
// The block clamped to the pattern's tracks and rows (corners in any order).
TrackerBlock trackerBlock(int trackA, int rowA, int trackB, int rowB) noexcept;
TrackerClip trackerCopy(const model::Pattern&, TrackerBlock) ;
bool trackerPaste(model::Pattern&, int track, int row, const TrackerClip&);
int trackerClearBlock(model::Pattern&, TrackerBlock);
// One undo step each. False / 0 when nothing changed.
bool trackerPaste(edit::CommandBus&, TrackPattern at, int row, const TrackerClip&);   // at.track: the first track
int trackerClearBlock(edit::CommandBus&, TrackPattern at, TrackerBlock);              // at.track ignored

// ---- phrases (fork, DESIGN-v2.md appendix A2): instrument `instrument`'s phrase `phrase`; one undo step each ----
// A new phrase (16 empty lines, LPB 4, loop, base C-4) at the end of the instrument's list; returns its index (−1 when
// the instrument is empty or already holds kPhrasesPerInstrument). It becomes the instrument's playing phrase.
int trackerAddPhrase(edit::CommandBus&, int instrument);
// The phrase the instrument's notes play (−1 = phrases off: a plain hit).
bool trackerSelectPhrase(edit::CommandBus&, int instrument, int phrase);
// A line: note 0–119, model::kPhraseNoNote (clear) or model::kPhraseNoteOff; velocity 1–127 (0 = keep).
bool trackerSetPhraseLine(edit::CommandBus&, int instrument, int phrase, int line, int note, int velocity = 0);
// Fork 0.3.0: insert an empty line at `line` (the lines below move down, the last falls off) or delete it (they
// move up, an empty line comes in at the end). One undo step.
bool trackerShiftPhraseLines(edit::CommandBus&, int instrument, int phrase, int line, bool insert);
// LINES 1–64, LPB 1–16, LOOP, BASE note 0–119 (a value < 0 leaves that property).
bool trackerSetPhraseProps(edit::CommandBus&, int instrument, int phrase, int lines, int lpb, int loop, int baseNote);

// The same on a pattern in place (tests, and the commands above).
bool trackerSetNote(model::Pattern&, bool midiNotes, int track, int step, int note, int velocity,
                    int offset = kNoOffset, int instrument = kNoInstrument) noexcept;
// INSERT / DELETE a row of one track: the track's rows from `row` move down one (the
// last row of the track's length drops) or up one (an empty row enters at the end), with their locks.
bool trackerShiftRows(model::Pattern&, int track, int row, bool insert);
bool trackerShiftRows(edit::CommandBus&, TrackPattern at, int row, bool insert);
bool trackerClearStep(model::Pattern&, int track, int step);
} // namespace domain
