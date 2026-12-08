# SP-16 tracker (freesp16 fork) — Claude CLI context

Committed on `tracker-first` (pushed to the private `origin`; keep it out of anything made public). Started as the handoff from the
OpenClaw coordinator, 2026-12-07; kept current so any new chat can pick up from here with "carry on".
Detailed design and progress live in the repo docs imported below (single source of truth).
Last updated: 2026-12-08 07:5x, after `bca7fa8b` (SCENE key = POOL); desktop 07:52.

@docs/tracker/STATUS.md
@docs/tracker/DESIGN-v2.md

## Project
- Goal: turn the Pioneer TORAIZ SP-16 into a tracker-first instrument (Renoise/M8 style) on top of freesp16 (AGPL-3.0).
- Repo `~/git/sp16-tracker`; remotes: `origin` = private GitHub `adamcathersides/sp16-tracker`, `upstream` = freesp16/freesp16.
- Branch `tracker` (frozen): tracker inside freesp16 (tracker screen, EDIT/FOLLOW, live record, block ops, instrument pool, phrases). Last commit `05fee965`.
- Branch `tracker-first` (active): last code commit `bca7fa8b` (SCENE = POOL key; before it 3bf9ad4c P3a+ SLICE pads, 0a61160f P3a JAM pads, 198fd75a P2 POOL panel + lint fix, 4ab2541a P1d, acfeaee2 P1c, 6ff94a71 P1a/P1b one pool, `eb8a67b4` (fix: PLAY silent after edits; before it 56548301 M3b–d plugin instruments; before it feaa4467 M3a engine, 74af6559 LOAD INSTRUMENT, 768d4110 footer, 2d55b1f6 STEP/BAR slots). Working tree clean after the docs commit that follows it. `git stash` holds the dropped one-sample-per-track WIP (do not apply).
  - M1.1 `model/TrackerSong.h` (sparse patterns ≤256 rows, order, track columns, lpb/speed; limits in `model::trk`), saved as `Project.song` (tag 101); `domain/TrackerSong.{h,cpp}`.
  - M1.2 `engine/seq/TrackerPlayer.h` + `seq/SongBuilder.cpp` (order list, any instrument on any track, OFF/CUT, volume, delay, phrases, loop).
  - M1.3 tracker mode: Sequencer plays installed SongImage (`InstallKind::Song`); settings `tracker.mode` (default 1), `tracker.pattern`; app frame hook resends song on edit (`app/views/track/Tracker.cpp`).
  - M1.4 PATTERN screen edits song (256 rows, cell INS/VOL/delay, OFF/CUT, engine playhead via `UiFeed.trackerRow`; SHIFT+VIEW knob = pattern; SHIFT+STEP 12 = song/step toggle).
  - App starts on tracker; HOME toggles tracker ↔ freesp16 HOME; BACK → HOME.
  - M2.1 instrument playback: `TrackerInstrument` start/loopStart/length/loop/reverse/transpose/fine/volume → `engine::seq::poolSettings` → `voice::PoolSettings` (InstallKind::PoolSettings, sent by `app/SampleHost::syncInstruments`) → `SampleInstrument::push`. UI `gui/screens/tracker/InstrumentScreen.cpp` (knobs START/END/LOOP/PITCH, rail REVERSE), command `trk.insParam`.
  - M2.2 instrument envelope/volume: `SampleInstrument::instrumentEnvelope` adds env VELOCITY/ATTACK/HOLD/RELEASE locks per pool note; INSTRUMENT rail ENVELOPE → `host_->bindStrip(&kEnvStrip)` second knob page.
  - M2.3 slices: `TrackerInstrument.slices` → `PoolSettings.slices`; note semitone n → slice n (SampleInstrument::push). INSTRUMENT rail 4 = KNOBS option cycling 3 strips.
  - Classic tracker instruments: empty INS → track's last instrument, resolved in `engine/seq/SongBuilder.cpp`.
  - Song BLOCK ops: `domain::trk::{block,copy,clearBlock,paste}` (`domain/TrackerSong.h`), app `songClip`.
  - Pads play the current instrument: `LiveNote.instrument` → INSTRUMENT lock in `NoteRouter::pushLive` (ring `liveLocks_`); `trk.audition` b = note | (instrument+2)<<8 (TRACKER, PHRASE screens).
- Verified by tests only (not by ear, not on hardware): engine 419 (2 skipped), domain 102, app 153 (1 skipped), surface 33, model 13, services 143 all pass, snapshot 145 (2 expected fails: sampling_edit upstream, track_sequence fork), lints ok.

## Decisions
- Keep freesp16 engine/FX/mixer/CLAP/MIDI/UI; replace the step-sequencer song model. Old sequencer stays behind the mode switch until M5.
- No stock SP-16 project import/export. Keep groovebox features (pads, mutes, strip, AFS, sampling).
- 16 tracks, ≤256 rows, 1 note column for now — keep it expandable.
- Plug-in synths are instruments (Renoise style). Phrases live on instruments (≤16 × ≤64 lines, key-tracked transpose).
- Live arrangement: STEP keys queue patterns, BAR = banks (M4).
- Classic tracker instruments (Developer, 2026-12-07): INS per note, empty INS repeats the track's last instrument. Keep groovebox play: pads live, live record, HOME/mixer/FX/strip/sampling.
- Fork tags ≥100 in `model/fields.def`; `LockSlot::Instrument` appended last.

## How to work
- Small tested commits on `tracker-first`, push each to `origin`; check in with Developer often.
- Tools: `export PATH=~/src/.fs16-tools/bin:$PATH` (cmake/ninja). Deck checkout `~/git/deck` @ 8d3297f. Frame helper `~/src/fs16-scripts/ppm2png.py`.
- Builds: sanitizer builds `-j2` max (~3.8 GB RAM); build + test helper used tonight: write a script that builds the
  app + test targets then runs each suite to its own log; run builds in the background (Developer 2026-12-08) and keep working meanwhile. SP-16 build: `scripts/unit-build.sh sp16-toolchain:v2-gcc13 -j4`.
- Outputs: desktop `deliverables/linux-gcc/freesp16` (copy from `build/linux-gcc/src/app/freesp16` after `ninja -C build/linux-gcc -j2 src/app/freesp16`), SP-16 `deliverables/unit-armel/freesp16` (unit-build.sh writes it; ends with glibc/ABI check lines).
- Tests: `ninja -C build/linux-gcc -j2 tests/tests_<suite>` (engine, app, domain, snapshot, surface, model …), run `ASAN_OPTIONS=detect_leaks=0 build/linux-gcc/tests/tests_<suite> ["[tag]"]` (snapshot from repo root or build dir). Run the full app + snapshot + engine suites before each commit, not only tagged cases.
- Lints: `python3 tools/lint/{check-deps,lint-specifics,rt-lint}.py`.

## Handoff discipline (Developer: "make sure it's always easy to hand off to a new chat")
- After every commit: update `docs/tracker/STATUS.md` (commit hash, what, tests, builds, gaps) and this file's branch line, "Last updated" and "Next step", then commit both and push. Never leave the next step implicit.
- Open questions waiting on Developer go under "Next step" so a new chat asks them.

## Do not
- Recreate the GitHub repo / run `gh repo create`, re-clone deck or the repo, or rebuild the `sp16-toolchain:v2-gcc13` Docker image (it exists).
- Delete `build/*` (rebuild ≈25 min).
- Without Developer's explicit approval: make the repo public, push to `upstream`, open PRs, or post anywhere external. Commits use his personal email — switch to a noreply address before any public push.
- Use sudo except for installs Developer asked for.

## Next step
Developer 2026-12-08 (DESIGN-v2 §2a): ONE POOL. The pool is the single source of truth for sounds; tracks are mixer
channels; the old groovebox sequencer goes; JAM page (KIT + KEYS pads; STEP keys queue patterns there); instrument FX
chains (≤ 2) automatable from fx columns; keep freesp16 sample manipulation / slicing and the XY FX pad. PLAY confirmed
working. Plan in DESIGN-v2 §7 "Re-planned": P1 one pool → P2 POOL panel → P3 JAM → P4 remove old sequencer →
P5 instrument FX → P6 effect commands.
1. P1a/P1b DONE (6ff94a71): instruments hold freesp16's sound; PLAYBACK / AMP ENV / SET SLICE edit the selected
   instrument in tracker mode. Ask Developer to try them (desktop 01:01; SP-16 build after it).
2. P1c DONE (acfeaee2): BROWSE into the selected slot, a slot always current (01), FROM TRACK gone.
3. P1d DONE (4ab2541a): SAMPLING takes into the selected slot (LIVE SAMPLING still per track — gap).
4. P2 DONE (198fd75a): POOL panel from the context bar's INSTRUMENT chip (shots/pool-panel.png).
5. Ask Developer to try P1 + P2 (desktop; SP-16): INSTRUMENT › PLAYBACK / AMP ENV / SET SLICE, SLICED notes, BROWSE /
   SAMPLING into the slot, the POOL chip + panel, SCENE = POOL key (bca7fa8b; Developer asked for a key 2026-12-08).
6. P3a DONE (0a61160f, 3bf9ad4c): HOME's pads in tracker mode — KIT (pad n → kit[n], default slot n, on track n),
   KEYS (SCALE mode: the selected instrument), SLICE mode (the selected instrument's slices from its AREA).
7. P3b (next, layout approved by Developer 2026-12-08): JAM page "track.jam" — HOME in tracker mode toggles TRACKER ↔
   JAM; 4×4 tiles as the pads (pad 1 bottom-left) with kit instrument, track colour, hit flash; header KIT / KEYS /
   SLICES from the pad mode; hold a pad + STEP assigns the slot of the BAR page (domain edit of TrackerSong::kit);
   plain STEP selects the instrument until P3c makes it queue patterns.
8. P3c: pattern queueing on the STEP keys on JAM (old §6, M4).
- Open (ask Developer when reached): JAM replaces HOME on the HOME key (assumed yes); LFO stays a track modulator (assumed).
- Known gaps: PHRASE pads play the instrument's sample, not its phrase; see STATUS M3b–d gaps.
