---
title: Getting started
nav_order: 2
---

# Getting started

This walk-through makes a two-track beat: a kick and a break. It assumes the firmware is installed and the unit has
started: the logo shows for about a second (any key or touch skips it), then you land on the **TRACKER**.
**UTILITY › ABOUT** shows the logo again with the version you are running.

![UTILITY › ABOUT](img/about.png)

![TRACKER at start-up](img/tracker.png)

## 1. Load a kick into slot 01

1. Press **STEP 1**. Slot 01 is selected (the key lights white). The footer under the pattern shows
   `INS 01 · …` — that is the instrument the pads play and new notes get.
2. Press **STEP 1 again**. An empty slot opens **LOAD INSTRUMENT**, a file browser that loads into the slot named in
   its title (`LOAD INTO INSTRUMENT 01`).
3. Turn **SELECT** to a kick sample; push **SELECT** to open folders and to load the file. Turn **PREVIEW** on in the
   rail to hear files as you scroll.
4. Press **BACK** to return to the TRACKER.

![LOAD INSTRUMENT](img/load-instrument.png)

## 2. Load a break into slot 02

Press **STEP 2**, then **STEP 2** again and load a drum break the same way. STEP keys holding an instrument glow
amber, so you can see at a glance which slots are full.

## 3. Hear it

Hit a pad. Pad 1 plays the selected instrument at **C** of the current octave (C-4 by default), pad 2 C#, and so on
up the 16 pads. The pads always play the selected slot on the track under the cursor.

## 4. Turn EDIT on and write a kick pattern

1. Press **STEP 1** to select the kick again.
2. Make sure the cursor is on track 01: turn knob 2 (**TRK·INS**).
3. Press **REC**. The pattern gets a red border and `EDIT ON` appears: you are now writing.
4. Set the **EDIT STEP** to 4: hold **SHIFT** and turn knob 5 (**OCT·STEP**) until it reads `4·4`.
5. Hit **pad 1** four times. Each hit writes `C-4 01` on the cursor row and jumps 4 rows down: a four-on-the-floor kick
   on rows 00, 04, 08, 12.

## 5. Write the break, sliced

1. Move to track 02 (knob 2 one step right) and back to row 00 (knob 1 **ROW**, or **SELECT turn**).
2. Press **STEP 2** to select the break.
3. Hit pad 1 and you have `C-4 02` on row 00: the whole break plays from its start.

To play the break from different points, slice it (see [Slices](instruments.md#slices)) and either turn on the
**SLICE** pad mode — each pad then writes `C-4` with a `Sxx` command that starts the note at that slice — or set the
slice per cell with **SHIFT + knob 4**.

## 6. Play it

Press **PLAY**. With **FOLLOW** on (the default) the pattern scrolls under a fixed band showing the playing row.
Press **STOP** to stop; STOP silences every track at once, one-shot samples included.

![Playing, FOLLOW on](img/tracker-playing.png)

## 7. Keep it

Tap the **PROJECT** button at the top left of the TRACKER (the document icon) and choose **SAVE** or **SAVE AS**.
Unsaved work is also autosaved in the background.

## Restarting

**UTILITY › SYSTEM › RESTART** saves and starts the tracker again, without switching the SP-16 off — also the quick
way to start a new version you copied onto the stick. **BOOT MENU** saves and goes back to the boot menu (to start
another app, or the stock software). Both ask first. (Shown when the boot menu started the tracker, so not in the
desktop app.)

## Where next

- Learn the screen and every key: [The panel and the screen](panel.md).
- Everything about editing patterns: [TRACKER](tracker.md).
- Make more patterns and chain them into a song: [ARRANGER](arranger.md).
- Jam with the pads and queue patterns live: [LIVE](live.md).
