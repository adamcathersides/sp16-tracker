# PLUGIN commands (UiCommand ids)

The INSTRUMENT PLUGIN page (`track.pluginInstrument`), over the view `plugin.page` (PluginView.h). They act on the
pool plug-in instrument the page shows; the app ignores them (returns false) while it does not run.

- `plugin.target` — a = the pool instrument 0–63 the page shows (sent when the page opens).
- `plugin.screen` — a = 1: the page is shown (the plug-in's org.sixteen.screen/2 canvas opens), 0: it was left
  (the canvas closes).
- `plugin.turn` — a = encoder 0–5, b = detents, c = 1 while SHIFT is held: turns the parameter on the encoders' page
  (SHIFT: slots 7–8 on encoders 1–2 when the page has them, else a fine turn); one edit gesture until a pause.
- `plugin.page` — a = pages to step (±): the encoders' page (clamped).
- `plugin.touch` — a = phase (0 down, 1 move, 2 up), b, c = canvas pixel: a touch on the canvas.
- `plugin.selector` — a = detents: the rotary, to the canvas.
- `plugin.push` — the rotary's push, to the canvas.

LOAD PLUGIN opens the popup `instrument.plugin` (LOAD INSTRUMENT's PLUGIN list) for the page's slot.
