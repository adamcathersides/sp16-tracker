---
title: Instruments and the POOL
nav_order: 6
---

# Instruments and the POOL

Every sound comes from one of the pool's **64 instrument slots (01–64)**. A slot holds a **sample** (`SMP`) or a
**CLAP plug-in** synth (`PLUG`). One slot is always **selected**: the pads play it, new notes get it, and anything
that loads a sound loads into it.

## Selecting a slot

- **STEP 1–16** select slot 1–16 of the page; **BAR 1–4** select the page (01–16, 17–32, 33–48, 49–64). This works on
  every screen except LIVE and PHRASE, where the STEP keys have their own jobs. A toast confirms `INS nn`.
- **SHIFT + knob 2** on the TRACKER steps through the slots.
- The **POOL panel** lists all 64.

The **selected slot's STEP key pressed again** opens it: an empty slot opens LOAD INSTRUMENT, a loaded slot its
INSTRUMENT MENU.

## The POOL panel

Open it with the **SCENE** key or by tapping the **INS · POOL ›** chip in the context bar. It docks on the right over
any screen.

![The POOL panel](img/pool.png)

- Each row: the slot number, a **SMP / PLUG / MISS** badge (MISS = the sample file is missing) and the name. The
  header counts the slots in use. The selected slot is marked ✓.
- **SELECT** turn moves the focus; **SELECT** push (or a tap on the focused row) selects that slot and closes the
  panel.
- **LOAD** — load a sample or plug-in into the focused slot (LOAD INSTRUMENT).
- **EDIT** — the focused slot's INSTRUMENT MENU.
- **DUP** — copy the instrument into the next empty slot.
- **CLEAR** — empty the slot (tap twice: the first tap asks `SURE?`).
- Close with **SCENE**, **BACK**, the **✕** or a tap outside.

## Loading a sample: LOAD INSTRUMENT

![LOAD INSTRUMENT](img/load-instrument.png)

LOAD INSTRUMENT is the file browser, loading into the slot named in its title.

- **SELECT** turn moves through the list; **SELECT** push opens a folder or loads the file. **BACK** goes up a
  folder (and leaves at the top).
- Rail: **FILTER TYPE** (folder view or search), **PREVIEW** (hear the focused file), **SETTING**, **PLUGIN** (load a
  plug-in instead).
- Knobs: FILTER TYPE, SORT, PREVIEW, PREVIEW VOLUME.
- **LOAD TO** (a browser setting): **SLICES** loads with SLICED notes on; **FOLDER → TRACKS** loads a whole folder into
  consecutive slots starting at the selected one.

A sample loads with the whole file as its region and the file's own loop point, if it has one.

## Loading a plug-in

In LOAD INSTRUMENT, tap **PLUGIN** in the rail and choose a CLAP synth. The plug-in's **OUTPUT TRACK** is set to the
track selected at the time: all of the plug-in's audio goes through that track's channel, whichever track its notes
are written on. Change it with the **OUT TRK** knob on the INSTRUMENT page (SHIFT + STEP 13). The plug-in's own
parameters are on the PLUGIN card of its INSTRUMENT MENU.

Each plug-in instrument is one running instance; its state is saved with the project.

## The INSTRUMENT MENU

![INSTRUMENT MENU of a sample](img/instrument-menu.png)

The hub for one instrument, reached with its STEP key (pressed twice), the POOL's EDIT, or from the INSTRUMENT page.

- Top left: slot number, kind and name.
- Header buttons: **PHRASES**, **LIVE SAMPLING**, **BROWSE** (replace the sample), **SAMPLING/EDIT**.
- Cards: **PLAYBACK**, **AMP ENVELOPE**, **FX1**, **FX2**, **LFO**. **SELECT** turn moves between them, push opens
  one; or tap.

A plug-in instrument shows a **PLUGIN** card (its parameters) and **LOAD** instead:

![INSTRUMENT MENU of a plug-in](img/instrument-menu-plugin.png)

**BACK** from any of these pages returns to the INSTRUMENT MENU.

### PLAYBACK

![PLAYBACK](img/playback.png)

How the sample plays — the same page as freesp16's, aimed at the selected instrument:

- Knobs: **PITCH**, **START**, **LOOP START**, **LENGTH**, **LOOP** (off / on), **TRIGGER MODE** (one shot, gate …).
- Rail: **SET SLICE**, **SET SCALE**, **REVERSE**, **GRID SNAP**.
- Time-stretch (RESAMPLE / MASTER TEMPO) settings are kept with the instrument as well.

### Slices

![SET SLICE](img/set-slice.png)

An instrument's sample keeps a **slice table**. On **SET SLICE** (from PLAYBACK):

- **ADD SLICE** / **DELETE SLICE** / **GRID SLICE** (equal slices on a grid).
- Knobs: **SLICE No.**, **POSITION**, **START**, **END**, **AREA** (which group of 16 slices the SLICE pads play).
- Points can be moved freely and snap to zero crossings.

There are three ways to use slices:

1. **`Sxx` in a cell** starts any note at slice xx and keeps the note's pitch, so a sliced break can be played
   chromatically from any point. See [Pattern commands](commands.md#sxx--play-from-a-slice).
2. **SLICE pad mode** on TRACKER or LIVE: pad n plays slice n of the current AREA (and on TRACKER, writes it as
   `C-4 Sxx`).
3. **SLICED notes** (LOAD TO SLICES, or the SLICES knob page of the INSTRUMENT page): each note plays one slice —
   C-4 = slice 1, C#4 = slice 2 and so on.

### AMP ENVELOPE

![AMP ENVELOPE](img/amp-envelope.png)

The instrument's own envelope: **VELOCITY**, **ATTACK**, **HOLD**, **RELEASE**, **TRIGGER MODE**; rail **SETTING**
(curves, retrigger, bypass) and **SYNC**. It plays on whichever track the note is on.

Knob 6, **ENTRY VEL**, is the velocity notes get when you enter or record them with this instrument (TRACKER and
PHRASE pads). **PADS** (the default) uses how hard the pad was hit; any value 1–127 is used for every note instead
(127: always full velocity). You can still change a single note's VEL afterwards.

### FX1 and FX2

![An instrument's FX1](img/fx1.png)

Each instrument has **two effects of its own**, processing only that instrument's sound, before the track's channel
effects. **SELECT FX** picks the effect (freesp16's built-in effects); **BYPASS** switches it off. Its knobs work as
on any freesp16 FX page.

When a track switches to another instrument, that instrument's FX take over the track's instrument-FX lane; the same
instrument playing again keeps its effect tails ringing.

### LFO

![LFO](img/lfo.png)

One LFO per instrument: **SPEED**, **DEPTH**, **PHASE OFFSET**, **DESTINATION**, **SHAPE**, plus SETTING and SYNC
in the rail. Its destinations include the instrument's own FX1 / FX2 parameters.

### SAMPLING/EDIT

![SAMPLING/EDIT](img/sampling.png)

Record into the selected slot. Press **REC** (or hit a pad) to start; the take becomes the slot's sample and the
instrument's other settings are kept. **DISCARD** brings back what the slot held before. **EDIT** offers SAVE
SELECTION, NORMALIZE and FADE on the instrument's sample.

### LIVE SAMPLING

![LIVE SAMPLING](img/live-sampling.png)

Record in time with the song, into the selected slot. With **LOOP AFTER REC** on, the new take starts playing as a
loop on the recording's track as soon as it is done. **UNLOAD** / DISCARD restore the slot.

## The INSTRUMENT page and phrases

**SHIFT + STEP 13** on the TRACKER opens the INSTRUMENT page: the list of instruments with their phrases, and the
selected one's settings.

![INSTRUMENT](img/instrument.png)

- Rail: **LOAD**, **PHRASE** (new, else edit), **PLAYBACK**, **AMP ENV**, **KNOBS** (which knob page: SAMPLE ›
  ENVELOPE › SLICES).
- SAMPLE knobs: INSTRUMENT, PHRASE, START, END, LOOP, PITCH (SHIFT: cents). SLICES knobs: INSTRUMENT, SLICES (SLICED
  notes on / off).

### Phrases

A **phrase** is a short pattern that lives inside an instrument: one column of notes, up to **64 lines**, up to
**16 phrases per instrument**. When an instrument has a playing phrase, a note on it in the pattern **plays the
phrase**, transposed by (the note − BASE). Write an arpeggio once at C-4, then trigger it with F-4, G-4 … to follow a
chord progression.

![PHRASE](img/phrase.png)

On the **PHRASE** screen:

- **REC** = EDIT, as on TRACKER. **Pads** enter notes (pad 1 = C of the octave) and move one line down;
  **SHIFT + pad** writes OFF; **SHIFT + SELECT push** clears the line.
- **SELECT** turn = line; **BAR 1–4** jump to lines 0 / 16 / 32 / 48.
- Knobs: **LINE**, **PHRASE** (which phrase plays; below 01 = OFF, notes play the plain sample), **NOTE**, **LINES**
  (the phrase length; SHIFT: LOOP on / off), **LPB**, **BASE**.
