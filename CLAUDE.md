# SP-16 tracker (freesp16 fork) — Claude CLI context

Committed on `main` via short-lived branches (pushed to `origin`, PUBLIC since 2026-12-09: no personal details in anything committed). Started as the handoff from the
OpenClaw coordinator, 2026-12-07; kept current so any new chat can pick up from here with "carry on".
Detailed design and progress live in the repo docs imported below (single source of truth).
Last updated: 2026-12-22 (1.0.0 = MIDI instruments + chord phrases RELEASED: main 2c5d76d6; handoff on docs/handoff-1.0.0), 0.9.0 = clean-up part 2 released, 0.8.0 = clean-up part 1 released, 0.8.0 = step-sequencer / stock-interop clean-up blocks 1-2 + RENDER renders the song, 0.7.1 = the NEW MANUAL (Starlight in site/, Pages via .github/workflows/pages.yml) + web MANUAL link; 0.7.0 released (WEB AUDIO, RESTART / BOOT MENU); 0.6.1 released (NETWORK AUDIO rows moved to UTILITY › AUDIO); 0.6.0 released (NETWORK AUDIO: MAIN + tracks as RTP streams to PipeWire; manual network-audio.md); 0.5.0 (TRACK WAVEFORMS + lane meters, PR from feat/track-scopes); 0.4.0 released (ARRANGER LOOP + JUMP); 0.3.0 released (phrases, logo); 0.2.2 released (classic tracker keyboard, all keys remappable, USB keyboard on the unit incl. driverless boot keyboards) after 0.2.1 (SHIFT + SELECT field by field, ROW DIRECTION) and 0.2.0 (TRACKER knob page 2 ROWS / LPB, ENTRY VEL, VEL + VOL columns, Wxx send automation, web display input with the panel + lamps; STATUS last entry); before it 0.1.8 (pattern colour picker + recent colours, pattern colours on LIVE's STEP lamps, ARRANGER list without "PAT", the TRACKER pattern toast fix) and 0.1.7 (web display rows / docs); before them 0.1.6 (network / SSH / web display first step / sp16-tracker binary / deck in repo / headphone fix), 0.1.5 fixes, 0.1.4 (LIVE / ARRANGEMENT, pattern names + colours).

@docs/tracker/STATUS.md
@docs/tracker/DESIGN-v2.md

## Project
- Goal: turn the Pioneer TORAIZ SP-16 into a tracker-first instrument on top of freesp16 (AGPL-3.0).
- Repo `~/git/sp16-tracker`; remotes: `origin` = public GitHub `adamcathersides/sp16-tracker` (manual on GitHub Pages: https://adamcathersides.github.io/sp16-tracker/, the Starlight site in `site/`, deployed by .github/workflows/pages.yml; Pages source = GitHub Actions), `upstream` = freesp16/freesp16 (fetch only: its push URL is disabled locally; local branch `upstream-main` tracks `upstream/main` to see what freesp16 adds — merge / cherry-pick into main on purpose).
- Branch `main` (origin, GitHub default): the tracker app. Development happens on short-lived branches (`feat/…`, `fix/…`, `docs/…`, `chore/…`) cut from main, merged into main (fast-forward or merge) after tests, then deleted (Developer, 2026-12-09).
- Tag `archive/tracker` (= `ea074b5a`): the old frozen `tracker` branch (tracker inside freesp16), deleted 2026-12-09.
- History (the old `tracker-first` branch, all now in main, branch deleted 2026-12-09): last code commit `43e8f857` (SLICE pads on TRACKER write C-4 + Sxx; before it 1340af15 Sxx test, a3410512 Sxx play-from-slice, b4a50523 ARRANGER, a8307e29 Developer's notes A: STOP / OFF silence, MUTE, insert / delete, track names; before it a14b55fc P4b surface; before that 5be5051f P4b views, 03c87827 P4b screens, 431cb184 BACK fix, 185a5179 P4a tracker-only, d1109466 P3c queueing, 5f1f2a46 CHANNEL menu, 2ff29d4f instrument LFO, e0e54e6c instrument FX1 / FX2, 535fdd00 LIVE SAMPLING into the slot, e4c325b6 INSTRUMENT MENU + OFF, 5c90d339 the tracker is HOME, 361812bd P3b JAM page, 379e67d0 SCENE = POOL key, da926788 P3a+ SLICE pads, 1ca4c13f P3a JAM pads, ec55f227 P2 POOL panel + lint fix, e8df6fac P1d, 213048ab P1c, b995f3fb P1a/P1b one pool, `0acf8ba5` (fix: PLAY silent after edits; before it 0adbc975 M3b–d plugin instruments; before it 5396b1ed M3a engine, 82f4fe69 LOAD INSTRUMENT, c104e020 footer, 5b87eda1 STEP/BAR slots). Working tree clean after the docs commit that follows it. `git stash` holds the dropped one-sample-per-track WIP (do not apply).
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
- Keep freesp16 engine/FX/mixer/CLAP/MIDI/UI; the step-sequencer song model is replaced by the tracker song (the old
  sequencer was removed: 0.8.0 + 0.9.0 clean-up, docs/tracker/CLEANUP.md).
- No stock SP-16 project import/export. Keep groovebox features (pads, mutes, strip, AFS, sampling).
- 16 tracks, ≤256 rows, 1 note column for now — keep it expandable.
- Plug-in synths are instruments. Phrases live on instruments (≤16 × ≤64 lines, key-tracked transpose).
- Live arrangement: STEP keys queue patterns, BAR = banks (M4).
- Classic tracker instruments (Developer, 2026-12-07): INS per note, empty INS repeats the track's last instrument. Keep groovebox play: pads live, live record, HOME/mixer/FX/strip/sampling.
- Fork tags ≥100 in `model/fields.def`; `LockSlot::Instrument` appended last.

## How to work
- Small tested commits on a new branch from main, push it to `origin`, merge into main when tested; check in with Developer often.
- Tools: `export PATH=~/src/.fs16-tools/bin:$PATH` (cmake/ninja). deck is IN THIS REPO (`deck/`, imported from freesp16/deck 8d3297f with git subtree, 2026-12-11; upstream archived — fix deck here; `~/git/deck` is no longer used). Frame helper `~/src/fs16-scripts/ppm2png.py`.
- Builds: sanitizer builds `-j2` max (~3.8 GB RAM); build + test helper used tonight: write a script that builds the
  app + test targets then runs each suite to its own log; run builds in the background (Developer 2026-12-08) and keep working meanwhile. SP-16 build: `scripts/unit-build.sh sp16-toolchain:v2-gcc13 -j4`.
- Outputs: desktop `deliverables/linux-gcc/sp16-tracker` (copy from `build/linux-gcc/src/app/sp16-tracker` after `ninja -C build/linux-gcc -j2 src/app/sp16-tracker`), SP-16 `deliverables/unit-armel/sp16-tracker` (unit-build.sh writes it; ends with glibc/ABI check lines).
- Tests: `ninja -C build/linux-gcc -j2 tests/tests_<suite>` (engine, app, domain, snapshot, surface, model …), run `ASAN_OPTIONS=detect_leaks=0 build/linux-gcc/tests/tests_<suite> ["[tag]"]` (snapshot from repo root or build dir). Run the full app + snapshot + engine suites before each commit, not only tagged cases. Before pushing to main: the
  FULL `ctest -j2` in build/linux-gcc (≈ 10 min; all 1900 tests incl. the gui suite, each case in its own process, LeakSanitizer ON —
  CI does exactly this; running suites with detect_leaks=0 hid leaks and the gui suite was never run until 2026-12-09).
- Lints: `python3 tools/lint/{check-deps,lint-specifics,rt-lint}.py`.
- Before merging to main ALSO build linux-release (`cmake --preset linux-release -DAPP_BUILD_TESTS=OFF`, then
  `ninja -C build/linux-release`): CI builds only Debug, and GCC -O3 -Werror warnings (format-truncation,
  null-dereference) failed the release build twice — 0.1.6's ArrangerScreen buffer, 0.1.8's rememberColour.
- CI (GitHub Actions, ci.yml) runs on pushes to main and on pull requests, incl. a Clang -Werror build: Clang flags
  unused constants in .cpp files that GCC does not (no clang locally) — remove dead constants when code goes.
- Releases (Developer, 2026-12-09: "the release handled by the pipeline"): EVERY push / merge to main is released by
  release.yml: version from `scripts/tracker-next-version.sh` (SP16_TRACKER_VERSION in CMakeLists.txt = the series'
  first version; then patch +1 per release; raise it on a branch to start a new series), full CI (ci.yml via
  workflow_call; skipped when a non-PR ci.yml run already passed on the same source tree, i.e. a green branch merged
  (fast-forward or GitHub's merge button) while up to date with main; ci.yml runs on other branches' pushes, and on PRs
  only from forks — a same-repo PR's jobs are skipped) IN PARALLEL with the two release builds
  (job unit: unit-armel in the toolchain container; job desktop: linux-release -DAPP_BUILD_TESTS=OFF + smoke boot;
  both with the version sed'ed in, passed on as artifacts — CI's own builds are debug / ASan / test builds, not
  shippable), then the release job packages both (desktop = sp16-tracker-<v>-linux-x86_64.tar.gz),
  `scripts/tracker-release-package.sh <version> <previous-tag>`, `gh release create v<version> --target`
  (no bot commits). Notes = CHANGELOG-TRACKER.md's `## [x.y.z]` section if any, else the commits since the last tag.
  So merging to main PUBLISHES a release: only merge tested work, and only with Developer's go-ahead.
  The app shows as `sp16-tracker` in the boot menu (app id io.github.adamcathersides.sp16tracker).

## Handoff discipline (Developer: "make sure it's always easy to hand off to a new chat")
- After every commit: update `docs/tracker/STATUS.md` (commit hash, what, tests, builds, gaps) and this file's branch line, "Last updated" and "Next step", then commit both and push. Never leave the next step implicit.
- Open questions waiting on Developer go under "Next step" so a new chat asks them.

## Do not
- Recreate the GitHub repo / run `gh repo create`, re-clone the repo, or rebuild the `sp16-toolchain:v2-gcc13` Docker image (it exists).
- Delete `build/*` (rebuild ≈25 min).
- Without Developer's explicit approval: push to `upstream`, open PRs, post anywhere external, or force-push. Commits use the GitHub noreply address (repo-local `git config user.email`; history was rewritten 2026-12-09 so every fork commit has it). Never commit the user's name, email or home paths: say "Developer", use `~/` paths.
- Use sudo except for installs Developer asked for.

## Next step
1.0.0 RELEASED (2026-12-22): MIDI instruments (DIN / USB-B / USB-A host ports, audio return through the slot's FX,
SEND EARLY + MEASURE, MONO / POLY) + chord phrases (1–4 columns). main = 2c5d76d6; STATUS last entries. This branch
(docs/handoff-1.0.0, NOT merged: a merge releases) holds these notes — merge it with the next real change.
FIRST: ask Developer before putting the OFFICIAL v1.0.0 SP-16 binary on the unit (it restarts the app; the unit runs the
pre-release a175039d build, same features). `gh release download v1.0.0 -p sp16-tracker`, backup/ first, ctl.sh start.
Developer's notes from trying it: "all the midi stuff seems to be working very well"; a flat waveform on the return's
track and dim pads once, not reproduced (no code path found; likely a solo / mute or a quiet input — ask if it recurs).
ASK Developer: SEND EARLY is on the MIDI page's knob page 2 (knob 3) — do they want it on page 1 or finer steps? CPU with
two returns on the unit? Does a USB-A synth (their TD-3) keep its name across a replug?
NEXT (Developer decided 2026-12-22: "yes cleanup anything that isn't used anymore"): its own branch — remove BPM/QUANTIZE's
SWING + QUANTIZE and the per-track sound types (THRU / MIDI / AS-1 / PLUGIN tracks, MidiTrack, track plug-ins; move the
instruments' sound parameters off model::Track first). KEEP MidiStage / MidiOutGen / ThruSource pieces the MIDI slots use.
Workflow ledgers (git-ignored): .superpowers/sdd/2026-12-22-midi-instruments-chord-phrases/.
0.9.0 RELEASED (2026-12-22, Developer: "merge it and release 0.9.0"): main fast-forwarded to ed852c6a (branch
chore/cleanup-2 = CLEANUP.md blocks 3–5 + the phrase fix 0a1b8a2e); release run 51050015479. Checks before the merge:
full ctest 1792 / 1792 (leaks on), linux-release, branch CI green, the fix VERIFIED on the unit by Developer.
v0.9.0 PUBLISHED and ON THE UNIT (the release binary = the unit's copy, md5 aad5c5fe…; STATUS). NEXT (Developer 2026-12-22): MIDI instruments (pool slot → external device, audio return on LINE IN, SEND EARLY + MEASURE, MONO / POLY) and chord phrases (1–4 note columns) — design being written, docs/superpowers/specs/. Merged branches to delete (local + origin) once released: chore/cleanup-2, docs/handoff-0.8.0, docs/handoff-0.7.1.
This branch (docs/handoff-0.9.0, NOT merged: a merge releases) holds these notes — merge it with the next real change.
docs/tracker/CLEANUP.md is the record of the clean-up (Done / Kept on purpose / Open).
CLEAN-UP DECIDED (Developer 2026-12-22: "yes cleanup anything that isn't used anymore"): remove BPM/QUANTIZE's SWING +
QUANTIZE (they do nothing) and the per-track sound types (THRU / MIDI / AS-1 / PLUGIN tracks, MidiTrack, track
plug-ins; move the instruments' sound parameters off model::Track first). Do it AFTER the 0.10.0 branches meet
(I1), on its own branch: it touches MidiStage / MidiOutGen / ThruSource, which the MIDI slots reuse — keep those.
RELEASE = 1.0.0 (Developer 2026-12-22: "lets make this version 1.0.0 - feels like a milestone"): I2 sets SP16_TRACKER_VERSION 1.0.0 + CHANGELOG [1.0.0], not 0.10.0.
0.10.0 work (= 1.0.0) IN PROGRESS: worktrees .claude/worktrees/midi (feat/midi-instrument) + chords (feat/chord-phrases); ledgers
in each worktree's .superpowers/sdd/2026-12-22-midi-instruments-chord-phrases/progress.md (resume from them).
Then the next-release idea below (verbose system monitoring), unless Developer brings something else.
Debug tip (found 2026-12-22): tests_app's hidden [.diag] cases play a saved bundle (SP16_DIAG_BUNDLE = a .sixteen,
SP16_DIAG_LIB = a folder whose Samples/ holds its samples by file name) and print MAIN per row, with and without the
GUI frame loop. The unit resumes from System/autosave/<name>.sixteen when there were unsaved changes — fetch THAT,
not Projects/, to reproduce what Developer hears. The stick is /media/usb1/sda1 now.
Earlier notes:
NEXT RELEASE IDEA (Developer, 2026-12-14): better system monitoring on the GUI, e.g. a VERBOSE setting for the
status readout. Today "DSP nn%" = only the audio callback's share of the period (StatusRow.h, Bootstrap.cpp
setDspLoadSource → audio->takeLoad(); incl. waiting on the fork-join helper; xruns beside it). Wanted: per-thread
CPU (GUI, audio + helper, network audio stream, web display / WebRTC), whole-unit CPU (4 cores), memory, xruns /
dropped packets — read /proc/self/task/*/stat + /proc/stat on the unit. Ask Developer where (status bar detail,
UTILITY › SYSTEM page, overlay) before building.
0.8.0 RELEASED (2026-12-14, main c66d2fb3 incl. the Clang fall-through fix in ProjectScreen's RENDER AUDIO row and
CI skipping the runner's Microsoft apt repo) and ON THE UNIT (md5 checked, restarted with ctl.sh; 0.7.1 in the
stick's backup/). Not yet tried by hand: RENDER AUDIO (SONG / PATTERN / TO POOL), TOUCH PANEL CALIBRATION, REC off.
This branch (docs/handoff-0.8.0, NOT merged: a merge releases) holds these notes — merge it with the next real change.
0.8.0 CLEAN-UP PART 1 pushed to main (2026-12-14; check the release run). Developer will continue the clean-up later
(out of tokens): docs/tracker/CLEANUP.md blocks 1 + 2 done; next = the small stragglers, then block 3 (engine), block
4 (domain / model), block 5 (docs) — STATUS last entry lists them. A new branch from main per block; a merge releases.
The 0.8.0 SP-16 build is NOT on the unit yet (ask Developer before copying it to the stick).
Older notes:
0.7.1 NEW MANUAL RELEASED (2026-12-13, main = 171e6407; release run 49150381795 + pages run 49150381826 green; the
manual is live). The unit runs v0.7.1 (md5 checked, restarted with ctl.sh; 0.7.0 in the stick's backup/).
This branch (docs/handoff-0.7.1, NOT merged: a merge releases) holds these notes + the home page's tab title fix
(site index.mdx: title Home, hero.title SP-16 Tracker; was "SP-16 Tracker | SP-16 Tracker"). Merge it with the
next real change.
The manual is site/ (Starlight). Edit pages in site/src/content/docs (rules: site/WRITING.md; map:
site/astro.config.mjs sidebar), preview `cd site && npm install && npm run dev`; after UI changes run
scripts/manual-shots.sh (screenshots + the annotated panel / screen SVGs). docs/ keeps only the developer notes.
ASK Developer: read through the guides on the unit and say what is unclear; check the AMP ENVELOPE SETTING wording
(bypass?) and the INSTRUMENT page's ENVELOPE knob page (flagged by the writers). Then the 0.7.0 questions below.
0.7.0 RELEASED (2026-12-13): WEB AUDIO (LISTEN on the web display page plays MAIN over WebRTC, picture synced;
docs/tracker/WEBRTC.md), the web page's own top bar, UTILITY › SYSTEM › RESTART / BOOT MENU
(app/BootMenuSession: /tmp/bootmenu/request).
ASK Developer: did UTILITY › SYSTEM › RESTART / BOOT MENU work on the unit (not tried in-app yet)? Browser audio on
other browsers / a phone? Ideas left: the web panel overflows a phone's width; sender CPU (≈ +17 % of a core while
listening: wake every 5 ms, bigger messages); the unit's mix clipped at 0 dBFS in recordings.
Delivering builds now needs no power cycle: copy to the stick, then `/tmp/bootmenu/ctl.sh start` over SSH (run it
detached: the restart drops the SSH session; see the auto-memory "Unit SSH access"). Never kill the app (its SSH goes).
MPL-2.0 (libdatachannel, libjuice) accepted by Developer ("whatever you think"); THIRD_PARTY.md lists it.
RELEASED 0.6.1 (2026-12-13): the NETWORK AUDIO rows moved to UTILITY › AUDIO (own section after OUTPUT CHANNEL MAP).
RELEASED 0.6.0 NETWORK AUDIO (branch feat/network-audio fast-forwarded into main, 2026-12-13; Developer: "lets get all
this released, document all the pipewire stuff"; STATUS last entries): plain RTP L24 44.1 kHz + SAP, MAIN (the master
before the MAIN OUT pot) or MAIN + TRACKS (5 streams), UTILITY › AUDIO › NETWORK AUDIO rows; manual chapter
docs/manual/network-audio.md (all the PipeWire set-up, latency, troubleshooting). Receiving = PipeWire module-rtp-sap,
create-stream media.class "Audio/Source", rtp.destination.ip "0.0.0.0" (needed by PipeWire 1.6: it connect()s a
unicast source.ip), sess.latency.msec 15–30. Verified from the unit to the laptop (PipeWire 1.0.5) and the studio PC
(1.6.2, Ubuntu Studio, forced quantum now 256, sess.latency 15). Unit CPU with MAIN + TRACKS: the stream thread ≈ 21 %
of a core. ASK Developer: does recording / monitoring on the studio PC work for them (clicks at 256 / 15 ms)? The
unit's mix peaked at 0 dBFS (clipping) in every recording. Next candidates: sendmmsg to cut the sender's CPU, a
measured latency, Mac / Windows receivers, real AES67 (48 kHz resampler + software PTP).
Unit clock facts (no 48 kHz without hardware, no hardware PTP) are in STATUS.
0.5.0 TRACK WAVEFORMS (branch feat/track-scopes, merged with Developer's go-ahead "lets release it", 2026-12-12):
per-track waveform lane under TRACKER's headers + optional lane meters (STATUS last entry). Tried on the unit by
Developer before the merge. Ask Developer: does the GUI stay responsive with LARGE + METER (CPU unmeasured)?
Builds go to the stick over SSH (backup/ first) — see the auto-memory note, never in the repo.
The handoff branch docs/handoff-0.4.0 went in with this release (feat/track-scopes was cut from it).
RELEASED 0.4.0 (PR #14, 2026-12-12): ARRANGER LOOP (rail LOOP; SHIFT + LOOP stretches; LOOP inside = off; bracket +
context-bar tag; saved, TrackerSong.loopStart / loopEnd) and JUMP (SHIFT + SELECT push / SHIFT + row tap: playing =
next row; stopped = the START point, which stays until changed — Developer). NAME moved to the info panel.
RELEASED 0.3.0 (PR #13): phrases (Zxx, TRACKER phrase audition, PHRASE = TRACKER's controls, more than one phrase:
PHRASE knob past the last = NEW / SHIFT + PHRASE rail), the logo (splash, ABOUT, boot icon, web, README, manual).
This branch (docs/handoff-0.4.0, NOT merged: a merge releases): these notes. Merge it with the next real change.
FIRST ask Developer how 0.4.0 feels on the unit (its SP-16 build 218f1434 is on the stick; 0.3.0 in backup/): LOOP,
JUMP, START, NAME's new place; phrases (new phrases, Zxx, audition) and the logo / splash.
Open, small: site/src/assets/shots/arranger.png still shows NAME on the rail — re-run scripts/manual-shots.sh (renders all
shots; needs the linux-gcc snapshot build). The ARRANGER rail is touch-only now (SHIFT + push = JUMP) — OK for
Developer? The splash shows after loading, not during (earlier = renderer before the project loads) — ask. 0.4.0 was
released on CI only (Developer: no local full ctest this time). Agent worktrees in .claude/worktrees/ (logo, arranger)
are merged: remove them with `git worktree remove` when Developer agrees; their branches feat/logo,
feat/arranger-loop, feat/arranger-0.4.0, feat/phrases-arranger-loop are merged (delete local + origin).
Parallel work tip (2026-12-12): agents in worktrees build with -j1 each while the main session uses -j2 (≈3.8 GB).
Ask Developer how 0.2.x feels on the unit: VOL fades, Wxx, ENTRY VEL, the knob page tab,
web input (CPU, latency), ROW DIRECTION. Open: ENTRY VEL for LIVE's pads? Wxx vs the mixer's SEND knob (pattern wins)
OK? A second FX column? More commands (FX knobs, XY)?
RELEASED 0.1.8 (2026-12-12, after a release-build fix PR #9): pattern COLOUR picker (ARRANGER's COLOUR button → PATTERN COLOUR:
any colour + RECENT row), colours on LIVE's STEP lamps (idle patterns only), ARRANGER list shows "03" not "PAT 03",
fix: TRACKER's SHIFT + VIEW toast named the next pattern. Old 0.1.4–0.1.7 pattern colours load as none (tag 4 retired).
0.1.7 released before it (web display rows + docs).
Ask Developer first: how the picker, RECENT row and coloured STEP lamps feel on the unit (do the LED colours match
well enough? pale / dark picks are shown at full hue on the LEDs); the toast fix on the unit.
Then (ask Developer): try the headphone fix on the unit (log over SSH: <data>/logs); measure the web display's CPU on
the unit; web display step 2 (glyph atlas in the browser, input); STATIC / OFF network modes on the unit.
The SP-16 on the LAN: ssh root@<its DHCP address> with the manual's old-algorithm options and Developer's RSA key (ask
Developer which); the stick has sp16-tracker.conf web_port=8080, log_file=1 (web_port forces the web display on).
Developer's tracker notes (2026-12-08 evening; STATUS "Developer's tracker notes", DESIGN-v2 §2c). Done in a8307e29: STOP and
song OFF silence one-shot samples, MUTE key mutes tracks (tap / held + pads), SHIFT + SELECT push = OFF or clear,
SHIFT + NOTE = insert / delete cell, track names in headers + header tap → CHANNEL menu (FX1 / FX2, rename), no BACK
on the tracker, stale selected slot fixed.
ARRANGER DONE: context bar POS · PAT · ROW + menu button, FOLLOW follows the song; 2026-12-11: pattern NAME (rail) + COLOUR
(knob 6), MODE ARRANGEMENT ↔ LIVE (JAM renamed LIVE; also the LIVE page's chip / SELECT push; start-up = ARRANGEMENT);
TRACKER SELECT push = OFF / clear, SHIFT + push = NOTE ↔ VEL. Ask Developer to try these on the unit.
Sxx play-from-slice done (SHIFT + VEL, or SLICE pads on TRACKER write C-4 + Sxx; ask Developer to try it on the unit).
USER MANUAL done in aaae417e (docs/index.md, docs/manual/, screenshots via scripts/manual-shots.sh; STATUS last entry). The repo is public and the
manual is live on GitHub Pages (see Project). Keep the manual current when the UI changes
(re-run scripts/manual-shots.sh). No other products' names in the docs or code. Next (ask Developer): ARRANGER loop-a-range, pattern matrix; PHRASE's SHIFT + push clear → plain push too?; or other notes they bring.
Later (Developer): shell over the LINK port / desktop-tracker-on-unit investigation (STATUS, last entry).
Waiting on Developer: the SP-16 has NO undo (keyboard-only on desktop) — add a panel undo / redo (which keys)?
Waiting on Developer: an ARRANGER COPY / PASTE pair for whole patterns (offered 2026-12-09)? 
Waiting on Developer: note 3 (INS column shows the track?) not reproduced — ask them to re-check on the a8307e29 build.
Deferred: P4 dead-code clean-up (docs/tracker/CLEANUP.md) — only when Developer asks.
