# SP-16 Tracker changelog

Hand-written notes for the bigger SP-16 Tracker versions, newest first. Every merge to `main` is released by the
pipeline (.github/workflows/release.yml) on the [releases page](https://github.com/adamcathersides/sp16-tracker/releases);
a release whose version has a `## [<version>]` section here gets it as its notes, the others list their commits.
Changes of freesp16 itself, up to the version this fork is based on, are in [CHANGELOG.md](CHANGELOG.md).

## [1.0.0]

A milestone: external synths become instruments. A pool slot can now play a MIDI device, hear it back through LINE IN
with its own effects on a mixer channel, line its timing up with the samples, and phrases can play chords.

### Added
- **MIDI instruments.** LOAD INSTRUMENT › **MIDI** turns the selected slot into a MIDI slot (named `DIN CH 01`):
  - **PORT**: DIN, USB (the SP-16's USB-B port to a computer), BOTH, or any class-compliant USB MIDI device plugged into
    the **USB-A** port, by name (found again after a replug; `NOT CONNECTED` while it is unplugged). On the desktop app
    PORT lists the computer's MIDI ports.
  - CHANNEL, PROGRAM (`--` = none), BANK / BANK LSB, TRANSPOSE, OUT TRK, **VOICES** POLY / MONO.
  - Slots sharing a port and channel share the synth: a PROGRAM goes out only when it differs from the last one sent
    there; MONO treats the channel as one voice.
  - Every way a note can end sends its Note Off: OFF, CUT, the next note, STOP, mute, a slot or port change, a
    project load, unplugging, quitting.
  - Green slot lamps, a `MIDI` badge in POOL, a MIDI card on the INSTRUMENT MENU.
- **Audio return.** AUDIO IN (STEREO, L or R of LINE IN) brings the synth back through the slot's own FX1 / FX2 / LFO
  into its OUT TRK's channel, before that track's FX, fader and mute (up to two returns; slots on one input and track
  share it; a `CLASH` or `INPUT MONITOR ALSO ON` warning when inputs collide or would be heard twice).
- **SEND EARLY** (0–100 ms): a MIDI slot's notes, and the phrases they start, go out that much early so the returned
  audio lands on the beat with the samples. Samples stay on time. Holds under external MIDI clock.
- **MEASURE**: with the song stopped, five pings to the synth, listened for on the return; the median round trip
  becomes SEND EARLY (one undo step). `NO SOUND`, `UNSTEADY`, `TOO LONG`, `NO RESULT` when it cannot.
- **Chord phrases.** Phrases have 1–4 note columns: **COLS** on PHRASE's knob 6, the columns side by side, the cursor
  moves field by field across them. MIDI and plug-in slots play every column (MONO MIDI: the whole chord together);
  sample slots play column 1 (the others dimmed). An OFF in a column ends only that note.
- **Phrases on plug-in slots** (INSTRUMENT PHRASE rail), so plug-ins can play chords too.
- Manual: a new **MIDI instruments** page with a step-by-step set-up; phrases › Chords.

### Changed
- PHRASE's **BASE** moved to the second knob page (tap the knob strip's tab); COLS took knob 6.
- Plug-in instruments: song notes are now one held note per track (per chord column) and are always released. Before,
  overlapping notes on a plug-in could pile up and the oldest were dropped without a Note Off.
- The engine takes up to 128 note events per block (was 64), so busy chord lines on many tracks keep every note.

### Fixed
- Chord / phrase notes on plug-in slots could be left hanging when a phrase was replaced, stopped or shortened.
- A finished one-shot audition no longer leaves notes behind on its track.

## [0.9.0]

The second half of the tidy-up: what was left of freesp16's step sequencer inside the engine, the document model
and the edits is gone. The tracker plays exactly as before.

### Removed
- UTILITY › PLAYBACK › METRONOME › **COUNT IN**: it only counted in when the old step recorder was armed, which
  nothing could do since 0.8.0.
- MIDI CC 54 (the step sequencer's OFF SET) no longer changes anything.
- Projects no longer save the old step patterns' steps and locks, motion lanes or arrangement. A project saved by an
  older version still opens and keeps whatever of these it held, untouched.

## [0.8.0]

A big tidy-up: code left over from freesp16's step sequencer and from features the tracker does not use is gone,
and a few bugs it hid are fixed.

### Changed
- **RENDER AUDIO** renders the tracker song: SONG (the order list once) or PATTERN (TRACKER's pattern × REPEATS),
  with the instrument pool and pool plug-ins; TO TRACK is now **TO POOL** (the files go into the first empty slots).
  The old ARRANGEMENT mode (the step sequencer's) is gone.

### Fixed
- Instrument samples were never freed when an engine stopped: every RENDER AUDIO leaked the samples it played.
- **TOUCH PANEL CALIBRATION** works: its touches were refused (a bug inherited from freesp16).
- A project last saved on another scene by an old version no longer moves the mixer and FX to that scene when it
  opens: the tracker always uses the first scene's tracks.
- **REC** on LIVE, the MIXER and the other pages that don't record does nothing now. It armed the old step
  recorder, which wrote what the pads played into hidden step patterns (and the undo list).

### Removed
- UTILITY › PLAYBACK › SEQUENCE: **PATTERN QUANTIZE**, **PAD STARTS SEQUENCE**, **PATTERN SWITCH**, **SCENE BPM**
  and **SONG END** (the step sequencer's; they did nothing in the tracker, or worked against it). A pad hit never
  starts the transport.
- **RETRIGGER** (the step sequencer's ratchets) is off, and MIDI CC 55 / 56 no longer change it: a track whose old
  RETRIGGER CNT was above 1 ratcheted every song note.
- The AppImage packaging (it was never built; the desktop release is the tarball).
- Stock SP-16 project support: opening stock .prj projects, SAVE AS PACKAGE, EXPORT SCENE and IMPORT SCENE
  (they moved only step-sequencer data, never the tracker song or the pool). Stock samples' .wav.dat BPM / bars
  are still read.
- The step sequencer's keys and lamps (step entry, SCENE / PATTERN / LENGTH key modes, SHIFT + REC, ERASE) and its
  GUI leftovers (parameter-lock UI, track types).

## [0.7.1]

### Changed
- **A new user manual** at the same address, https://adamcathersides.github.io/sp16-tracker/: nested sections that
  are easier to find your way around, a step-by-step guide for each first job (your first pattern, arranging your
  first song, using phrases, jamming live), annotated pictures of the panel and the screen, an important-links page,
  light and dark themes in the logo's colours, and search. Old manual links still lead to the new pages.
- The web display's page has a **MANUAL** link beside PANEL (opens the manual in a new tab).

## [0.7.0]

### Added
- **Listening in the browser** (web display): **LISTEN** on the web display's page plays **MAIN** in the browser,
  with the screen held back to match the sound (playhead, waveforms and meters in time with what you hear). About
  50 ms behind the unit's outputs on a good connection; an adaptive buffer covers network hiccups. The sound comes
  over WebRTC on the plain http page (nothing to install). UTILITY › SYSTEM › NETWORK › **WEB AUDIO** ON / OFF; the
  WEB row shows how many browsers listen. The network audio (RTP for PipeWire) is unchanged.

- **RESTART** and **BOOT MENU** in UTILITY › SYSTEM: save and start the tracker again (a new version copied to
  the stick starts then), or go back to the boot menu — no power cycle needed. They ask first; shown when the boot
  menu started the tracker.

### Changed
- The web display's page has a bar of its own above the screen: the logo left, volume / LISTEN / PANEL in the
  middle, the status right. They used to float over the screen and clash with its top row and with each other.
- The firmware includes Mbed TLS and libdatachannel (WebRTC) now: the SP-16 binary is ≈ 1.4 MB larger.

## [0.6.1]

### Changed
- The **NETWORK AUDIO** settings moved to **UTILITY › AUDIO** (their own section after OUTPUT CHANNEL MAP); they were
  under SYSTEM › NETWORK. Saved settings are kept.

## [0.6.0]

### Added
- **Network audio**: the SP-16 streams uncompressed 24-bit audio over the LINK port as plain RTP (44.1 kHz, the
  unit's own rate), announced with SAP so a Linux computer running PipeWire picks the streams up as audio sources.
  **MAIN** (stereo) alone, or **MAIN + TRACKS**: also the 16 tracks' outputs (after their FX and faders) as four
  8-channel streams (tracks 1–4, 5–8, 9–12, 13–16, each L R) for recording them separately. UTILITY › SYSTEM ›
  NETWORK (UTILITY › AUDIO since 0.6.1): **NETWORK AUDIO** OFF / ON, **SEND TO** (the receiving computer's address), **CHANNELS**, and a **STREAM**
  status line. Receiving with PipeWire (1.0 and 1.6 tried): [the manual](https://adamcathersides.github.io/sp16-tracker/manual/network-audio.html).
  MAIN is the master before the MAIN OUT volume knob (a line feed). Not strict AES67: no PTP clock (the receiver
  follows the unit's clock), so no Dante.

## [0.5.0]

### Added
- **Track waveforms** on the TRACKER: a lane under the column headers shows each track's output as a waveform in the
  track's colour (after its FX and fader; muted / silent = flat), triggered on a rising zero crossing so held notes
  stand still. **OFF / SMALL / LARGE** (SMALL costs the pattern one row, LARGE two) from knob page 2's new **WAVEFORM**
  knob, **Ctrl + O** on a keyboard (remappable: WAVEFORM) or **UTILITY › DISPLAY › WAVEFORM**. The engine
  collects them only while the TRACKER shows them. The web display mirrors them. **UTILITY › DISPLAY › WAVEFORM LINE**
  sets the trace's thickness (FINE / THIN / MEDIUM / THICK). Knob 6 **METER** (or UTILITY › DISPLAY › WAVEFORM METER)
  adds a level meter beside each waveform, in the MIXER's colours.

## [0.4.0]

### Added
- **ARRANGER LOOP**: LOOP on ARRANGER's rail loops the cursor's position; **SHIFT + LOOP** stretches the loop to the
  cursor (one position or a range); LOOP inside the loop turns it off. The list marks it with a bracket, the context
  bar's readout shows `LOOP 02–05`. Saved with the project; LIVE mode is unaffected.
- **ARRANGER JUMP**: **SHIFT + SELECT push** (or SHIFT + a tap on a row) jumps to that position — playing, at the next
  row, in time; stopped, it sets the start point: PLAY starts there (marked START) until you set another one.

### Changed
- ARRANGER: **NAME** moved from the rail to a button beside COLOUR in the info panel (the rail has LOOP).

## [0.3.0]

### Added
- **A logo**: pixel art in a pastel palette — a tile of tracker rows under a playhead bar, and "SP16 TRACKER" in a
  dot-matrix font over a 16-step lamp row. It shows on a **start-up splash** (about a second; any key or touch skips
  it; `splash=0` turns it off), on **UTILITY › ABOUT** (was INFORMATION) with the version, as the **boot menu's icon**,
  on the **web display** (header and favicon), in the README and the manual. The masters are in `assets/logo/`.
- **`Zxx` — pick a phrase per note**: without a `Z` a note plays its instrument's phrase (as before); `Z00` = a plain
  hit, `Z01`–`Z16` = that phrase of the instrument. On the FX field: knob 3 = `Z`, knob 4 = the phrase.
- **Hear phrases on the TRACKER**: pads and note keys audition what the cell will play — its `Zxx`, else the
  instrument's phrase — with the transport running or stopped; releasing stops it.
- PHRASE: insert / delete a line (SHIFT + NOTE knob, Insert / Backspace), a VEL field (SHIFT + SELECT push).
- **More than one phrase per instrument** (up to 16; before, only the first could be made): turn PHRASE's PHRASE knob
  past the last phrase (it shows NEW) and once more, or SHIFT + the PHRASE rail button on INSTRUMENT.

### Changed
- PHRASE has the TRACKER's controls: SELECT push = OFF on an empty line, else clear; SHIFT + SELECT push = field NOTE
  ↔ VEL; note entry moves EDIT STEP lines and uses TRACKER's octave; the keyboard works as on the TRACKER.

### Fixed
- PHRASE: turning the NOTE knob jumped to the next line on every detent — the cursor now stays.
- PHRASE: the Delete key did nothing — it clears the line.
- Editing a phrase while the song plays now changes the phrase you hear (the song kept the old version until the
  next note).

## [0.2.2]

### Added
- **A classic tracker keyboard**, everywhere (the desktop, the web display, a USB keyboard on the SP-16): two octaves
  of note keys (Z = C of OCT, Q = an octave up) that play and, in EDIT, write notes; ↑ ↓ rows, PgUp / PgDn 16 rows,
  Home / End, ← → fields, Tab / Shift + Tab tracks, Esc EDIT, Space PLAY / STOP, ` OFF, Insert / Backspace rows,
  Numpad / * octave, Ctrl + ↑ ↓ edit step, Ctrl + ← → instrument, Ctrl + Z / C / V undo / copy / paste, Ctrl + B / H
  BACK / HOME. On other screens the note keys play the selected instrument, ← → pick a knob and ↑ ↓ turn it.
- **Every key can be changed** on KEYBOARD MAP (UTILITY › SYSTEM), including the arrows and keys with Ctrl / Shift;
  the web display uses your map too.
- **USB computer keyboard on the SP-16**: plug one in (with the stick, through a USB hub); plug in and out while
  running. Keyboards the unit's system has no driver for (e.g. ones that report as an Apple keyboard) are read
  directly. `keyboard=0` in `sp16-tracker.conf` turns it off.

### Changed
- The keyboard is no longer laid out like the panel (pads on 1–4 / Q–R / A–F / Z–V, STEP keys on 5–= / T–]): those
  keys are notes now. Old KEYBOARD MAP changes are dropped.

## [0.2.1]

### Added
- **ROW DIRECTION** (UTILITY › PADS & STRIP › KNOBS): **CW = DOWN** (as before) or **CW = UP** — which way the ROW
  knob and SELECT move through TRACKER's rows, PHRASE's lines and ARRANGER's positions. With CW = UP the ↑ key on the
  web display and the desktop moves up the page.

### Changed
- TRACKER: **SHIFT + SELECT turn** moves the cursor field by field across the tracks — NOTE → VEL → VOL → FX, then
  the next track's NOTE (left: back) — so VOL and the FX column are one turn away. Knob 2 still jumps whole tracks;
  SHIFT + SELECT push still steps the fields of the track.

## [0.2.0]

### Added
- **TRACKER knob page 2, PATTERN**: tap the knob strip's tab (`TRACKER  1/2`) for PATTERN · ROWS · LPB · COLOUR of
  the pattern being edited; tap again to go back. The pattern's length and LPB no longer need the ARRANGER.
- **ENTRY VEL** per instrument (AMP ENVELOPE knob 6): PADS = how hard the pad was hit (as before), or a fixed
  velocity 1–127 that every note entered with that instrument gets, on TRACKER and PHRASE.
- **VEL and VOL are separate columns**: VEL is how hard a note is played (as the old VOL column); the new **VOL**
  (`00`–`80`) sets the level of the instrument playing on the track from that row on, with or without a note, and
  holds until the next VOL — fades and swells without touching the mixer fader. Resets to full on PLAY / STOP.
- **`Wxx` — send amount automation** in the FX column: the track's SEND AMOUNT from that row on (`00`–`FF` over the
  mixer's 0–127), held until the next `Wxx`; back to the mixer's value on STOP.
- TRACKER: **SHIFT + SELECT push** moves the cursor through the fields NOTE → VEL → VOL → FX (a tap picks one); knob 4
  edits the field (VEL / VOL / FX value), knob 3 the FX command; **SELECT push** on VOL / FX clears that field.

- **Web display: full editing from the browser** — touch / click the screen, the computer keyboard (the desktop
  app's key map), and a panel under the screen: pads (velocity by where you hit), STEP 1–16, BAR 1–4, knobs 1–6 and
  SELECT (drag, wheel or ‹ ›), SHIFT, HOME, BACK, transport, pad modes, and MIXER / BROWSE / UTILITY / PROJECT /
  UNDO / REDO / COPY / PASTE / CLEAR. The panel's buttons light like the unit's lamps. PANEL hides it.

### Changed
- Projects from 0.1.x keep their notes' volumes as VEL.

## [0.1.8]

### Added
- **Pattern colour picker** (ARRANGER: tap the **COLOUR** button in the right-hand panel): any colour from a hue ×
  saturation field and a brightness bar (touch, or knobs HUE · SAT · BRIGHT), the new colour beside the old one, and
  a **RECENT** row of the last 8 colours picked, kept across projects (SELECT turn / tap; SELECT push = OK). NONE
  removes the colour. Knob 6 still steps through the 16 track colours.
- **LIVE's STEP keys show pattern colours**: a pattern holding notes lights dim in its colour (amber without one);
  playing stays white, queued blinks white.

### Changed
- ARRANGER's list shows each position's pattern as its number alone (`03`, not `PAT 03`); the names line up closer.
- Pattern names are drawn in the normal text colour, with a swatch of the pattern's colour beside them (so any colour
  stays readable).
- Pattern colours set with 0.1.4–0.1.7 (the 16-colour index) are not read any more: those patterns load with no
  colour; the rest of the project loads as before.

### Fixed
- TRACKER: the toast shown when SHIFT + the last knob picks the pattern named the next pattern (`PATTERN 02` while
  the knob showed `01`).

## [0.1.7]

### Added
- **WEB DISPLAY** and its **FRAME RATE** (5–30 fps) in UTILITY › SYSTEM › NETWORK (also on the desktop app), with a
  WEB row showing the address to open and how many browsers watch. `web_port` in `sp16-tracker.conf` still works.
- The manual explains the **web display** (Network, SSH and web display page: turning it on, the address, what it
  can and cannot do yet, security), with a screenshot; the README and the Limitations page mention it.

## [0.1.6]

### Added
- **Network on the LINK port** (UTILITY › SYSTEM › NETWORK, SP-16 only): **DHCP** (default, the lease is renewed while
  the app runs), a **STATIC** address (typed with the on-screen keyboard) or **OFF**; the STATUS row shows the address.
- **SSH SERVER** for debug access (OFF by default): log in as root with a key you put on the stick
  (`sp16-tracker-data/sp16-tracker/ssh/authorized_keys`). The unit's SSH server is old: see the manual's
  [Network and SSH](https://adamcathersides.github.io/sp16-tracker/manual/network.html) page for the client options.
- **Web display, first step**: with `web_port=8080` in `sp16-tracker.conf`, a browser at `http://<unit>:8080/` shows
  the screen live (watch only for now; text in the browser's font).
- `tools/sp16-probe`: a small boot-menu app that writes a report of the unit's system to the stick.

### Changed
- The program is now called **`sp16-tracker`** in builds too (no renaming before copying it to the stick).
- deck, the hardware / OS layer from freesp16 (archived), now lives in this repository and is maintained here.

### Fixed
- **Headphones (and LINE IN, the filter loop) went silent after an audio dropout** until the app was restarted:
  every audio stream is now reopened after a dropout, and retried if it does not come back at once.

## [0.1.5]

### Fixed
- **The Linux desktop download drew no text**: its font atlases were not inside the program, and the release ships
  it as a single file. Both atlases are now built in (the SP-16 build already carried its own), and the release
  checks for them.
- MIDI: input merged into an output right after the port was attached could be lost (the output thread discarded
  it as left over from before). This also made a CI test fail now and then.

## [0.1.4]

### Added
- **ARRANGER**: patterns get a **name** (NAME on the rail, on-screen keyboard) and a **colour** (knob 6, the 16 track
  colours); both show on the list and in the TRACKER's footer.
- **ARRANGEMENT / LIVE mode**: switch between playing the order list and looping a pattern — the mode chip or SELECT
  push on LIVE, MODE on the ARRANGER. The switch happens where the playing pattern ends.

### Changed
- **JAM is now LIVE.** Its patterns are numbered 00–255 like the ARRANGER's and TRACKER's (STEP 1 of BAR 1 = PAT 00).
- TRACKER: **SELECT push** writes OFF / clears the cell (no SHIFT needed); SHIFT + SELECT push swaps NOTE ↔ VEL.
- ARRANGER: the EDIT rail button is gone (SELECT push or a tap on the cursor's row edits the pattern).

### Fixed
- Once JAM had queued a pattern there was no clear way back to the song, and the live loop survived restarts. The
  app now always starts in ARRANGEMENT, and the mode can be switched from LIVE and the ARRANGER.

## [0.1.0]

The first release: the SP-16 as a tracker, built on freesp16 0.5.0. Experimental — many features are tested
automatically but not yet played on the hardware. Projects are not compatible with freesp16 or the stock software.

### Added
- **TRACKER**, the home screen: patterns of up to 256 rows × 16 tracks; cells with note, instrument, volume and a
  command. EDIT / FOLLOW, live recording with micro timing, blocks (mark, copy, cut, paste), insert / delete, OFF and
  CUT, track mutes, five view densities.
- **The instrument pool**: 64 slots of samples or CLAP plug-in synths, picked with STEP 1–16 and BAR 1–4, listed in
  the POOL panel (SCENE key). Any track plays any instrument; an empty INS repeats the track's last one.
- **Instruments** keep freesp16's sample handling (PLAYBACK, SET SLICE, AMP ENVELOPE) and get two FX and an LFO of
  their own; SAMPLING and LIVE SAMPLING record into the selected slot; phrases play short note patterns transposed
  by the triggering note.
- **`Sxx`** starts a note at slice xx of its instrument; SLICE pads on TRACKER write it.
- **ARRANGER**: the song's order list (new, clone, repeat, delete, move; pattern length and LPB).
- **JAM**: the pads as a kit, keys or slices; STEP keys queue patterns live.
- **CHANNEL menu**: a track's name, FX1 / FX2 and mixer strip, from the TRACKER's column headers or the MIXER.
- A user manual: https://adamcathersides.github.io/sp16-tracker/

### Removed (compared with freesp16)
- The step sequencer, scenes, parameter locks and motion lanes; stock SP-16 project import / export.
