# Web display — design note

Status: step 1 (read-only mirror) in 0.1.6–0.1.8; step 2 (input: touch, keyboard, the on-page panel with lamps) in
0.2.0 — app/web/WebProtocol.h's input lines (text messages), WebServer::takeInput / publishLamps, GuiHost feeds them
as the panel's events (touch → GuiHost::touch, controls → GuiHost::control) and SurfaceHost's lamp sink sends the
lamps (15 Hz, when changed). Not yet: the glyph atlas in the browser, PIN. Originally a design note, 2026-12-11 (Developer: "host the app over the ethernet so the user can load a webpage and
the GUI is visible and usable"). Nothing built yet; its own branch later, after the network work
(`feat/network-investigation`: DHCP / STATIC / SSH, app/NetworkHost) is merged.

## Goal
A browser on the same network opens `http://<unit address>/` and sees the SP-16's screen live, and can use it:
touch (mouse / finger), the computer keyboard (the desktop key map), and an on-page panel (pads, keys, knobs, with
the lamps). Several browsers may watch; one drives at a time (or all, as with the panel and a MIDI controller).

Not a goal (first versions): audio to the browser, remote file transfer, the internet (LAN only).

## Why it fits the code
Every screen draws into a `deck::render::DrawList` (deck/render/DrawList.h): a frame's commands on a fixed
1280 x 768 canvas — `Fill` (rounded rect), `Stroke`, `Text` (UTF-8, a TextStyleId, aligned) and `Image` (a plug-in's
canvas, with a serial and dirty rects). Every renderer backend (GLES on the unit, the software rasteriser on the
desktop / snapshots) consumes the same list, and `deck/render/Damage.h` already diffs a frame against the previous
one. A browser is one more consumer of that list.

## Options
| | A. Draw-command streaming (chosen) | B. Pixel streaming |
|---|---|---|
| On the wire | the frame's commands (or only the changed ones), the glyph atlas once per connection | compressed tiles of the damaged rects |
| Unit CPU | serialise a few hundred commands; no read-back, no codec | GPU read-back (slow on the Vivante) + compression every frame, beside the audio |
| Browser | replays on a Canvas2D (or WebGL) with the same atlas: sharp at any zoom | shows images; soft when scaled |
| Risk | the JS renderer must match the native look (radii, text metrics, alignment) | load / latency on a Cortex-A9 |

`Image` commands (plug-in canvases) are the exception: their pixels go as image updates (only the dirty rects,
sent when the serial changes).

## Pieces
1. **Server** (app side, its own thread, low priority, never the audio thread; deck's Socket / Poller): HTTP for one
   page (HTML / JS / CSS embedded in the binary) + a WebSocket endpoint (handshake = SHA-1 + base64, small; no
   permessage-deflate at first). Plain HTTP: LAN only. UTILITY › SYSTEM › NETWORK gets **WEB DISPLAY OFF / ON**
   (default OFF) and an optional PIN; the STATUS row shows `http://<address>/`.
2. **Remote renderer**: after the GUI built a frame, a copy of the DrawList (commands + text bytes, images by
   serial) goes to a single-producer queue; the server thread serialises it per client. Rate cap (e.g. 30 fps, a
   setting), only when something changed (Damage says so), newest frame wins: a slow client skips frames, it never
   queues them. Protocol v1: whole frames (simple, a few KB); v2: the FrameDiff's changed commands only.
3. **Atlas**: the font atlas (deck/render/GlyphAtlas, the embedded .bin) sent once per connection as a PNG + the
   glyph metrics, so the browser draws text exactly as the unit does. Theme colours come inside the commands.
4. **Browser client**: one `<canvas>` scaled to the window (CanvasTransform::fit's rule), replays the commands;
   reconnects on its own; shows "disconnected".
5. **Input back**: pointer events → touch events in canvas lpx (the same path as the touch panel);
   keyboard → the desktop KeyMap (deck's linux key map: the same keys as the desktop app); an on-page panel (the
   4 x 4 pads, STEP / BAR keys, the knobs and SELECT) → `hal::ControlEvent`s injected like the panel's
   (cf. the scripted platform's QueuedPanel::inject), with the lamp states sent back so the page's panel lights up.
6. **Audio (later, maybe)**: hard (an encoder on the unit, latency, sync); left out on purpose.

## Risks to measure early (on the unit)
- CPU of the server thread with audio playing (target: no xruns at the usual buffer size; measure with DSP USAGE).
- Command volume when meters / waveforms / the playhead move every frame (bytes per frame, frames per second).
- The fec Ethernet driver (100 Mb/s) under steady traffic; Wi-Fi latency on the client side.
- Text fidelity of the JS renderer against the snapshot goldens (a test page can render a golden's DrawList and
  compare).

## First step (proof of concept)
A read-only mirror: the server, whole-frame streaming at ≤ 15 fps, the atlas, a client that draws Fill / Stroke /
Text. No input, no images, no PIN. It answers the risk questions above; input and the panel come after.

## Security
Plain HTTP on the LAN: anyone on the network who can reach the unit can watch, and (once input exists) play it.
Hence OFF by default, an optional PIN, and the STATUS row saying it is on. No remote file access through it.
