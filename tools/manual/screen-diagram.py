#!/usr/bin/env python3
"""Annotated screen pictures for the manual (site/src/assets/panel/), drawn over the firmware's own TRACKER render
(site/src/assets/shots/tracker.png, 1280 × 768 = the 640 × 384 screen at 2×). Writes:
  screen-areas.svg   the TRACKER with its areas outlined and numbered (unit/screen.mdx uses the same numbers)
  cell.svg           one cell zoomed in, each field named
Run after scripts/manual-shots.sh: python3 tools/manual/screen-diagram.py
"""
import base64
import os
from html import escape

HERE = os.path.dirname(__file__)
SHOTS = os.path.join(HERE, '..', '..', 'site', 'src', 'assets', 'shots')
OUT = os.path.join(HERE, '..', '..', 'site', 'src', 'assets', 'panel')
INK, PEACH, MINT, LAV, SKY, CREAM = '#1E1F2E', '#FFB4A2', '#A8E6CF', '#CDB4DB', '#A2D2FF', '#F6F1E7'
FONT = "Inter, 'Helvetica Neue', Arial, sans-serif"


def png_uri(name):
    with open(os.path.join(SHOTS, name), 'rb') as fh:
        return 'data:image/png;base64,' + base64.b64encode(fh.read()).decode()


def text(x, y, s, size, fill, anchor='start', weight=700):
    return (f'<text x="{x}" y="{y}" font-family="{FONT}" font-size="{size}" font-weight="{weight}" fill="{fill}" '
            f'text-anchor="{anchor}">{escape(s)}</text>')


def badge(x, y, n):
    return (f'<circle cx="{x}" cy="{y}" r="19" fill="{PEACH}" stroke="{INK}" stroke-width="4"/>'
            + text(x, y + 7, str(n), 20, INK, 'middle', 800))


# (number, x, y, w, h, badge x, badge y) in the 1280 × 768 render.
AREAS = [
    (1, 2, 2, 1276, 38, 200, 20),
    (2, 16, 52, 96, 72, 26, 52),
    (3, 120, 52, 256, 72, 130, 52),
    (4, 384, 52, 192, 72, 394, 52),
    (5, 584, 52, 160, 72, 594, 52),
    (6, 752, 50, 514, 76, 1240, 52),
    (7, 18, 152, 1244, 28, 1240, 166),
    (8, 18, 180, 1244, 424, 1240, 400),
    (9, 18, 604, 1244, 28, 700, 618),
    (10, 2, 648, 1276, 118, 1240, 664),
]


def screen_areas():
    m = 24
    out = [f'<svg xmlns="http://www.w3.org/2000/svg" viewBox="{-m} {-m} {1280 + 2 * m} {768 + 2 * m}" role="img">',
           f'<rect x="{-m}" y="{-m}" width="{1280 + 2 * m}" height="{768 + 2 * m}" rx="22" fill="{INK}"/>',
           f'<image x="0" y="0" width="1280" height="768" href="{png_uri("tracker.png")}"/>']
    for n, x, y, w, h, bx, by in AREAS:
        out.append(f'<rect x="{x}" y="{y}" width="{w}" height="{h}" rx="6" fill="none" stroke="{PEACH}" '
                   f'stroke-width="3" stroke-dasharray="10 6"/>')
    for n, x, y, w, h, bx, by in AREAS:
        out.append(badge(bx, by, n))
    out.append('</svg>')
    with open(os.path.join(OUT, 'screen-areas.svg'), 'w') as fh:
        fh.write('\n'.join(out) + '\n')


# One cell of track 01, row 00: C-4 01 7F .. ...  (x ranges in the render)
FIELDS = [
    ('NOTE', 'C-4 · OFF · CUT', 56, 92, PEACH),
    ('INS', 'instrument 01–64', 95, 116, SKY),
    ('VEL', 'velocity 01–7F', 118, 140, MINT),
    ('VOL', 'track volume 00–80', 145, 165, LAV),
    ('FX', 'Sxx · Wxx · Zxx', 170, 196, CREAM),
]


def cell():
    # Crop x 20–240, y 150–212 of the render, drawn 4× in a frame with labels above and below.
    cx, cy, cw, ch, k = 20, 152, 220, 56, 4
    W, H = cw * k, ch * k + 260
    top = 130
    out = [f'<svg xmlns="http://www.w3.org/2000/svg" viewBox="0 0 {W} {H}" role="img">',
           f'<rect width="{W}" height="{H}" rx="22" fill="{INK}"/>',
           f'<svg x="0" y="{top}" width="{W}" height="{ch * k}" viewBox="{cx} {cy} {cw} {ch}">'
           f'<image x="0" y="0" width="1280" height="768" href="{png_uri("tracker.png")}"/></svg>']
    for i, (name, desc, x0, x1, col) in enumerate(FIELDS):
        sx0, sx1 = (x0 - cx) * k, (x1 - cx) * k
        y0 = top + (181 - cy) * k
        y1 = top + (198 - cy) * k
        out.append(f'<rect x="{sx0}" y="{y0 - 4}" width="{sx1 - sx0}" height="{y1 - y0 + 8}" rx="6" fill="none" '
                   f'stroke="{col}" stroke-width="3"/>')
        mid = (sx0 + sx1) / 2
        if i % 2 == 0:  # labels alternate above and below so they never collide
            ly = 58
            out.append(f'<line x1="{mid}" y1="{ly + 34}" x2="{mid}" y2="{y0 - 6}" stroke="{col}" stroke-width="2.5"/>')
            out.append(text(mid, ly, name, 26, col, 'middle', 800))
            out.append(text(mid, ly + 26, desc, 17, CREAM, 'middle', 500))
        else:
            ly = top + ch * k + 62
            out.append(f'<line x1="{mid}" y1="{y1 + 6}" x2="{mid}" y2="{ly - 26}" stroke="{col}" stroke-width="2.5"/>')
            out.append(text(mid, ly, name, 26, col, 'middle', 800))
            out.append(text(mid, ly + 26, desc, 17, CREAM, 'middle', 500))
    out.append('</svg>')
    with open(os.path.join(OUT, 'cell.svg'), 'w') as fh:
        fh.write('\n'.join(out) + '\n')


if __name__ == '__main__':
    os.makedirs(OUT, exist_ok=True)
    screen_areas()
    cell()
    print('wrote screen-areas.svg, cell.svg')
