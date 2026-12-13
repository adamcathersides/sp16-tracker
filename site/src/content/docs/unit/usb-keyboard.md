---
title: A USB keyboard
description: Plug a computer keyboard into the SP-16 and use it as a classic tracker keyboard.
---

A USB computer keyboard turns the SP-16 into a classic tracker: two octaves of notes on the letter keys, the cursor on
the arrows, copy, paste and undo. It is the only way to get **undo** on the unit.

## Connecting it

The SP-16 has one USB port, and the stick is in it. Plug the stick and the keyboard into a small **USB hub**.

- Any USB keyboard works, including ones the unit's system has no driver for (they are read directly).
- Plug it in or out while the tracker runs. It is found within two seconds.
- The app's log names it: `USB keyboard: 1 connected`.
- To turn keyboard support off, put `keyboard=0` in `sp16-tracker.conf`.

## The keys

The keys are the same on the unit, on the [desktop app](/sp16-tracker/desktop/) and in the
[web display](/sp16-tracker/network/web/panel/). The full list is on [Keys](/sp16-tracker/desktop/keys/). The ones
you'll use most:

| Key | Does |
|---|---|
| <kbd>Z</kbd> … <kbd>/</kbd> and <kbd>Q</kbd> … <kbd>]</kbd> | Notes, two octaves (the rows above them are the sharps) |
| <kbd>↑</kbd> <kbd>↓</kbd> <kbd>←</kbd> <kbd>→</kbd> | Rows and fields |
| <kbd>Esc</kbd> | EDIT on / off |
| <kbd>Space</kbd> | Play / stop |
| <kbd>Ctrl</kbd> + <kbd>Z</kbd> | Undo |
| <kbd>Ctrl</kbd> + <kbd>C</kbd> / <kbd>V</kbd> | Copy / paste |

## Changing the keys

Every key can be remapped on **UTILITY › SYSTEM › KEYBOARD MAP** (shown while a keyboard is connected).
