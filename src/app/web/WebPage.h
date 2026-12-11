// WEB DISPLAY's page (served at /): a canvas that replays the GUI's frames from /ws (WebProtocol.h's frame message).
// One file, no external resources (the unit has no internet, and the page must load from it alone).
#pragma once

#include <string_view>

namespace app::web
{
inline constexpr std::string_view kPage = R"PAGE(<!doctype html>
<html lang="en">
<head>
<meta charset="utf-8">
<meta name="viewport" content="width=device-width, initial-scale=1">
<title>SP-16 tracker</title>
<style>
  html, body { margin: 0; height: 100%; background: #000; color: #bbb; font-family: system-ui, sans-serif; }
  body { display: flex; align-items: center; justify-content: center; overflow: hidden; }
  canvas { display: block; background: #000; }
  #state { position: fixed; left: 12px; bottom: 10px; font-size: 13px; opacity: .8; }
</style>
</head>
<body>
<canvas id="screen"></canvas>
<div id="state">connecting…</div>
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
const decoder = new TextDecoder();
let canvasW = 1280, canvasH = 768, last = null, frames = 0, fpsAt = performance.now();

function colour(argb) {
  const a = ((argb >>> 24) & 255) / 255, r = (argb >>> 16) & 255, g = (argb >>> 8) & 255, b = argb & 255;
  return `rgba(${r},${g},${b},${a})`;
}

function fit() {
  const dpr = window.devicePixelRatio || 1;
  const s = Math.min(window.innerWidth / canvasW, window.innerHeight / canvasH);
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

function connect() {
  const ws = new WebSocket(`ws://${location.host}/ws`);
  ws.binaryType = "arraybuffer";
  ws.onopen = () => { state.textContent = "live"; };
  ws.onmessage = (e) => {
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
