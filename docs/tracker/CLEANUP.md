# P4 clean-up list

Developer, 2026-12-08: "make a note of everything that needs to be cleaned up. We'll do that later." Done in two
parts: 0.8.0 (blocks 1 and 2) and the 0.9.0 branch `chore/cleanup-2` (blocks 3–5, 2026-12-22: "I would like all of
this clean up done"). None of it changed what the tracker plays; the few rows that went had no effect any more.

## Done
1. **GUI leftovers** (0.8.0): the step-sequencer screens and views, the lock UI, track types, the SCENE | PATTERN chip,
   PROJECT's stock scene import / export.
2. **Surface leftovers** (0.8.0): StepKeys, the SCENE / PATTERN / LENGTH key modes, step lamps, SHIFT + REC, ERASE.
3. **Engine** (0.9.0): ChainPlayer / ChainPlan, Arranger / ArrangementPlan, MotionPlayer, PatternData /
   PatternBuilder, FxLocks, PerfStage + Retrigger, the Sequencer's step path (swing, offsets, gates, live recording,
   ERASE, PAD STARTS SEQ); their bridge messages, feed fields and tests. The Sequencer = the song, the phrase
   audition and STOP's chokes. domain::Recorder and EngineEvent RecordedHit / ErasedStep went with it.
4. **Domain / model** (0.9.0): StepEdits, Arrangement, SceneOps' clipboard / swaps / resets, TrackerEdits' B1 step
   edits, Performer's step / pattern / REC-arm / pre-count calls; model Pattern cells / locks / track lengths,
   motion lanes, Project.arrangement, Track.trackerInstrument, SequencerSettings' RETRIGGER / OFF SET / SHIFT AREA,
   ProjectSettings' playArrangement / recQuantize / padStartsSequence (tags retired in fields.def, never reused; old
   files keep them as unknown fields); edit::SetStepCell / SetStepLock; the ParamSource lock interface. Rows removed:
   UTILITY › PLAYBACK › METRONOME › COUNT IN (nothing armed REC since 0.8.0).
   Stragglers: PadModes' "no SLICE on a MIDI track" rule, ProjectScreen's comment.
5. **Docs** (0.9.0): STATUS, CLAUDE.md "Decisions", DESIGN-v2 §7 (P4 done).

## Kept on purpose
- **ScenePatternSwitcher**: still the pass grid (pattern 1's length) of the touch strip's REPEAT, live sampling's
  boundaries, the XFADER's AUTO and the mute latch, and it activates scene 1 at start-up. Replacing it means a
  tracker-native grid (rows / LPB) for those four — a behaviour change, not a clean-up.
- **SceneImage / the per-scene tables**: the mixer, FX, LFOs and routing of scene 1 are the tracker's mixer.
- **model::Pattern** (length, pattern mutes / solos, XFADER groups): what the switcher and the mixer read.
- **Lock slots** (model::LockSlot) and their lock-only parameters: song notes carry INSTRUMENT / SLICE / PITCH locks;
  the slot table must name a parameter for every slot.
- **NoteRouter's LiveHitSink**: no production user; the router tests use it as a probe.

## Open — needs a decision (ask Developer)
- **BPM/QUANTIZE's SWING and QUANTIZE** (project.swing, project.padQuantize): shown and editable, but nothing plays
  swing or records with the quantise since 0.9.0. Removing them changes the popup and the context bar's
  BPM | QUANTIZE item on every screen (goldens, manual shots). Or give them tracker meaning (swing on the song's
  rows?).
- **Per-track sound** (Track type THRU / MIDI / AS-1 / PLUGIN, MidiTrack, PluginInstrument on a track, the track's
  sample / slices): unreachable since 0.8.0 (no track-type UI), but Track.playback / ampEnv / lfo are how the
  catalogue's sound parameters reach pool instruments (domain::instrumentParam builds a Track from an instrument),
  and PluginTracks' pool mode hosts plug-in instruments. Removing it = moving the instrument parameters off Track and
  dropping the engine's THRU / MIDI-out / plug-in-track paths: its own planned piece of work, not a clean-up.
