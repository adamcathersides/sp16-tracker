---
title: Loop and jump
description: Loop one position or a range of the song, and jump to any position in time.
---

Loop part of the song while you work on it, and jump straight to the position you want to hear.

## Loop

| Control | Action |
|---|---|
| **LOOP** | Loop the cursor's position: at its end, the song plays it again |
| <kbd>SHIFT</kbd> + **LOOP** | Stretch the loop to the cursor |
| **LOOP** on a position inside the loop | Turn the loop off |

How <kbd>SHIFT</kbd> + **LOOP** stretches it:

- Cursor after the loop: the loop now ends at the cursor.
- Cursor before the loop's start: the loop now runs from the cursor to its end.
- Cursor inside the loop: the end comes back to the cursor.

### Where it shows

- The rail's LOOP item shows the range (`02–05`) or `OFF`.
- The list marks it with a bracket on the right edge.
- The context bar's readout shows `LOOP 02–05` in place of its POS · PAT · ROW caption.

### How it plays

- Playing **before** the loop: the song plays on into the loop.
- Playing **after** the loop: the song carries on to its end, starts again from position 00, then stays in the
  loop.
- Inserting or deleting positions keeps the loop on the same positions. An insert inside it makes it longer.
- The loop is saved with the project.
- It applies only to ARRANGEMENT. LIVE mode loops its own pattern.

## Jump

<kbd>SHIFT</kbd> + <kbd>SELECT</kbd> push (or <kbd>SHIFT</kbd> + a tap on a row) jumps to that position.

| When | What happens |
|---|---|
| Playing | The position's first row plays from the next row. The tempo and row timing carry on, so it stays in time. FOLLOW and the playhead go with it. |
| Stopped | PLAY starts from that position, marked **START** on the list. |

The start point stays until you set another one the same way:

- <kbd>SHIFT</kbd> + push on position 00 while stopped puts it back to the top.
- A jump while playing does not move it.

Jumps work in ARRANGEMENT mode. In LIVE mode, use LIVE's [STEP keys](/sp16-tracker/live/queueing/).
