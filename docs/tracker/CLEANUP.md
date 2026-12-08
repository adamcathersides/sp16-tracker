# P4 clean-up list (deferred)

Developer, 2026-12-08: "make a note of everything that needs to be cleaned up. We'll do that later."
The user-visible part of P4 is done: tracker-only mode (P4a), the step-sequencer screens + their app views removed
(P4b), and the STEP / BAR keys picking pool slots on every screen (P4b surface). Everything below is code that still
compiles and runs but is dead or only half-used by the tracker. None of it changes what the user sees or hears.
Do it in this order, one commit per block, every suite green before each commit (CLAUDE.md "How to work").

## 1. GUI leftovers
- View headers with no screen: `gui/screens/sequence/SequenceView.h`, `motion/MotionView.h`,
  `arranger/ArrangerView.h`, `scenemanager/SceneManagerView.h`. Users still compiling against them:
  `trackmenu/TrackMenuScreen.cpp` (sequence / motion cards), `popups/TrackScreenPopups.cpp` (motion.addLane popup),
  `render/RenderScreen.cpp` (ARRANGEMENT mode; always disabled now — remove the mode, keep PATTERN / song render).
- `trackmenu/TrackMenuScreen.cpp`: the TrackPanel still carries freesp16 TRACK MENU parts the INSTRUMENT MENU /
  CHANNEL menu never show (SEQUENCE / MOTION / MIDI cards, track type, stepHeld lock states, track-sound identity).
- MIDI-track remnants: `track.type` / `noteTrack` checks (Shell, SurfaceHost SetScale target, TrackPopups,
  SetScaleScreen's `track.setScaleMidi`, app/views/track/Lfo.cpp, PluginHost, views/track/PluginPage.cpp). Tracks are
  mixer channels now; MIDI instruments come back later as pool instruments (DESIGN-v2 §7).
- Parameter-lock UI: `UiState::stepHeld` / `heldPatternStep()` and the lock paths in PLAYBACK, AMP ENV, LFO, FX,
  OUTPUT, KnobStrip "STEP n" tab, Shell lock logging. stepHeld is never set since P4b surface — remove the paths.
- Shell: `kTrackType`, `kSceneManager`, `cb.sceneSelected`, scene / pattern text on the context bar (SCENE | PATTERN
  shows the step sequencer's scene / pattern — replace with something tracker-meaningful, e.g. pattern / order
  position; ask Developer), jumpTarget comments.
- PROJECT: EXPORT SCENE / IMPORT SCENE rows (`project/ProjectSource.h`, ProjectScreen) — stock-scene concepts.
- Commands.md files of removed screens are gone; check `render/Commands.md` and other docs naming them.

## 2. Surface leftovers
- `surface/StepKeys.{h,cpp}`: the SCENE / PATTERN / LENGTH key modes and step entry are unreachable (InputRouter
  forwards STEP / BAR to the shell). What still runs: `steps_.lamps()` (step-entry lamps, then overwritten by the
  slot lamps) and `patternHeld()`. Remove StepKeys; the BAR position lamps (UI-155) may want a tracker version.
- `KeyChords.h`: `kHeldPattern` bit (nothing sets it).
- `LampModel.cpp`: `sceneMode` / `patternMode` lamps (SCENE / PATTERN keys), `LampRules` track-length lamps.
- `Performer` (domain) calls used only by StepKeys: setStepTrigger, setPatternLength, setTrackLength, trackSteps,
  trackStepAt, stepTrig, lockedSteps, requestPattern, patternContent, sceneHasContent, clearTriggers, pendingScene…

## 3. Engine (P4c)
- `engine/seq`: Sequencer's step playback path (it plays the installed SongImage; the pattern steps branch is dead),
  `ScenePatternSwitcher`, `Arranger` + `ArrangementPlan`, `ChainPlayer` + `ChainPlan`, `PatternBuilder` /
  `PatternData`, `FxLocks` (step FX locks), `Retrigger` (check: may serve tracker retrig later — keep if M5 needs it),
  `PerfStage` (check what it still does for pads).
- MotionPlayer / motion lanes (wherever they live in the engine).
- `engine/scene/SceneImage` and the scene install path: the mixer / FX / track params still come per scene — decide
  with care (the tracker uses scene 0's track settings as the mixer). Keep what the mixer needs; drop step data.
- Bridge: `SwitchMsg` ops (Request, ArrangerStart), feed fields (scene, pattern, pendingScene, arrangerRow,
  arrangerRemaining, playStep / runStep if unused by the tracker).
- App FrameArea: the scene follow-up (`follow`, `selectSaved`, `requestedScene`) goes with the switcher.
- Engine tests: test_sequencer, scene switcher, arranger, chain, motion, step-lock tests.

## 4. Domain / model (P4d)
- domain: `StepEdits`, `SceneOps` (scene / pattern / steps / track clipboards; the live-take test uses
  swapScenes for an undo-history edit — give it another edit), `Arrangement`, Performer step calls (above),
  TrackerEdits' old step-pattern functions (B1-era: trackerSet* on model::Pattern steps), `TrackerEdits` phrase-on-
  track bits if unused.
- model: `Pattern.h` (steps, locks, track length), Scene patterns × 16, `Project.arrangement`, motion lanes, per-track
  sound fields in `Track.h` (sample / slices / envelope / plug-in / MIDI type) — tracks are mixer channels now.
  Tags are never reused: mark retired in `fields.def`, do not renumber. Old projects are not migrated (Developer).
- `Track.trackerInstrument` (tag 100, B2's per-track default) — unused since the pool.
- services: stock project import / export code was already out of scope (no stock SP-16 support) — check for leftovers.
- Snapshot goldens / fixtures that still build step data for screens that no longer read it.

## 5. Docs
- DESIGN-v2 §5 / §7 and STATUS: mark P4 done once the above is gone; drop the "old sequencer behind the mode switch"
  wording from CLAUDE.md "Decisions".
