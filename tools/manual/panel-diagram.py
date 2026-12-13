#!/usr/bin/env python3
"""Draws the SP-16's top panel as SVG diagrams for the manual (site/src/assets/panel/).

The layout is traced from a product photo of the unit (positions in its 1600 px wide frame); no maker's logos are
drawn. Colours are the logo's palette (src/gui/widgets/Logo.cpp). Writes:
  overview.svg         the whole panel with numbered callouts (the numbers match unit/panel.mdx)
  <area>.svg           one area of the panel, cropped, the rest dimmed, each control labelled with what it does
Run: python3 tools/manual/panel-diagram.py
"""
from __future__ import annotations

import os
from dataclasses import dataclass, field
from html import escape

OUT = os.path.join(os.path.dirname(__file__), '..', '..', 'site', 'src', 'assets', 'panel')

INK = '#1E1F2E'
BODY = '#23243a'
EDGE = '#3a3c55'
CTRL = '#2e3048'
CTRL_EDGE = '#6b6982'
SILK = '#c4c1d2'
CREAM = '#F6F1E7'
PEACH = '#FFB4A2'
MINT = '#A8E6CF'
LAV = '#CDB4DB'
SKY = '#A2D2FF'
FONT = "Inter, 'Helvetica Neue', Arial, sans-serif"

# Pad tints, bottom row first (pad 1 bottom left), soft versions of the palette.
PAD_TINTS = [PEACH, '#FFD3A2', '#FFE7A2', '#F3F0A6', '#E2F2A6', '#C6EDB0', MINT, '#A8E6DF',
             '#A8E0F0', SKY, '#B4C4FF', '#C0B4F0', LAV, '#E6B4E0', '#F0B4D0', '#FFB4C4']
STEP_TINTS = [PEACH, MINT, SKY, LAV] * 4


@dataclass
class Shape:
    id: str
    group: str
    svg: str


@dataclass
class Panel:
    shapes: list[Shape] = field(default_factory=list)

    def add(self, id_: str, group: str, svg: str) -> None:
        self.shapes.append(Shape(id_, group, svg))


def text(x, y, s, size=13, fill=SILK, anchor='middle', weight=600, extra=''):
    return (f'<text x="{x}" y="{y}" font-family="{FONT}" font-size="{size}" font-weight="{weight}" '
            f'fill="{fill}" text-anchor="{anchor}" {extra}>{escape(s)}</text>')


def knob(cx, cy, r, label=None, label_y=None, big=False):
    s = f'<circle cx="{cx}" cy="{cy}" r="{r + 4}" fill="none" stroke="{CTRL_EDGE}" stroke-width="1.5" stroke-dasharray="2 5"/>' if big else ''
    s += (f'<circle cx="{cx}" cy="{cy}" r="{r}" fill="{CTRL}" stroke="{CTRL_EDGE}" stroke-width="2"/>'
          f'<circle cx="{cx}" cy="{cy}" r="{r * 0.62}" fill="#26273c" stroke="#45475e"/>'
          f'<line x1="{cx}" y1="{cy - r * 0.62}" x2="{cx}" y2="{cy - r * 0.2}" stroke="{CREAM}" stroke-width="3" stroke-linecap="round"/>')
    if label:
        s += text(cx, label_y if label_y is not None else cy + r + 18, label, 12)
    return s


def button(x, y, w, h, label=None, ring=CTRL_EDGE, fill='#16172a', tc=CREAM, size=13, rx=4):
    s = f'<rect x="{x}" y="{y}" width="{w}" height="{h}" rx="{rx}" fill="{fill}" stroke="{ring}" stroke-width="2.5"/>'
    if label:
        s += text(x + w / 2, y + h / 2 + size * 0.36, label, size, tc, weight=700)
    return s


def screen_png() -> str:
    """The TRACKER as the firmware draws it (the manual's own screenshot), shrunk, as a data URI."""
    import base64, subprocess
    src = os.path.join(OUT, '..', 'shots', 'tracker-playing.png')
    png = subprocess.run(['convert', src, '-resize', '640x', '-strip', 'png:-'], check=True, capture_output=True).stdout
    return 'data:image/png;base64,' + base64.b64encode(png).decode()


def build() -> Panel:
    p = Panel()
    # The unit's body.
    p.add('body', 'base', f'<rect x="5" y="35" width="1360" height="775" rx="14" fill="{BODY}" stroke="{EDGE}" stroke-width="3"/>'
          f'<rect x="5" y="760" width="1360" height="50" rx="0" fill="#1c1d30"/>')

    # 1 MAIN OUT
    p.add('mainout', 'top', text(110, 80, 'MAIN OUT', 12) + knob(110, 113, 26))
    # 2 Analog filter
    f = f'<rect x="186" y="75" width="452" height="82" rx="3" fill="none" stroke="{SILK}" stroke-width="1.5"/>'
    f += f'<rect x="318" y="68" width="74" height="14" fill="{BODY}"/>' + text(355, 80, 'LOW PASS', 12)
    f += f'<rect x="555" y="68" width="68" height="14" fill="{BODY}"/>' + text(589, 80, 'HIGH PASS', 12)
    f += f'<line x1="532" y1="90" x2="532" y2="145" stroke="{SILK}" stroke-width="1.5"/>'
    f += knob(233, 113, 22, 'DRIVE', 152) + knob(352, 113, 24, 'CUTOFF', 152)
    f += knob(471, 113, 22, 'RESONANCE', 152) + knob(591, 113, 24, 'CUTOFF', 152)
    f += f'<rect x="284" y="109" width="18" height="5" rx="1" fill="#E8B04A"/>' + text(293, 131, 'OVER', 11)
    p.add('filter', 'top', f)
    p.add('active', 'top', f'<circle cx="667" cy="114" r="12" fill="#16172a" stroke="{CTRL_EDGE}" stroke-width="2.5"/>'
          f'<circle cx="667" cy="114" r="5" fill="#E86A5A"/>' + text(667, 152, 'ACTIVE', 12))
    # 3 USB STOP + the stick's port
    p.add('usb', 'top', text(1160, 87, 'USB STOP', 12) +
          f'<circle cx="1161" cy="114" r="15" fill="#16172a" stroke="{CTRL_EDGE}" stroke-width="2.5"/>'
          f'<circle cx="1161" cy="114" r="6" fill="#E86A5A"/>' +
          f'<rect x="1243" y="88" width="57" height="72" rx="3" fill="#121322" stroke="{CTRL_EDGE}" stroke-width="2"/>'
          f'<rect x="1257" y="148" width="30" height="5" rx="1" fill="{MINT}"/>' + text(1272, 76, 'USB', 11))
    # 4 Screen
    p.add('screen', 'screen', f'<rect x="697" y="168" width="499" height="300" rx="8" fill="#121322" stroke="{EDGE}" stroke-width="3"/>'
          f'<image x="712" y="177" width="471" height="282" preserveAspectRatio="none" href="{screen_png()}"/>')
    # 5 BACK, 6 HOME
    p.add('back', 'nav', text(1250, 191, '⮌ BACK', 12) + button(1228, 203, 42, 22, rx=11))
    p.add('home', 'nav', text(1306, 191, 'HOME', 12) + f'<circle cx="1306" cy="214" r="12" fill="#16172a" stroke="{CTRL_EDGE}" stroke-width="2.5"/>')
    # 7 SELECT
    p.add('select', 'nav', knob(1272, 320, 44, big=True))
    # 8 Knobs 1–6
    for i, x in enumerate([738, 821, 904, 987, 1070, 1153]):
        p.add(f'knob{i + 1}', 'knobs', knob(x, 517, 27))
    p.add('model', 'base', text(1272, 508, 'SP-16', 22, CREAM, weight=700))
    # 9 Touch strip
    s = f'<rect x="73" y="172" width="74" height="452" rx="6" fill="#16172a" stroke="{EDGE}" stroke-width="2"/>'
    s += button(85, 186, 50, 24, 'MODE', size=12)
    for k, name in enumerate(['PITCH', 'REPEAT', 'USER1', 'USER2']):
        s += text(110, 244 + k * 18, name, 11, MINT)
    s += button(85, 322, 50, 26, 'HOLD', ring=CREAM, size=12)
    s += f'<rect x="80" y="367" width="62" height="250" rx="4" fill="#121322" stroke="#45475e" stroke-width="2"/>'
    s += ''.join(f'<rect x="127" y="{382 + k * 29}" width="5" height="22" rx="1" fill="{SKY}" opacity="0.85"/>' for k in range(8))
    p.add('strip', 'strip', s)
    # 10 Pads
    cols = [(186, 282), (304, 401), (423, 520), (541, 638)]
    rows = [(467, 543), (370, 446), (273, 349), (177, 252)]  # pad 1 row (bottom) first
    for r, (y0, y1) in enumerate(rows):
        for c, (x0, x1) in enumerate(cols):
            n = r * 4 + c + 1
            p.add(f'pad{n}', 'pads', text(x0 + 4, y0 - 6, str(n), 12, SILK, 'start') +
                  f'<rect x="{x0}" y="{y0}" width="{x1 - x0}" height="{y1 - y0}" rx="6" fill="{PAD_TINTS[n - 1]}" opacity="0.88"/>')
    # 11 Pad mode keys
    for (x0, x1), name in zip(cols, ['TRACK', 'MUTE', 'SLICE', 'SCALE']):
        p.add(f'mode-{name.lower()}', 'padmodes', button(x0, 575, x1 - x0, 27, name, ring=CREAM))
    # 12 SHIFT
    p.add('shift', 'knobs', button(709, 578, 60, 22, 'SHIFT', ring='#8a8ca3', fill='#3a3c55', size=12))
    # 13 Transport
    p.add('rec', 'transport', button(829, 575, 62, 27, ring='#E8505A') + f'<circle cx="860" cy="588.5" r="6" fill="#E8505A"/>')
    p.add('stop', 'transport', button(915, 575, 62, 27, ring=CREAM) + f'<rect x="940" y="582" width="12" height="13" fill="{CREAM}"/>')
    p.add('play', 'transport', button(1002, 575, 62, 27, ring='#5DBB6A') + '<path d="M1027 581 L1042 588.5 L1027 596 Z" fill="#5DBB6A"/>')
    # 14 SCENE, 15 PATTERN
    p.add('scene', 'scene', button(1124, 575, 62, 27, 'SCENE', ring=CREAM))
    p.add('pattern', 'pattern', button(1241, 575, 62, 27, 'PATTERN', ring=CREAM, size=12) +
          f'<rect x="1241" y="609" width="62" height="15" fill="#d9d5e3"/>' + text(1272, 621, 'LENGTH', 10, INK))
    # 16 STEP keys
    for k, x in enumerate([98, 161, 224, 287, 350, 413, 476, 538, 601, 664, 727, 789, 852, 915, 978, 1040]):
        lbl = str(k + 1)
        box = f'<rect x="{x - 21}" y="{641}" width="42" height="15" fill="none" stroke="{SILK}" stroke-width="1.2"/>' if k % 4 == 0 else ''
        p.add(f'step{k + 1}', 'steps', box + text(x, 653, lbl, 12) +
              f'<rect x="{x - 21}" y="665" width="42" height="75" rx="4" fill="{STEP_TINTS[k]}" opacity="0.55" stroke="#45475e" stroke-width="2"/>')
    # 17 BAR keys
    for k, x in enumerate([1140, 1189, 1237, 1286]):
        p.add(f'bar{k + 1}', 'bars', text(x, 655, str(k + 1), 12) +
              f'<rect x="{x - 16}" y="664" width="32" height="5" rx="1" fill="{MINT}"/>'
              f'<rect x="{x - 18}" y="685" width="36" height="55" rx="4" fill="{SKY}" opacity="0.6" stroke="#45475e" stroke-width="2"/>')
    return p


def badge(x, y, n):
    return (f'<circle cx="{x}" cy="{y}" r="15" fill="{PEACH}" stroke="{INK}" stroke-width="3"/>'
            + text(x, y + 5.5, str(n), 15, INK, weight=800))


# The overview's numbers (unit/panel.mdx's table uses the same).
OVERVIEW = [
    (1, 'mainout', 152, 113), (2, 'filter', 186, 62), (3, 'usb', 1205, 114), (4, 'screen', 712, 187),
    (5, 'back', 1228, 240), (6, 'home', 1330, 236), (7, 'select', 1318, 280), (8, 'knobs', 700, 517),
    (9, 'strip', 60, 395), (10, 'pads', 655, 260), (11, 'padmodes', 172, 589), (12, 'shift', 739, 618),
    (13, 'transport', 946, 618), (14, 'scene', 1155, 618), (15, 'pattern', 1320, 589), (16, 'steps', 60, 702),
    (17, 'bars', 1213, 760),
]


def render(p: Panel, view, focus: set[str] | None, notes, path):
    x, y, w, h = view
    out = [f'<svg xmlns="http://www.w3.org/2000/svg" viewBox="{x} {y} {w} {h}" role="img" font-family="{FONT}">',
           f'<rect x="{x}" y="{y}" width="{w}" height="{h}" rx="18" fill="{INK}"/>']
    for s in p.shapes:
        dim = focus is not None and s.group not in focus and s.group != 'base'
        out.append(f'<g opacity="{0.22 if dim else 1}">{s.svg}</g>')
    out.extend(notes)
    out.append('</svg>')
    with open(path, 'w') as fh:
        fh.write('\n'.join(out) + '\n')


def callout(tx, ty, lx, ly, title, body='', anchor='start', colour=PEACH, k=1.0):
    """A dot on the control (tx, ty) and a line to a label block whose title baseline starts at (lx, ly).

    The line meets the block on the side facing the control: under it, over it, or beside its title, so it never
    crosses the text. anchor = the text's alignment at lx ('start': text to the right of lx, 'end': to the left)."""
    lines = body.split('\n') if body else []
    top, bottom = ly - 19 * k, ly + 8 * k + 18 * k * len(lines)
    if ty > bottom + 10:
        ex, ey = lx, bottom
    elif ty < top - 10:
        ex, ey = lx, top
    else:
        ex, ey = lx, ly - 6
    dx = {'start': 8, 'end': -8, 'middle': 0}[anchor] if ey == ly - 6 else 0
    s = (f'<circle cx="{tx}" cy="{ty}" r="5" fill="{colour}"/>'
         f'<polyline points="{tx},{ty} {ex},{ey}" fill="none" stroke="{colour}" stroke-width="2"/>')
    if ey != ly - 6:
        s += f'<circle cx="{ex}" cy="{ey}" r="2.5" fill="{colour}"/>'
    s += text(lx + dx, ly, title, 17 * k, colour, anchor, 800)
    for n, line in enumerate(lines):
        s += text(lx + dx, ly + (20 + n * 18) * k, line, 14.5 * k, CREAM, anchor, 500)
    return s


def main():
    os.makedirs(OUT, exist_ok=True)
    p = build()

    notes = []
    for n, target, bx, by in OVERVIEW:
        notes.append(badge(bx, by, n))
    render(p, (-10, 20, 1395, 805), None, notes, os.path.join(OUT, 'overview.svg'))

    # Top row: MAIN OUT, the analog filter, USB STOP. Labels in two rows above the panel.
    render(p, (20, -175, 1330, 345), {'top'}, [
        callout(110, 113, 45, -130, 'MAIN OUT', 'Main output level\n(not the phones)'),
        callout(233, 113, 215, -40, 'DRIVE', 'Filter drive'),
        callout(352, 113, 345, -130, 'LOW PASS CUTOFF', 'The analog low-pass\nfilter on the master'),
        callout(471, 113, 470, -40, 'RESONANCE', 'Low-pass resonance'),
        callout(591, 113, 620, -130, 'HIGH PASS CUTOFF', 'The analog high-pass'),
        callout(667, 114, 760, -40, 'ACTIVE', 'Filter on / off'),
        callout(1161, 114, 1020, -130, 'USB STOP', 'Hold to eject\nthe stick safely'),
    ], os.path.join(OUT, 'top.svg'))

    # Screen side: BACK, HOME, SELECT, knobs, SHIFT. Labels in a column on the right.
    render(p, (640, 150, 1000, 520), {'nav', 'knobs', 'screen'}, [
        callout(1249, 214, 1395, 190, 'BACK', 'One screen back'),
        callout(1306, 214, 1395, 250, 'HOME', 'TRACKER ↔ LIVE\nSHIFT + HOME = UTILITY'),
        callout(1316, 320, 1395, 335, 'SELECT', 'Turn: move, rows\nPush: choose'),
        callout(1153, 517, 1395, 470, 'KNOBS 1–6', 'What they do is named\non the screen\'s bottom row'),
        callout(739, 589, 1395, 585, 'SHIFT', 'Hold for the second\nfunction of a key or knob'),
        callout(1100, 380, 1395, 100 + 300, '', ''),
    ][:-1] + [f'<rect x="842" y="291" width="210" height="58" rx="8" fill="{INK}" opacity="0.85"/>',
              text(947, 316, 'TOUCH SCREEN', 20, CREAM, weight=800),
              text(947, 338, 'tap buttons, tabs, rows', 14, CREAM, weight=500)],
        os.path.join(OUT, 'screen-side.svg'))

    # Pads, pad modes, touch strip. Strip labels on the left, pad labels on the right.
    render(p, (-300, 150, 1260, 500), {'pads', 'padmodes', 'strip'}, [
        callout(85, 198, 40, 205, 'MODE', 'Touch strip mode:\nPITCH · REPEAT\nUSER1 · USER2', 'end', LAV),
        callout(85, 335, 40, 335, 'HOLD', 'Keep the strip\'s\nposition', 'end', LAV),
        callout(80, 490, 40, 470, 'TOUCH STRIP', 'Slide to play\nthe strip mode', 'end', LAV),
        callout(638, 505, 680, 400, 'PADS 1–16', 'TRACKER: play the selected\ninstrument (pad 1 = C)\nLIVE: the kit or keys\nPad 1 = bottom left'),
        callout(638, 589, 680, 580, 'PAD MODE KEYS', 'TRACK · MUTE · SLICE · SCALE\nchange what the pads play', 'start', MINT),
    ], os.path.join(OUT, 'pads.svg'))

    # Transport, SCENE, PATTERN. Labels under the keys.
    render(p, (690, 540, 740, 220), {'transport', 'scene', 'pattern'}, [
        callout(860, 588, 775, 665, 'REC', 'EDIT on / off\nSHIFT: FOLLOW', 'middle'),
        callout(946, 588, 915, 665, 'STOP', 'Silences\nevery track', 'middle'),
        callout(1033, 588, 1050, 665, 'PLAY', 'Start\nthe song', 'middle', MINT),
        callout(1155, 588, 1190, 665, 'SCENE', 'Open / close\nthe POOL', 'middle'),
        callout(1272, 600, 1340, 665, 'PATTERN', 'Not used', 'middle', LAV),
    ], os.path.join(OUT, 'transport.svg'))

    # STEP and BAR keys. Labels under the keys, larger: the view is wide.
    render(p, (30, 600, 1320, 390), {'steps', 'bars'}, [
        callout(98, 740, 60, 820, 'STEP 1–16', 'Pick pool slot 1–16\nof the page\nOn LIVE: queue a pattern', k=1.6),
        callout(538, 740, 500, 820, 'LAMPS', 'White: selected slot\nAmber: a sample · Blue: a plug-in\nOff: empty', 'start', LAV, k=1.6),
        callout(1189, 740, 1040, 820, 'BAR 1–4', 'Pool page\n01–16 … 49–64\nOn LIVE: the bank', 'start', MINT, k=1.6),
    ], os.path.join(OUT, 'steps.svg'))
    print('wrote', sorted(os.listdir(OUT)))


if __name__ == '__main__':
    main()
