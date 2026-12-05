# Changelog

All notable changes to freesp16, newest first. The release notes and the files of each version are on the
[releases page](https://github.com/freesp16/freesp16/releases). Releases are built from the `v<version>` tags.

## [0.5.0] - 2026-12-05

USB OUT for tracks, five new effects, the DJS-1000's PHONES, LINE IN and DJ section, saves that no longer freeze
the unit, and a round of SP-16 hardening. Projects saved by 0.5.0 open in 0.4.1, which plays a track set to USB OUT on
its OUT ASSIGN.

### Added
- **USB OUT** (MIXER › OUTPUT SETTING › OUTPUT): a track plays either on its internal OUT ASSIGN or on channels of the
  USB audio interface — a pair (USB 1-2 … 7-8) or one channel (USB 1 … 8). A track on USB OUT leaves the main mix, and
  its channels on the interface carry it instead of the outputs' copy. Without a running interface with those
  channels, the track plays on its OUT ASSIGN; the OUTPUT button and the strip's badge show ⚠ in the warning colour.
- **Five effects** of freesp16's own, on every slot: LIMITER (look-ahead brickwall), STEREO IMAGER (width, space, mono
  bass, air), TRANSIENT SHAPER, FREQ SHIFTER (with feedback, spread and ring mode) and RESONATOR (tuned strings in
  eight chords). XY FX gains FREQ SHIFTER and RESONATOR. A .sp16 export writes them as Off.
- **The DJS-1000** (Jérémi Panneton's port): PHONES and LINE IN play, and its DJ section works — TEMPO, TEMPO RANGE
  and RESET move the running tempo, SYNC follows an external clock for the session, MASTER switches MIDI OUT CLOCK,
  FX / FX ON / FX LEVEL run the MASTER FX, LIVE SAMPLING opens it.
- **SAVE TO USB** saves the project into `freesp16-projects` on a stick, in the background; OPEN lists those projects
  with the stick's badge. With several sticks, a SAVE TO list asks which.
- **Plug-in tracks:** a step's PITCH lock transposes the note the plug-in hears.
- At 80 °C a message says the unit runs warm (once, until it is back below 75 °C).

### Changed
- **SAVE and SAVE AS run in the background:** the screen, the panel and the POWER key keep working while a project is
  written to a slow stick.
- **Plug-in states** live in a session store, and a save writes only the states the project uses: a project edited
  for long no longer carries thousands of old states (1541 of them froze the SP-16 for 40 s on SAVE).
- **The SP-16 runs leaner:** a fourth core renders part of the tracks, effects that only process silence sleep, and
  effects are created as used. Outputs get TPDF dither (never on digital silence; `dither=0` turns it off).
- The touch screen ignores lone spikes and sub-2-pixel jitter; a light glide on the touch strip no longer flickers off.
- HP CUTOFF glides to a new value instead of stepping.
- The touch strip starts without a 2 s pause, and inputs fade over a gap instead of clicking.
- Long message lines wrap inside the popup.

### Fixed
- **POWER with a read-only or full stick:** instead of staying on with a toast, a message offers CANCEL or SWITCH OFF.
- SELECT FX under the MASTER tab filled the SEND FX slot.
- A plug-in note ended on the wrong key after a PITCH lock or SEQ TRANSPOSE, and kept hanging.
- A failed folder sync on a dying stick now fails the save (the backup stays) instead of reporting success.
- USB STOP no longer offers to unmount the boot menu's stick, which holds the app's data.
- Sample files of 2 GB and more open on the unit.
- SAVE TO USB always said "No external location is available".

## [0.4.1] - 2026-12-03

The first published release of the 0.4.0 changes (XFADER, XY FX, mute latch, TRACK LENGTH, track names, peak
readouts, BROWSE folders and DELETE), with the effect option lists fixed.

### Fixed
- **2 BAND EQ:** both band TYPE selectors open their list again (HPF, LPF, PEAK, HI-SHELF, LO-SHELF), in FX1, FX2,
  SEND and MASTER, by touch or with the selector.

### Changed
- **The Ducker's SOURCE** lists the 16 tracks by name, with their pad colours, the current source focused. BACK
  cancels; a choice can be undone.
- **Long lists page by touch:** tap the upper or lower half of a list's scrollbar to move a page up or down, so every
  row of a list longer than the screen can be reached.

## [0.4.0] - 2026-12-03

Tagged but not published: its changes ship in 0.4.1.

Performance tools: a crossfader between two groups of tracks, a KP3-style XY effect pad, mutes that land on the
pattern end, and tracks with lengths of their own. Projects saved by 0.4.0 open in 0.3.0, which plays every track at
the pattern's length and ignores the crossfader groups (it keeps them when it saves).

### Added
- **XFADER** (MIXER › XFADER): a DJ-style crossfader between two groups of tracks. Both groups play all the time; the
  fader sets how much of each you hear, each side at full level up to the middle. The groups are per pattern (tracks
  9–16 in B by default; tap a track's chip to move it). Each group has a high-pass with resonance (HP A / HP B,
  RES A / RES B). AUTO moves the fader to the other side over 1, 2, 4 or 8 pattern lengths, and a hand on the fader
  stops it. XFADER OFF leaves every track untouched, and so does a project until you first use the crossfader.
- **XY FX** (the new XY FX button between MIXER and ARRANGER): a touch pad that plays an effect on the master while
  your finger is on it, moving two of its knobs. RELEASE lets it ring out (10 ms to 4 s), HOLD keeps it on. Effects:
  FILTER, DELAY, REVERB, FLANGER, PHASER, LO-FI, DISTORTION, CHORUS, VINTAGE PITCH, the pairs FILTER / REVERB and
  FILTER / DELAY, a LOOPER that loops the master from the nearest beat (length, direction, tape-style speed, REVERSE),
  and the transition effects NOISE SWEEP, SYNTH SWEEP, BEAT REPEAT, GATE, TAPE STOP, ECHO OUT, SPIRAL and PING-PONG.
  X PARAM / Y PARAM choose which knobs the pad moves; DRY / WET sets the mix.
- **The touch strip can play XFADER or XY FX** from any screen (their STRIP buttons). With both on, XFADER has the
  strip and XY FX waits for it; with neither, the strip plays the ribbon as before.
- **STRIP in the status row:** while XFADER or XY FX has the touch strip, the status row shows STRIP and its name
  (filled: it has the strip; outlined: switched on, waiting). The STRIP buttons and these chips share a colour of their
  own, so a strip taken on another screen stays visible.
- **Mute latch:** hold MUTE, hold TRACK, tap pads, let go. While the sequencer plays, the picked tracks mute (or
  unmute) together at the end of the pattern, whatever its length; stopped, at once. The status row shows MUTE LATCH
  during the gesture and MUTES ARMED until the change. Picking nothing disarms; STOP cancels.
- **TRACK LENGTH:** each track of a pattern can have its own length, 1 to 64 steps, for polyrhythms (a 5-step hi-hat
  against a 4/4 kick). Set it with SEQUENCE's new LENGTH button, in length mode (SHIFT + PATTERN) with a pad held, or
  with knob 1 on TRACK MENU's SEQUENCE card. The pattern stays the master clock; steps past a track's length are kept.
- **Track names:** name a track (up to 16 characters) in TRACK MENU with the pencil on its name row. HOME and TRACK
  MENU show the name instead of the sample's file name, and it stays when the sample changes. Empty = the sample's
  name again.
- **Peak readouts:** every channel strip in MIXER and OUTPUT SETTING, and the SEND / HP / MASTER meters, show the
  held peak in dB (held 2 s, then falling). They turn the warning colour above −3 dB and red at 0 dBFS.
- **BROWSE › DELETE:** deletes the focused sample file, after a confirmation that says how many tracks of the project
  use it. The file and its stock `.dat` file go for good. Files only, and never in read-only locations such as the
  factory samples.

### Changed
- **BROWSE › BACK goes up a folder** instead of leaving: it closes the folder you are in and focuses it, or brings a
  search back to the folder tree. It leaves BROWSE once every folder is closed.
- **BROWSE remembers where you were:** coming back from another screen or track reopens the same folders, read again
  from the disk, with the focus on the same file. The first visit and ASSIGNED SAMPLE still open down to the track's
  sample.

### Fixed
- **The PLUGIN page no longer turns to NO PLUGIN** when you hit the pad of another track: the pad plays, and the page
  stays on the instrument. Another PLUGIN track's pad still switches to that instrument.
- **REPEAT on the grid:** with the transport running and the strip in REPEAT, a pad press heard just after a grid line
  played at once, off the grid. Its first note is now always the next grid line.
- **TRACK SETTING swaps tracks again:** the two tracks swap with their settings, sample, motion and steps in every
  pattern, as one undo step. The picked track shows SWAP FROM and the selected one SWAP TO.
- **The Ducker's SOURCE** (and any effect option shown as a list) can be changed again; the list did not open.
- **Pro DJ Link:** a player's keep-alive messages no longer reset the received beat grid.

## [0.3.0] - 2026-12-03

Audio starts cleanly every time, and freesp16 now runs on [deck](https://github.com/freesp16/deck), the hardware
and OS layer it shares with other apps for the SP-16.

### Fixed
- **Audio at start-up:** about one start in three began with a burst of audio dropouts lasting up to 10 seconds, and
  sometimes outputs 1/2 (MAIN) stayed silent although the meters moved. The streams now start only once the first
  sound is ready, and after a dropout they are opened again instead of restarted, so one dropout no longer turns into
  hundreds. Tested on the unit: 20 clean starts out of 20, with sound on MAIN every time.
- The audio thread no longer keeps one CPU core busy all the time while it waits for the outputs.

### Changed
- The hardware, board and OS code (audio devices, panel, display, MIDI ports, boot menu hand-off) moved into deck,
  built from a pinned deck commit. Nothing changes for projects, settings or the stick layout.
- Building: the unit build needs a deck checkout next to this one (`../deck`, or `DECK_DIR`); the toolchain image is
  built from deck's `toolchains/sp16/Dockerfile`. `APP_PLATFORM=imx6` is now `APP_PLATFORM=sp16`.

## [0.2.4] - 2026-12-02

The analog filter works again on the unit: ACTIVE filters the master, at the same level as with ACTIVE off.

### Fixed
- **Analog filter:** ACTIVE did nothing on the unit since 0.2.2; only DRIVE changed the sound. MASTER goes round the
  filter's send/return loop again, as in 0.2.1, with the filter select line held where the stock factory test keeps
  it. The return comes back phase-inverted from the board and is turned back.
- **Analog filter level:** with ACTIVE on, the master came out about 6 dB quieter, because the send's 6 dB pad and
  the MAIN output's pad both applied. The return now gets the send's pad back, so the MAIN pad applies once on either
  path. Two new unit settings trim the loop if the board loses or adds level: `filter_send_gain` (0 to 1, default
  0.5) and `filter_return_gain` (0 to 8, default 1 / send gain), in `freesp16.conf` or as `FREESP16_FILTER_*`
  variables.

## [0.2.3] - 2026-11-30

CLAP plug-ins on the unit: instruments on PLUGIN tracks and effects in the FX slots, with presets for both and for the
built-in effects. Open projects that use plug-ins in 0.2.3 or later only: older versions don't know PLUGIN tracks or
plug-in effects.

### Added
- **CLAP plug-ins.** Put `.clap` files built for the unit in `Plugins/` at the root of the stick. The folder is
  shared with every app on the stick that hosts plug-ins. freesp16 follows the
  [sp16plugins](https://github.com/hdslave/sp16plugins) standard (SPEC 0.2).
- **PLUGIN tracks:** choose PLUGIN in TRACK TYPE, then the instrument in the TRACK MENU's SELECT PLUGIN. Its page
  shows the plug-in's own screen, or six of its parameters on the encoders when it has none. The pads, the sequencer
  and MIDI play it, and HOME shows its VOLUME, PAN and TRANSPOSE.
- **Plug-in effects** in FX1, FX2, SEND and MASTER (SELECT EFFECT PLUGIN). The effect page's EDITOR shows the
  plug-in's screen at its own aspect ratio.
- **Plug-in presets:** SAVE PRESET, your presets, the plug-in's bundled presets, or INIT. Your presets go to
  `Presets/Plugins/` at the root of the stick, where every app on the stick finds them.
- **Presets for the built-in effects:** a few factory presets per effect, INIT, and your own, saved in `Presets/FX/`.
  The PRESET card in the context bar names the current preset, adds a `*` once you change it, steps through the list
  with ‹ › and opens the PRESETS browser. LOAD PRESET, INIT and SAVE PRESET can be undone.
- **Plug-in sounds are saved with the project,** and SAVE AS takes them along. RENDER AUDIO renders plug-in tracks
  and effects as you hear them.

### Changed
- **STOP** fades looping samples out on the first press and lets one-shot envelopes and effect tails ring out. A
  second STOP silences everything: voices, auditions, repeats and plug-in tails.
- **DSP USAGE replaces CPU USAGE** (UTILITY › DISPLAY), which showed nothing in the status row. "DSP 37%" is the time
  the audio engine needs against the real time, averaged over a second. It turns the warning colour from 80 %, or
  when the audio dropped out (an xrun) in that second.

## [0.2.2] - 2026-11-30

Projects saved by 0.2.2 open read-only in 0.2.1 and older, because SWING is now stored on its new scale.

### Changed
- **Louder like the stock unit, no more.** The amp envelope's VELOCITY follows the stock law: 127 is unity, lower
  values only attenuate. 0.2.1 used the fader law, so the default 127 added 6 dB to every hit. A default project now
  keeps the stock 6 dB of headroom, and two loud tracks no longer clip the main output.
- **SWING runs from 0 to 75 %**, one per detent, as on the stock BPM/QUANTIZE screen. It was 0–50 in steps of 2.
  The value is the delay of the odd steps in % of a step, so 50 sounds as before. Projects from older versions open
  with their swing converted; stock projects keep swings above 50.
- **Step keys enter a trigger on the press**, so a step set while the sequencer plays sounds in the same pass. A set
  step is still cleared on the release, unless you held it and turned a knob to lock it. SEQUENCE's TRIGGER TYPE
  (FULL, HALF, PARAM) now sets what the step keys enter, on every screen; it did nothing before. Holding an empty step
  and turning a knob now sets a trigger too: choose PARAM for a step that carries only locks.
- **Bigger text in the browsers, lists and menus:** body text is 20 px instead of 17 (12.5 px on the unit's panel).
  The rows keep their height, so every list shows as many rows as before.

### Fixed
- **Analog filter:** ACTIVE switches the filter in and out again. The filter select line was inverted, so the filter
  sat in the MAIN output while ACTIVE was off, which dulled the master, and dropped out when ACTIVE was turned on. In
  MASTER mode, the unit now uses the board's own filter after the MAIN output, as the stock software does, instead of
  the send/return loop. The send to the filter has the stock 6 dB pad back, so DRIVE no longer overdrives at every
  setting.
- **Scene BPM:** choosing any pattern of a scene that has a BPM sets the tempo to it, as the 1.6 addendum describes.
  The tempo shows in BPM/QUANTIZE and is saved with the project. Before, it changed only on a scene change and a knob
  turn threw it away.
- **Pads that looked stuck after changing MUTE LED BRIGHTNESS:** at FAINT, a muted pad lit like a pad that another
  track's solo silences. With a solo on (MUTE held + a pad), muting or unmuting the other pads then changed neither
  their light nor their sound. Under a solo, a muted pad is now dark at every setting.

## [0.2.1] - 2026-11-29

Needs [boot menu 1.3.0](https://github.com/freesp16/bootmenu/releases/tag/v1.3.0) or later for the POWER key and
AUTO STANDBY.

### Added
- **TAPE delay:** a new MODE option, DIGITAL or TAPE, on every delay slot (the Insert Delay and the SEND / MASTER
  Delay). With TAPE, a TIME change glides the read head to the new time, so the echo bends in pitch, and every repeat
  gets darker. It is kept in the slot's memory and saved with the project.
- **MUTE LED BRIGHTNESS** in UTILITY › PADS & STRIP: how bright a muted pad stays, from OFF (the default) through
  FAINT, LOW and MEDIUM to HIGH, in its track colour.

### Changed
- **POWER and AUTO STANDBY save first, and only then switch the unit off.** freesp16 writes the project, the
  preferences and the resume state and checks each write. The boot menu then unmounts the stick before it cuts the
  power. If a write fails, the project stays open and unsaved, the screen says why and the unit stays on. With a boot
  menu older than 1.3.0, POWER shows "Update Boot menu to enable safe power-off" and the unit stays on.
- **DIGITAL delay:** turning TIME crossfades to the new time over 16 ms instead of fading the echo out and back in, so
  a live TIME sweep no longer goes quiet.
- **Pads:** every track's pad lights, empty or not, and a muted track's pad is off in every pad mode, soloed or not. A
  pad that a solo elsewhere silences keeps a faint light, so a solo reads differently from a mute. The pads now flash
  as the sequencer plays them: the track's pad in PLAY / TRACK / MUTE, the pad of the step's note in SCALE and of its
  slice in SLICE.
- **TRACK pad mode** plays the pad's track as PLAY does, so a fill across several tracks with the strip's REPEAT works
  there too.
- **TRACKS** goes to HOME from every screen. On HOME it still opens TRACK SETTING.
- **HOME on a MIDI or AS-1 track** shows the MIDI NOTE row (NOTE, VELOCITY, LENGTH, NOTE2–4; the AS-1 plays one note,
  so it shows the first three). MOTION no longer lists NOTE2–4 lanes on AS-1 tracks.
- **Step and BAR keys:** the bar the step keys show is the same on every screen. SCENE, PATTERN and length modes take
  the step and BAR keys on SEQUENCE too. The BAR keys show the length and the playing bar in every key mode. In step
  entry, a step with locks breathes in the track colour and locks without a trigger show dim white.
- **SET SCALE AREA** moves one degree at a time, from −24 to +12, as the stock software stores it, instead of pages
  of 16. SET SCALE draws the whole map of 52 degrees with the 16 pads outlined; touch or drag it to move AREA. An AREA
  saved by 0.2.0 opens as no area.
- **Amp envelope:** ATTACK, HOLD and RELEASE follow the stock software's time table (HOLD 18 is 112.5 ms, ATTACK 127 is
  8 s). With sync on they count 1/16 notes ("2 ST"). The same knob positions give other times than in 0.2.0.
- **Screens:** the knob strip is 120 lpx tall and the content above it 24 lpx taller. The MIXER strips have compact
  OUT ASSIGN, SEND, PAN, MUTE and SOLO controls, so their meters are 336 lpx tall (204 before), for a finer fader.
  OUTPUT SETTING draws the same strip.

### Fixed
- **Live sampling takes are protected.** Swapping, pasting, deleting or importing a track or scene, or undoing and
  redoing one of these, can no longer replace a track that holds an unsaved take or a take still being recorded; a
  toast says why. OPEN and CREATE NEW wait until the live take is saved or discarded. UNLOAD takes the take off its own
  track and puts back the sample from before it. The UNSAVED TAKE badge and HOME's swap guard now work.
- SCALE pads recorded on a MIDI or AS-1 track replay the notes played, not NOTE 1.
- Holding a step key and turning a knob outside SEQUENCE, with bar 2 shown, locked a step of bar 1.
- Imported stock projects:
  - a hand-sliced sample keeps its manual slice points;
  - a MIDI step's VELOCITY is a lock (0 = OFF): a step with velocity 0 played at 100;
  - OFFSET counts 1/48 steps: a stock 1 was a whole 1/24 step late;
  - RETRIGGER SPEED uses the stock's nine speeds: 1/8 step played 1/4 (the three speeds freesp16 lacks go to the
    nearest one);
  - step locks 8 and 9 are LFO SPEED and LFO DEPTH, and the LFO, OFFSET and RETRIGGER locks also apply to MIDI and
    AS-1 tracks;
  - LFO destinations on track parameters (PLAYBACK, AMP, MIXER, MIDI NOTE / CC1 / CC2) are kept;
  - SCALE AREA and the amp envelope times are read as the stock stores them.

## [0.2.0] - 2026-11-29

The rewritten app. To update, copy the new `freesp16` over the old one: `freesp16-data/` stays, and OPEN imports
0.1.0 projects.

### Added
- **Projects:** OPEN lists and imports stock projects from the internal disk, a stock USB stick and 0.1.0 folders.
  SAVE AS PACKAGE writes a stock `.tpkg`, OPEN imports packages, and EXPORT SCENE / IMPORT SCENE copy a scene through
  stock `.scn` files.
- **AUDIO INPUT BPM:** BPM/QUANTIZE detects the tempo of the audio input. In UTILITY › SYNC, AUDIO IN SOURCE lets the
  transport follow the beat of the input.
- **PRO DJ LINK sync** and MIDI ports in UTILITY, as in the stock software.
- **SOURCE picker:** THRU and LIVE SAMPLING choose their input from a popup. A chip shows the source, and a ⚠ marks a
  source that is missing.
- **UTILITY pages:** TOUCH PANEL CALIBRATION and KEYBOARD MAP (desktop).
- **Patterns** can be 4 steps long. RENDER TO TRACK puts the rendered files on the free tracks.
- **External USB audio interface (experimental):** chosen by hand; the app always starts on the INTERNAL audio.
- **Linux desktop:** Wayland and X11 windows, touch screens (XInput2), JACK audio and MIDI, real-time through rtkit,
  and the window sized to the screen. A logind delay saves the project before the computer shuts down.

### Changed
- **A new core:** the engine, screens and hardware layer are rewritten.
- **Bigger text:** bigger, bolder text on every screen.
- **UTILITY:** a panel of category tiles, each opening its own settings page.
- **Mixer:** the touch fader reaches volume 127. FX SETTING › TYPE opens the MASTER/SEND FX page.
- **REPEAT:** a pad press plays on the pattern's grid. REC records pad hits on the step you heard.
- **Licence:** AGPL-3.0-only, or a commercial licence for those who cannot meet the AGPL's terms (see `LICENSING.md`).
  The CLAP SDK in `sdk/sp16-clap` is MIT. 0.1.0 stays GPL-3.0-or-later.

### Fixed
- **Analog filter:** the analog filter works, through its send/return loop.

### Not available yet
- PLUGIN tracks (CLAP plug-ins): built, but switched off until they are ready.
- A ready-made Linux build: build it from source.

## [0.1.0] - 2026-11-24

First release: a free replacement app for the TORAIZ SP-16, started from a USB stick through the boot menu, with
nothing written to the instrument's firmware. It follows the SP-16's workflow as described in the operating
instructions and the firmware 1.60 addendum: tracks, SLICE / SCALE pads, the step sequencer, scenes and patterns, the
ARRANGER, LIVE SAMPLING, RENDER AUDIO, the LFO, the touch strip, the effects (FX1 / FX2, SEND, MASTER), MIDI IN / OUT
and TORAIZ AS-1 tracks. It also opens SP-16 projects.

### Added (compared with the stock software)
- **The screen:** redrawn at 60 fps on the graphics chip, with live meters and playheads. The pads flash with every
  hit, sequencer hits included, and there is an optional CPU meter.
- **Motion:** with MOTION RECORD on, knob and touch strip moves are recorded into the pattern step by step. The MOTION
  page shows one lane per parameter: push the selector on a lane to zoom it, then redraw it with a finger or edit it
  step by step.
- **BYPASS:** in BYPASS mode, a tap on playback, the amp envelope or an effect switches it off and on, and the module
  keeps its BYPASS mark.
- **Mixer:** wider strips, with a live meter under every fader and a compact SEND / MASTER pair.
- **Mute and solo:** solo from the pads (hold MUTE and hit a pad). MUTE MODE is set per track: a mute stops either the
  sound or the steps. Every pattern keeps its own mutes, and a MUTE / SOLO badge shows in the status row.
- **Touch strip:** with REC armed, REPEAT hits are recorded onto the steps, at the pad's pitch for a SCALE pad. Strip
  moves are recorded as motion.
- **REC QUANTIZE (SAMPLING / EDIT):** a pad hit starts recording on the next beat or bar, and the same pad again drops
  the take.
- **Effects:** VINTAGE PITCH, a late-1970s harmonizer, works in every FX slot. A new, denser reverb works on the track
  inserts too.
- **Encoders:** a fast turn moves in bigger steps, a slow turn stays exact, and values never drift.
- **POWER button:** saves your work (unsaved changes too), mutes and switches the unit off. The next start reopens the
  project.
- **Projects:** saved without risk of a half-written file, autosaved in the background, and reopened at start.
- **Performance:** audio, MIDI and the pads run on their own CPU cores, ahead of the display.
- **Linux desktop:** the same app runs in an 800 × 480 window, built from source.

### Not available yet
- PRO DJ LINK sync, SAVE AS PACKAGE, EXPORT / IMPORT SCENE, AUDIO INPUT BPM, and a ready-made Linux build.

[0.2.3]: https://github.com/freesp16/freesp16/releases/tag/v0.2.3
[0.2.2]: https://github.com/freesp16/freesp16/releases/tag/v0.2.2
[0.2.1]: https://github.com/freesp16/freesp16/releases/tag/v0.2.1
[0.2.0]: https://github.com/freesp16/freesp16/releases/tag/v0.2.0
[0.1.0]: https://github.com/freesp16/freesp16/releases/tag/v0.1.0
