// WEB DISPLAY's page (served at /): a canvas that replays the GUI's frames from /ws (WebProtocol.h's frame message),
// and (0.2.0, Developer 2026-12-12: "full editing on the web gui") sends input back as WebProtocol.h's input lines —
// touch / mouse on the screen, the computer keyboard (the desktop key map, manual desktop/keys), and an
// on-page panel (pads, STEP / BAR, the six knobs, SELECT, transport and the other keys) lit by the unit's lamps.
// One file, no external resources (the unit has no internet, and the page must load from it alone); the logo and
// favicon (0.3.0) come from the same server (/logo.svg, /favicon.svg: WebLogo.h).
// WEB AUDIO (0.7.0): LISTEN plays MAIN — WebRTC set up over the same WebSocket ("rtc …" lines, WebRtcAudio.h), the
// audio on an unreliable data channel, each block scheduled on the audio clock with an adaptive lead (AudioWorklet is
// not offered on plain-http pages); while listening, each screen frame
// waits until the sound of the engine frame it shows comes out of the speakers (the frame message's heard frame).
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
  /* 0.7.0: a bar of its own above the screen (it overlapped the screen's top row): the logo left, the controls in
     the middle, the status right (cut with … when the window is narrow). */
  #bar { flex: 0 0 auto; width: 100%; box-sizing: border-box; display: grid; grid-template-columns: 1fr auto 1fr;
         align-items: center; gap: 12px; padding: 4px 12px; min-height: 32px; }
  #brand { height: 20px; justify-self: start; pointer-events: none; }
  #controls { display: flex; align-items: center; gap: 8px; }
  #state { justify-self: end; min-width: 0; max-width: 100%; font-size: 12px; opacity: .8; white-space: nowrap;
           overflow: hidden; text-overflow: ellipsis; pointer-events: none; }
  @media (max-width: 640px) { /* a phone: logo + controls, the status on a row of its own */
    #bar { grid-template-columns: auto auto; justify-content: space-between; row-gap: 2px; }
    #brand { height: 16px; }
    #state { grid-column: 1 / -1; justify-self: start; }
  }
  #listen { width: 72px; height: 24px; }
  #listen.on { background: #2f5d3a; border-color: #4a8; }
  #vol { width: 90px; }
  button { font: 600 12px system-ui, sans-serif; color: #ddd; background: #222; border: 1px solid #444;
           border-radius: 6px; padding: 0; touch-action: none; cursor: pointer; }
  button.held { outline: 2px solid #fff; }
  #manual { font: 600 12px system-ui, sans-serif; color: #ddd; background: #222; border: 1px solid #444;
            border-radius: 6px; height: 24px; box-sizing: border-box; padding: 0 9px; display: inline-flex;
            align-items: center; text-decoration: none; }
  #manual:hover { border-color: #FFB4A2; color: #FFB4A2; }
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
<div id="bar">
  <img id="brand" src="/logo.svg" alt="SP16 TRACKER">
  <div id="controls">
    <input id="vol" type="range" min="0" max="1" step="0.01" value="0.8" title="Volume">
    <button id="listen" title="Hear MAIN in this browser (WEB AUDIO)">LISTEN</button>
    <button id="toggle" style="width:64px;height:24px">PANEL</button>
    <a id="manual" href="https://adamcathersides.github.io/sp16-tracker/" target="_blank" rel="noopener"
       title="The user manual (opens in a new tab)">MANUAL</a>
  </div>
  <div id="state">connecting…</div>
</div>
<div id="top"><canvas id="screen"></canvas></div>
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
  if (v.getUint8(0) !== 0x46 || v.getUint8(1) !== 2) return;
  const w = v.getUint16(2, true), h = v.getUint16(4, true);
  if (w !== canvasW || h !== canvasH) { canvasW = w; canvasH = h; last = buf; fit(); return; }
  const n = v.getUint32(6, true);
  let at = 18;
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


// ---- WEB AUDIO (0.7.0): MAIN over WebRTC, played by an AudioWorklet; the picture waits for its sound ----
const RATE = 44100;
const listenBtn = document.getElementById("listen"), vol = document.getElementById("vol");
let actx = null, gain = null, pc = null, listening = false, audioNote = "";
let rep = null;            // set once blocks play
const waiting = [];        // screen frames waiting for their sound: {buf, heard, at}
let delayMs = 0;           // how long the last frame waited (the readout)
try { const v = localStorage.getItem("sp16.volume"); if (v !== null) vol.value = v; } catch (_) {}
vol.addEventListener("input", () => {
  if (gain) gain.gain.value = Number(vol.value);
  try { localStorage.setItem("sp16.volume", vol.value); } catch (_) {}
});

// The player: each message becomes an AudioBuffer started at an exact time on the audio clock (AudioWorklet is
// only offered on secure pages, and this page is plain http on the LAN). The blocks follow each other sample-exact;
// a lost block's slot stays silent (the frame stamps place every block); the start lead is the buffer (15 ms, + 10 ms
// after a dropout, − 2 ms after a calm 10 s); the unit's clock drift is followed by a tiny playback-rate trim.
let lead = 0.015, calmSince = 0, drops = 0;
let anchor = null;         // the last block scheduled: {frame, time, rate} (engine frame `frame` starts at `time`)
const MIN_LEAD = 0.008, MAX_LEAD = 0.2;

function playBlock(frame, pcm) {
  if (!actx) return;
  const n = pcm.length >> 1, now = actx.currentTime;
  let time;
  if (anchor) {
    const gap = frame - (anchor.frame + anchor.frames);
    if (gap < 0) return;                                      // late or twice: already played over
    time = anchor.time + (anchor.frames + gap) / (RATE * anchor.rate);
  }
  if (!anchor || time < now + 0.002 || frame - anchor.frame > RATE * 2) {
    if (anchor) {                                             // ran dry (or a long gap): start again, a bigger buffer
      ++drops; lead = Math.min(MAX_LEAD, lead + 0.01); calmSince = now;
    }
    time = now + lead;
  }
  // Drift: keep the lead near its target by playing up to 0.2 % faster or slower (inaudible).
  const ahead = time - now;
  const rate = Math.min(1.002, Math.max(0.998, 1 + (ahead - lead) * 0.05));
  if (now - calmSince > 10 && lead > MIN_LEAD) { lead = Math.max(MIN_LEAD, lead - 0.002); calmSince = now; }
  const buf = actx.createBuffer(2, n, RATE);
  const l = buf.getChannelData(0), r = buf.getChannelData(1);
  for (let i = 0; i < n; ++i) { l[i] = pcm[2 * i] / 32768; r[i] = pcm[2 * i + 1] / 32768; }
  const src = actx.createBufferSource();
  src.buffer = buf; src.playbackRate.value = rate; src.connect(gain);
  src.start(time);
  anchor = { frame, frames: n, time, rate };
  rep = { started: true };
}

// The engine frame coming out of the speakers now (−1: not known yet).
function heardNow() {
  if (!actx || !anchor) return -1;
  const ts = actx.getOutputTimestamp ? actx.getOutputTimestamp() : null;
  const audible = ts && ts.contextTime > 0 ? ts.contextTime : actx.currentTime - (actx.outputLatency || 0);
  return anchor.frame + (audible - anchor.time) * RATE * anchor.rate;
}

async function startListening() {
  if (listening) return;
  listening = true;
  listenBtn.textContent = "STOP"; listenBtn.classList.add("on");
  audioNote = "audio: connecting…";
  try {
    actx = new AudioContext({ sampleRate: RATE, latencyHint: "interactive" });
    gain = actx.createGain(); gain.gain.value = Number(vol.value);
    gain.connect(actx.destination);
    anchor = null; lead = 0.015; drops = 0; calmSince = actx.currentTime;
    await actx.resume();
    send("rtc listen");
  } catch (err) { stopListening("audio: " + err); }
}

function stopListening(note) {
  if (!listening) return;
  listening = false;
  send("rtc stop");
  if (pc) { pc.close(); pc = null; }
  if (actx) { actx.close(); actx = null; gain = null; }
  rep = null; anchor = null;
  listenBtn.textContent = "LISTEN"; listenBtn.classList.remove("on");
  audioNote = note || "";
  if (waiting.length) { draw(waiting[waiting.length - 1].buf); last = waiting[waiting.length - 1].buf; waiting.length = 0; }
}

listenBtn.addEventListener("click", () => { if (listening) stopListening(); else startListening(); });
// ?listen=1: start at once (tests; a normal browser still wants a click before it plays sound).
if (new URLSearchParams(location.search).get("listen")) setTimeout(startListening, 1000);

async function onOffer(sdp) {
  if (!listening) return;
  if (pc) pc.close();
  pc = new RTCPeerConnection({ iceServers: [] });
  pc.onconnectionstatechange = () => {
    if (pc && pc.connectionState === "failed") stopListening("audio: the connection failed");
  };
  pc.ondatachannel = (e) => {
    const dc = e.channel;
    dc.binaryType = "arraybuffer";
    dc.onopen = () => { audioNote = "audio: on"; };
    dc.onmessage = (m) => {
      const v = new DataView(m.data);
      if (m.data.byteLength < 16 || v.getUint8(0) !== 0x41 || v.getUint8(1) !== 1 || !actx) return; // lint-ok: the audio message's 16-byte header
      const frames = v.getUint16(2, true);
      const frame = v.getUint32(8, true) + v.getUint32(12, true) * 4294967296;
      playBlock(frame, new Int16Array(m.data, 16, frames * 2));
    };
  };
  await pc.setRemoteDescription({ type: "offer", sdp });
  await pc.setLocalDescription(await pc.createAnswer());
  await new Promise((done) => {          // the answer with every candidate in it (the unit does not trickle)
    if (pc.iceGatheringState === "complete") return done();
    pc.onicegatheringstatechange = () => { if (pc && pc.iceGatheringState === "complete") done(); };
    setTimeout(done, 1500);
  });
  if (pc) send("rtc answer\n" + pc.localDescription.sdp);
}

function onSignal(text) {
  if (text.startsWith("rtc offer\n")) onOffer(text.slice(10)).catch((err) => stopListening("audio: " + err));
  else if (text.startsWith("rtc off")) stopListening("audio: " + (text.slice(8) || "off"));
}

// A screen frame: drawn now, or (listening) when its sound plays.
function frameIn(buf) {
  const v = new DataView(buf);
  const heard = v.byteLength >= 18 && v.getUint8(1) === 2
    ? v.getUint32(10, true) + v.getInt32(14, true) * 4294967296 : -1;
  if (listening && heard >= 0 && heardNow() >= 0) { waiting.push({ buf, heard, at: performance.now() }); return; }
  last = buf; draw(buf); delayMs = 0;
}
(function pump() {
  if (waiting.length) {
    const now = heardNow(), t = performance.now();
    let pick = -1;
    for (let i = 0; i < waiting.length; ++i)
      if (now < 0 || waiting[i].heard <= now + 0.01 * RATE || t - waiting[i].at > 1000) pick = i;
    if (pick >= 0) {
      const f = waiting[pick];
      delayMs = t - f.at; last = f.buf; draw(f.buf);
      waiting.splice(0, pick + 1);
    }
  }
  requestAnimationFrame(pump);
})();

setInterval(() => {
  if (!listening || !anchor || !actx) return;
  const out = ((actx.outputLatency || 0) + (actx.baseLatency || 0)) * 1000;
  // Short (the bar's right column): buffer + the browser's output delay, dropouts, how long the picture waits.
  audioNote = `audio ${Math.round(lead * 1000)}+${Math.round(out)} ms · ${drops} drops · picture +${Math.round(delayMs)} ms`;
  state.title = `audio: buffer ${Math.round(lead * 1000)} ms, the browser's output ${Math.round(out)} ms, ` +
                `${drops} dropouts; the picture waits ${Math.round(delayMs)} ms for its sound`;
}, 500);
setInterval(() => { if (listening && rep) send("rtc stats " + audioNote); }, 5000);

function connect() {
  ws = new WebSocket(`ws://${location.host}/ws`);
  ws.binaryType = "arraybuffer";
  ws.onopen = () => { state.textContent = "live"; };
  ws.onmessage = (e) => {
    if (typeof e.data === "string") {
      if (e.data.startsWith("L")) lamps(e.data);
      else if (e.data.startsWith("rtc ")) onSignal(e.data);
      return;
    }
    frameIn(e.data);
    ++frames;
    const now = performance.now();
    if (now - fpsAt > 1000) {
      state.textContent = `live · ${frames} fps` + (audioNote ? ` · ${audioNote}` : "");
      frames = 0; fpsAt = now;
    }
  };
  ws.onclose = () => {
    stopListening("");
    state.textContent = "disconnected — retrying…"; setTimeout(connect, 1000);
  };
}

window.addEventListener("resize", fit);
fit();
connect();
</script>
</body>
</html>
)PAGE";
} // namespace app::web
