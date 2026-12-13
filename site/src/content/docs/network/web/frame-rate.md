---
title: Frame rate
description: How often the web display follows the screen, and the settings-file options that turn it on and pick its port.
---

**FRAME RATE** sets how often the [web display](/sp16-tracker/network/web/) page follows the screen. Lower it if the
unit is busy or the network is slow.

## The FRAME RATE row

**UTILITY › SYSTEM › NETWORK › FRAME RATE**: **5–30 fps**, default **15**. It is the most frames a second each
browser gets.

- Higher is smoother, but costs the unit more work and more network traffic.
- The unit only sends a frame when the screen changed.
- A slow browser skips frames rather than falling behind.
- If you hear clicks or dropouts with a browser open, lower FRAME RATE or close the page. Please tell us too: see
  [Limitations](/sp16-tracker/reference/limitations/#reporting-problems).

## Settings-file options

The app's settings file on the stick, `sp16-tracker.conf` (next to `sp16-tracker`), can also control the web
display. On the desktop app, give them on the command line as `--name=value`.

| Line | What it does |
|---|---|
| `web_port=8080` | Turns the web display on, whatever the **WEB DISPLAY** row says, and picks its port (default 8080). |
| `web_fps=20` | Overrides **FRAME RATE**. |
