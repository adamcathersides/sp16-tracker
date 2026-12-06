// TRACKER (fork: freesp16-tracker, DESIGN.md §3.2 / §5): the tracker screen's edits over the existing pattern model.
//
// A tracker row is a pattern step. Its NOTE is the step's trigger plus the note lock of the track's kind:
//   - Sample / Thru tracks: the PITCH lock (semitones, −24…+24) around a root of C-4 (MIDI 60): note = 60 + pitch;
//   - MIDI / AS-1 / Plugin tracks: the NOTE lock (MIDI note 0–119).
// VEL is the cell's velocity (1–127). Every edit is one undo step (the pattern exchanged as a whole, as StepEdits).
#pragma once

#include "domain/StepEdits.h"

namespace edit
{
class CommandBus;
}
namespace model
{
struct Project;
struct Pattern;
}

namespace domain
{
inline constexpr int kTrackerRootNote = 60;           // C-4: a sample track's pitch 0
inline constexpr int kTrackerPitchRange = 24;         // the PITCH lock's range (semitones each way)
inline constexpr int kTrackerMaxNote = 119;           // the NOTE lock's top (B-9)

// True when the track's notes are MIDI notes (NOTE lock), false when they are a sample's pitch (PITCH lock).
bool trackerMidiNotes(const model::Project&, TrackPattern at) noexcept;
// The note step `step` plays (MIDI number), or −1 when the step holds no trigger.
int trackerNoteAt(const model::Project&, TrackPattern at, int step) noexcept;
// The lowest and highest note the track can hold.
int trackerNoteMin(const model::Project&, TrackPattern at) noexcept;
int trackerNoteMax(const model::Project&, TrackPattern at) noexcept;

// Sets the step's trigger (FULL, keeping a HALF/PARAM's kind as FULL) and its note lock; the note is clamped to the
// track's range. `velocity` 1–127 sets the cell's velocity too (0 = keep it). False when nothing changed.
bool trackerSetNote(edit::CommandBus&, TrackPattern at, int step, int note, int velocity = 0);
// Sets the velocity of a step that holds a trigger (1–127). False when the step is empty or nothing changed.
bool trackerSetVelocity(edit::CommandBus&, TrackPattern at, int step, int velocity);
// Clears the step: its trigger and every lock it holds. False when it was already empty.
bool trackerClearStep(edit::CommandBus&, TrackPattern at, int step);

// The same on a pattern in place (tests, and the commands above).
bool trackerSetNote(model::Pattern&, bool midiNotes, int track, int step, int note, int velocity) noexcept;
bool trackerClearStep(model::Pattern&, int track, int step);
} // namespace domain
