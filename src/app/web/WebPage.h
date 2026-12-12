// WEB DISPLAY's page (served at /): a canvas that replays the GUI's frames from /ws (WebProtocol.h's frame message),
// and (0.2.0, Developer 2026-12-12: "full editing on the web gui") sends input back as WebProtocol.h's input lines —
// touch / mouse on the screen, the computer keyboard (the desktop app's key map, docs/manual/desktop.md), and an
// on-page panel (pads, STEP / BAR, the six knobs, SELECT, transport and the other keys) lit by the unit's lamps.
// One file, no external resources (the unit has no internet, and the page must load from it alone); the logo and
// favicon (0.3.0) come from the same server (/logo.svg, /favicon.svg: WebLogo.h).
#pragma once

#include <string_view>

namespace app::web
{
inline constexpr std::string_view kPage = R"PAGE(<!doctype html>
<html lang="en">
<head>
<meta charset="utf-8">
<meta name="viewport" content="width=device-width, initial-scale=1, user-scalable=no">
<title>SP16 TRACKER</title>
<link rel="icon" type="image/svg+xml" href="/favicon.svg">
<style>
  html, body { margin: 0; height: 100%; background: #000; color: #bbb; font-family: system-ui, sans-serif; }
  body { display: flex; flex-direction: column; align-items: center; overflow: hidden; user-select: none;
         -webkit-user-select: none; touch-action: none; }
  #top { flex: 1 1 auto; min-height: 0; width: 100%; display: flex; align-items: center; justify-content: center; }
  canvas { display: block; background: #000; touch-action: none; }
  #brand { position: fixed; left: 12px; top: 6px; height: 20px; pointer-events: none; }
  #state { position: fixed; left: 136px; top: 8px; font-size: 13px; opacity: .8; pointer-events: none; }
  #toggle { position: fixed; right: 10px; top: 6px; }
  button { font: 600 12px system-ui, sans-serif; color: #ddd; background: #222; border: 1px solid #444;
           border-radius: 6px; padding: 0; touch-action: none; cursor: pointer; }
  button.held { outline: 2px solid #fff; }
  #panel { flex: 0 0 auto; display: grid; gap: 10px; padding: 8px 12px 12px; box-sizing: border-box; width: 100%;
           max-width: 1400px; grid-template-columns: auto auto 1fr; align-items: start; }
  #panel.hidden { display: none; }
  .grid { display: grid; gap: 5px; }
  .pads { grid-template-columns: repeat(4, 52px); grid-auto-rows: 52px; }
  .pads button { border-radius: 8px; background: #2a2a2a; }
  .keys { grid-template-columns: repeat(4, 62px); grid-auto-rows: 30px; }
  .steps { grid-template-columns: repeat(8, 1fr); grid-auto-rows: 30px; }
  .bars { grid-template-columns: repeat(4, 1fr); grid-auto-rows: 26px; }
  .knobs { grid-template-columns: repeat(7, 1fr); }
  .knob { display: flex; flex-direction: column; align-items: center; gap: 3px; }
  .knob .dial { width: 44px; height: 44px; border-radius: 50%; background: #333; border: 2px solid #555;
                touch-action: none; cursor: ns-resize; }
  .knob .row { display: flex; gap: 3px; }
  .knob .row button { width: 24px; height: 22px; }
  .knob span { font-size: 11px; }
  .right { display: flex; flex-direction: column; gap: 8px; min-width: 0; }
</style>
</head>
<body>
<div id="top"><canvas id="screen"></canvas></div>
<img id="brand" src="/logo.svg" alt="SP16 TRACKER">
<div id="state">connecting…</div>
<button id="toggle" style="width:64px;height:24px">PANEL</button>
<div id="panel">
  <div class="grid pads" id="pads"></div>
  <div class="grid keys" id="keys"></div>
  <div class="right">
    <div class="grid knobs" id="knobs"></div>
    <div class="grid steps" id="steps"></div>
    <div class="grid bars" id="bars"></div>
  </div>
</div>
<script>
"use strict";
// TextStyleId: Caption, Label, Body, BodyStrong, Title, ValueS, Value, ValueL, Display (deck/render/DrawList.h)
const SIZES = [13, 15, 20, 20, 21, 20, 28, 36, 56];
const WEIGHTS = [500, 500, 400, 600, 600, 500, 600, 600, 700];
const FAMILY = "Inter, system-ui, -apple-system, 'Segoe UI', Roboto, sans-serif";
const ALIGN = ["left", "center", "right"];
const canvas = document.getElementById("screen");
const ctx = canvas.getContext("2d");
const state = document.getElementById("state");
const panel = document.getElementById("panel");
const decoder = new TextDecoder();
let canvasW = 1280, canvasH = 768, last = null, frames = 0, fpsAt = performance.now(), scale = 1, ws = null;

function colour(argb) {
  const a = ((argb >>> 24) & 255) / 255, r = (argb >>> 16) & 255, g = (argb >>> 8) & 255, b = argb & 255;
  return `rgba(${r},${g},${b},${a})`;
}

function fit() {
  const dpr = window.devicePixelRatio || 1;
  const top = document.getElementById("top");
  const s = Math.min(top.clientWidth / canvasW, top.clientHeight / canvasH);
  scale = s;
  canvas.style.width = Math.floor(canvasW * s) + "px";
  canvas.style.height = Math.floor(canvasH * s) + "px";
  canvas.width = Math.floor(canvasW * s * dpr);
  canvas.height = Math.floor(canvasH * s * dpr);
  ctx.setTransform(s * dpr, 0, 0, s * dpr, 0, 0);
  if (last) draw(last);
}

function path(x, y, w, h, r) {
  ctx.beginPath();
  r = Math.max(0, Math.min(r, w / 2, h / 2));
  if (r > 0 && ctx.roundRect) ctx.roundRect(x, y, w, h, r);
  else ctx.rect(x, y, w, h);
}

function draw(buf) {
  const v = new DataView(buf);
  if (v.getUint8(0) !== 0x46 || v.getUint8(1) !== 1) return;
  const w = v.getUint16(2, true), h = v.getUint16(4, true);
  if (w !== canvasW || h !== canvasH) { canvasW = w; canvasH = h; last = buf; fit(); return; }
  const n = v.getUint32(6, true);
  let at = 10;
  ctx.fillStyle = "#000";
  ctx.fillRect(0, 0, canvasW, canvasH);
  for (let i = 0; i < n; ++i) {
    const op = v.getUint8(at), align = v.getUint8(at + 1), style = v.getUint8(at + 2);
    const x = v.getFloat32(at + 4, true), y = v.getFloat32(at + 8, true);
    const cw = v.getFloat32(at + 12, true), ch = v.getFloat32(at + 16, true);
    const radius = v.getFloat32(at + 20, true), stroke = v.getFloat32(at + 24, true);
    const argb = v.getUint32(at + 28, true), len = v.getUint16(at + 32, true);
    at += 34;
    if (op === 0) { ctx.fillStyle = colour(argb); path(x, y, cw, ch, radius); ctx.fill(); }
    else if (op === 1) { ctx.strokeStyle = colour(argb); ctx.lineWidth = stroke; path(x, y, cw, ch, radius); ctx.stroke(); }
    else if (op === 2) {
      const size = SIZES[style] || 20;
      ctx.font = `${WEIGHTS[style] || 400} ${size}px ${FAMILY}`;
      ctx.fillStyle = colour(argb);
      ctx.textAlign = ALIGN[align] || "left";
      ctx.textBaseline = "alphabetic";
      // y is the text's centre line: the baseline sits half the x-height below it (Inter: x-height ≈ 0.55 em).
      ctx.fillText(decoder.decode(new Uint8Array(buf, at, len)), x, y + size * 0.275);
    }
    at += len;
  }
}

// ---- input: one line per event (WebProtocol.h) ----
function send(line) { if (ws && ws.readyState === 1) ws.send(line); }
const press = (c, v) => send(`p ${c} ${v || 0}`);
const release = (c) => send(`r ${c}`);
const turn = (c, d) => send(`t ${c} ${d}`);

// The screen: touch / mouse at canvas lpx.
function point(e) {
  const r = canvas.getBoundingClientRect();
  return [Math.round((e.clientX - r.left) / scale), Math.round((e.clientY - r.top) / scale)];
}
let touching = null;
canvas.addEventListener("pointerdown", (e) => {
  if (touching !== null) return; // one finger on the screen at a time (the unit's touch panel is single-touch)
  touching = e.pointerId;
  canvas.setPointerCapture(e.pointerId);
  const [x, y] = point(e); send(`d ${x} ${y}`);
  e.preventDefault();
});
canvas.addEventListener("pointermove", (e) => {
  if (e.pointerId !== touching) return;
  const [x, y] = point(e); send(`m ${x} ${y}`);
});
const lift = (e) => {
  if (e.pointerId !== touching) return;
  touching = null;
  const [x, y] = point(e); send(`u ${x} ${y}`);
};
canvas.addEventListener("pointerup", lift);
canvas.addEventListener("pointercancel", lift);
canvas.addEventListener("contextmenu", (e) => e.preventDefault());

// The panel. Buttons send press on pointer down, release on up (held as long as the finger / mouse is down).
const lampEls = {};
function button(parent, control, label, opts = {}) {
  const b = document.createElement("button");
  b.textContent = label;
  b.dataset.c = control;
  (lampEls[control] = lampEls[control] || []).push(b);
  if (opts.latch) { // SHIFT: a tap holds it until the next tap (a mouse has one button)
    b.addEventListener("pointerdown", (e) => {
      e.preventDefault();
      if (b.classList.toggle("held")) press(control); else release(control);
    });
  } else {
    let down = false;
    b.addEventListener("pointerdown", (e) => {
      e.preventDefault();
      b.setPointerCapture(e.pointerId);
      down = true;
      b.classList.add("held");
      let v = 0;
      if (opts.velocity) { // pads: the higher on the pad, the harder the hit
        const r = b.getBoundingClientRect();
        v = Math.max(1, Math.min(127, Math.round(127 - 87 * (e.clientY - r.top) / r.height)));
      }
      press(control, v);
    });
    const up = () => { if (!down) return; down = false; b.classList.remove("held"); release(control); };
    b.addEventListener("pointerup", up);
    b.addEventListener("pointercancel", up);
  }
  parent.appendChild(b);
  return b;
}
const pads = document.getElementById("pads");
for (const row of [[13, 14, 15, 16], [9, 10, 11, 12], [5, 6, 7, 8], [1, 2, 3, 4]])
  for (const n of row) button(pads, `pad.${n}`, String(n), { velocity: true });
const keys = document.getElementById("keys");
for (const [c, l, o] of [["shift", "SHIFT", { latch: true }], ["home", "HOME"], ["back", "BACK"], ["sel.push", "SEL PUSH"],
                         ["play", "PLAY"], ["stop", "STOP"], ["rec", "REC"], ["scene", "SCENE"],
                         ["padmode.track", "TRACK"], ["padmode.mute", "MUTE"], ["padmode.slice", "SLICE"], ["padmode.scale", "SCALE"],
                         ["ext.mixer", "MIXER"], ["ext.browse", "BROWSE"], ["ext.utility", "UTILITY"], ["ext.project", "PROJECT"], // lint-ok: the page's JavaScript (control names / the panel's sizes)
                         ["ext.undo", "UNDO"], ["ext.redo", "REDO"], ["ext.copy", "COPY"], ["ext.paste", "PASTE"], // lint-ok: the page's JavaScript (control names / the panel's sizes)
                         ["pattern", "PATTERN"], ["ext.clear", "CLEAR"]]) // lint-ok: the page's JavaScript (control names / the panel's sizes)
  button(keys, c, l, o || {});
const steps = document.getElementById("steps");
for (let n = 1; n <= 16; ++n) button(steps, `step.${n}`, String(n)); // lint-ok: the page's JavaScript (control names / the panel's sizes)
const bars = document.getElementById("bars");
for (let n = 1; n <= 4; ++n) button(bars, `bar.${n}`, `BAR ${n}`);
// Knobs: drag up / down (12 px a detent), the wheel, or ‹ ›.
const knobs = document.getElementById("knobs");
function knob(control, label) {
  const k = document.createElement("div");
  k.className = "knob";
  const dial = document.createElement("div");
  dial.className = "dial";
  const row = document.createElement("div");
  row.className = "row";
  const minus = document.createElement("button"), plus = document.createElement("button");
  minus.textContent = "‹"; plus.textContent = "›";
  minus.addEventListener("pointerdown", (e) => { e.preventDefault(); turn(control, -1); });
  plus.addEventListener("pointerdown", (e) => { e.preventDefault(); turn(control, 1); });
  row.append(minus, plus);
  const span = document.createElement("span");
  span.textContent = label;
  let y0 = null;
  dial.addEventListener("pointerdown", (e) => { e.preventDefault(); dial.setPointerCapture(e.pointerId); y0 = e.clientY; });
  dial.addEventListener("pointermove", (e) => {
    if (y0 === null) return;
    const d = Math.trunc((y0 - e.clientY) / 12);
    if (d !== 0) { turn(control, d); y0 -= d * 12; }
  });
  const end = () => { y0 = null; };
  dial.addEventListener("pointerup", end);
  dial.addEventListener("pointercancel", end);
  dial.addEventListener("wheel", (e) => { e.preventDefault(); turn(control, e.deltaY < 0 ? 1 : -1); }, { passive: false });
  k.append(dial, row, span);
  knobs.appendChild(k);
  return k;
}
for (let n = 1; n <= 6; ++n) knob(`enc.${n}`, `KNOB ${n}`); // lint-ok: the page's JavaScript (control names / the panel's sizes)
knob("sel", "SELECT");

// Lamps: "L name:rrggbb …" from the unit.
function lamps(text) {
  for (const item of text.slice(2).split(" ")) {
    const [name, hex] = item.split(":");
    const els = lampEls[name];
    if (!els) continue;
    const on = hex !== "000000";
    const v = parseInt(hex, 16), bright = 0.3 * (v >> 16) + 0.59 * ((v >> 8) & 255) + 0.11 * (v & 255);
    for (const b of els) {
      b.classList.toggle("lit", on);
      b.style.background = on ? `#${hex}` : "";
      b.style.color = on ? (bright > 140 ? "#000" : "#fff") : ""; // readable on a dim lamp too
    }
  }
}

// The computer keyboard (0.2.2): raw keys to the app, whose key map (KEYBOARD MAP, the classic tracker layout by
// default) turns them into controls — the same keys as a keyboard on the unit or the desktop. Codes: deck
// keyboard/KeyMap.h (printable keys = their lower-case ASCII at the key's place; the named keys below).
const NAMED = { ArrowLeft: 0x10020, ArrowRight: 0x10021, ArrowUp: 0x10022, ArrowDown: 0x10023, Enter: 0x10024,
                NumpadEnter: 0x10024, Escape: 0x10025, Home: 0x10026, Delete: 0x10027, Backspace: 0x10028,
                PageUp: 0x10029, PageDown: 0x1002A, End: 0x1002B, Insert: 0x1002C, Tab: 0x1002D,
                NumpadDivide: 0x1002E, NumpadMultiply: 0x1002F, Space: 32 }; // lint-ok: the page's key codes
const PUNCT = { Minus: "-", Equal: "=", BracketLeft: "[", BracketRight: "]", Semicolon: ";", Quote: "'",
                Backquote: "`", Comma: ",", Period: ".", Slash: "/", Backslash: "\\" };
function keyCode(e) {
  if (NAMED[e.code] !== undefined) return NAMED[e.code];
  const f = /^F([0-9]+)$/.exec(e.code);
  if (f && Number(f[1]) >= 1 && Number(f[1]) <= 12) return 0x10001 + Number(f[1]) - 1; // lint-ok: F1–F12
  if (e.code.startsWith("Key")) return e.code.charCodeAt(3) + 32; // the letter's place, lower case
  if (e.code.startsWith("Digit")) return e.code.charCodeAt(5);
  if (PUNCT[e.code]) return PUNCT[e.code].charCodeAt(0);
  return 0;
}
const MODIFIER_KEYS = ["Shift", "Control", "Alt", "Meta"];
function mods(e) { return (e.shiftKey ? 1 : 0) | (e.ctrlKey ? 2 : 0) | (e.altKey ? 4 : 0) | (e.metaKey ? 8 : 0); }
function keyEvent(e, down) {
  if (MODIFIER_KEYS.includes(e.key)) { send(`k 0 ${mods(e)} ${down ? 1 : 0} 0`); return; }
  const code = keyCode(e);
  if (!code) return;
  if (e.ctrlKey && !e.altKey && (e.key === "r" || e.key === "R" || e.key === "l" || e.key === "L")) return; // reload / address bar stay the browser's
  e.preventDefault();
  send(`k ${code} ${mods(e)} ${down ? 1 : 0} ${e.repeat ? 1 : 0}`);
}
window.addEventListener("keydown", (e) => keyEvent(e, true));
window.addEventListener("keyup", (e) => keyEvent(e, false));
window.addEventListener("blur", () => send("x")); // nothing stays held when the page loses focus

document.getElementById("toggle").addEventListener("click", () => {
  panel.classList.toggle("hidden");
  try { localStorage.setItem("sp16.panel", panel.classList.contains("hidden") ? "0" : "1"); } catch (_) {}
  fit();
});
try { if (localStorage.getItem("sp16.panel") === "0") panel.classList.add("hidden"); } catch (_) {}

function connect() {
  ws = new WebSocket(`ws://${location.host}/ws`);
  ws.binaryType = "arraybuffer";
  ws.onopen = () => { state.textContent = "live"; };
  ws.onmessage = (e) => {
    if (typeof e.data === "string") { if (e.data.startsWith("L")) lamps(e.data); return; }
    last = e.data;
    draw(e.data);
    ++frames;
    const now = performance.now();
    if (now - fpsAt > 1000) { state.textContent = `live · ${frames} fps`; frames = 0; fpsAt = now; }
  };
  ws.onclose = () => { state.textContent = "disconnected — retrying…"; setTimeout(connect, 1000); };
}

window.addEventListener("resize", fit);
fit();
connect();
</script>
</body>
</html>
)PAGE";
} // namespace app::web
