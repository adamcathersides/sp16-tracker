#!/usr/bin/env python3
"""The SP16 TRACKER logo files, from the art in src/gui/widgets/Logo.cpp (the single source: the app draws the same
rows). Writes the SVG masters and, with rsvg-convert on the PATH, the PNGs:

  assets/logo/sp16-tracker.svg          the full logo for dark backgrounds (transparent around it)
  assets/logo/sp16-tracker-light.svg    the full logo for light backgrounds
  assets/logo/sp16-tracker-mono.svg     one colour (currentColor; dim parts at 40 %), for print / embossing
  assets/logo/sp16-tracker-icon.svg     the square icon
  assets/logo/png/…                     PNG renders of the above (icon 16–512, logos at 4× and 8×)
  resources/icons/app-icon.png          512 × 512 icon: the boot menu's app-info note (shrunk to 128) and the AppDir
  docs/assets/images/logo*.png, docs/favicon.ico, docs/assets/images/favicon.svg   the manual (GitHub Pages)
  src/app/web/WebLogo.h                 the web display's favicon and header logo (SVG strings)

    tools/logo/make-logo.py
"""
import pathlib
import re
import shutil
import subprocess
import sys

ROOT = pathlib.Path(__file__).resolve().parents[2]
SRC = (ROOT / "src/gui/widgets/Logo.cpp").read_text()


def rows(name):
    body = re.search(name + r"\[\] = \{(.*?)\};", SRC, re.S).group(1)
    return re.findall(r'"([^"]*)"', body)


def inks(name):
    body = re.search(name + r"\[\] = \{(.*?)\};", SRC, re.S).group(1)
    return {k: f"#{v.upper()}" for k, v in re.findall(r"\{'(\w)', 0x([0-9A-Fa-f]{6})\}", body)}


ICON, WORD = rows("kIcon"), rows("kWordmark")
DARK, LIGHT = inks("kDark"), inks("kLight")
ICON_SIDE, GAP, WORD_TOP, ART_SHIFT = 16, 4, 3, 0.5
TILE_R, BAR_R, DOT_INSET, DOT_R, BAND_R = 3.5, 0.3, 0.07, 0.2, 0.6


def n(v):
    return f"{v:.2f}".rstrip("0").rstrip(".")


def rect(x, y, w, h, r, fill, extra=""):
    return f'<rect x="{n(x)}" y="{n(y)}" width="{n(w)}" height="{n(h)}" rx="{n(r)}" fill="{fill}"{extra}/>'


def runs(row):
    c = 0
    while c < len(row):
        e = c + 1
        while e < len(row) and row[e] == row[c]:
            e += 1
        yield c, e, row[c]
        c = e


def icon(x, y, ink, shift=ART_SHIFT, mono=False):
    out = []
    if mono:  # the tile as an outline, the playhead bar solid with its cells cut out (no ink colour)
        out.append(rect(x + 0.5, y + 0.5, ICON_SIDE - 1, ICON_SIDE - 1, TILE_R - 0.5, "none",
                        ' stroke="currentColor" stroke-width="1"'))
    else:
        out.append(rect(x, y, ICON_SIDE, ICON_SIDE, TILE_R, ink["k"]))
    # The playhead bar: one rounded bar over the box of every 'h' (mono: an outline).
    band = [(r, c) for r, row in enumerate(ICON) for c, k in enumerate(row) if k == "h"]
    if band:
        r0, r1 = min(b[0] for b in band), max(b[0] for b in band) + 1
        c0, c1 = min(b[1] for b in band), max(b[1] for b in band) + 1
        if mono:
            out.append(rect(x + c0 + 0.15, y + r0 + shift + 0.15, c1 - c0 - 0.3, r1 - r0 - 0.3, BAND_R, "none",
                            ' stroke="currentColor" stroke-width="0.3"'))
        else:
            out.append(rect(x + c0, y + r0 + shift, c1 - c0, r1 - r0, BAND_R, ink["h"]))
    for r, row in enumerate(ICON):
        for c, e, k in runs(row):
            if k in ".h" or (mono and k == "k"):
                continue
            fill = ink[k] if not mono else "currentColor"
            extra = ' fill-opacity="0.4"' if mono and k == "d" else ""
            out.append(rect(x + c, y + r + shift, e - c, 1, BAR_R, fill, extra))
    return out


def wordmark(x, y, ink, mono=False):
    out = []
    last = len(WORD) - 1
    for r, row in enumerate(WORD):
        if r == last:
            cells = runs(row)
        else:
            cells = ((c, c + 1, k) for c, k in enumerate(row))
        for c, e, k in cells:
            if k == ".":
                continue
            i = 0 if r == last else DOT_INSET
            fill = "currentColor" if mono else ink[k]
            extra = ' fill-opacity="0.4"' if mono and k == "d" else ""
            out.append(rect(x + c + i, y + r + i, e - c - 2 * i, 1 - 2 * i, BAR_R if r == last else DOT_R, fill, extra))
    return out


def svg(w, h, parts, title, scale=8):
    body = "\n  ".join(parts)
    return (f'<svg xmlns="http://www.w3.org/2000/svg" viewBox="0 0 {w} {h}" width="{w * scale}" height="{h * scale}" '
            f'role="img" aria-label="{title}">\n  <title>{title}</title>\n  {body}\n</svg>\n')


def full(ink, mono=False):
    word_x = ICON_SIDE + GAP
    return icon(0, 0, ink, mono=mono) + wordmark(word_x, WORD_TOP, ink, mono)


FULL_W = ICON_SIDE + GAP + len(WORD[0])
files = {
    "assets/logo/sp16-tracker.svg": svg(FULL_W, ICON_SIDE, full(DARK), "SP16 TRACKER"),
    "assets/logo/sp16-tracker-light.svg": svg(FULL_W, ICON_SIDE, full(LIGHT), "SP16 TRACKER"),
    "assets/logo/sp16-tracker-mono.svg": svg(FULL_W, ICON_SIDE, full(DARK, mono=True), "SP16 TRACKER"),
    "assets/logo/sp16-tracker-icon.svg": svg(ICON_SIDE, ICON_SIDE, icon(0, 0, DARK), "SP16 TRACKER", 32),
}
# The favicon's art on whole pixels (crisp at 16 / 32 px).
favicon = svg(ICON_SIDE, ICON_SIDE, icon(0, 0, DARK, shift=0), "SP16 TRACKER", 2)
files["assets/logo/sp16-tracker-favicon.svg"] = favicon
files["docs/assets/images/favicon.svg"] = favicon
for rel, text in files.items():
    p = ROOT / rel
    p.parent.mkdir(parents=True, exist_ok=True)
    p.write_text(text)


def compact(text):
    """One line, no title / size attributes: for embedding."""
    text = re.sub(r"\s*<title>.*?</title>", "", text)
    text = re.sub(r' width="\d+" height="\d+"', "", text, count=1)  # the <svg> element's only
    return re.sub(r">\s+<", "><", text).strip()


web = ROOT / "src/app/web/WebLogo.h"
web.write_text(
    "// Generated by tools/logo/make-logo.py from src/gui/widgets/Logo.cpp: do not edit. The web display's favicon\n"
    "// (/favicon.svg) and header logo (/logo.svg).\n"
    "#pragma once\n\n#include <string_view>\n\nnamespace app::web\n{\n"
    f'inline constexpr std::string_view kFaviconSvg = R"SVG({compact(favicon)})SVG";\n'
    f'inline constexpr std::string_view kLogoSvg = R"SVG({compact(files["assets/logo/sp16-tracker.svg"])})SVG";\n'
    "} // namespace app::web\n")

tool = shutil.which("rsvg-convert")
if tool is None:
    sys.exit("rsvg-convert not found: the SVGs are written, the PNGs are not")


def png(src, dst, w, h):
    dst = ROOT / dst
    dst.parent.mkdir(parents=True, exist_ok=True)
    subprocess.run([tool, "-w", str(w), "-h", str(h), "-o", str(dst), str(ROOT / src)], check=True)


for s in (16, 32):
    png("assets/logo/sp16-tracker-favicon.svg", f"assets/logo/png/sp16-tracker-icon-{s}.png", s, s)
for s in (64, 128, 256, 512):
    png("assets/logo/sp16-tracker-icon.svg", f"assets/logo/png/sp16-tracker-icon-{s}.png", s, s)
for k in (4, 8):
    png("assets/logo/sp16-tracker.svg", f"assets/logo/png/sp16-tracker@{k}x.png", FULL_W * k, ICON_SIDE * k)
    png("assets/logo/sp16-tracker-light.svg", f"assets/logo/png/sp16-tracker-light@{k}x.png", FULL_W * k,
        ICON_SIDE * k)
png("assets/logo/sp16-tracker-icon.svg", "resources/icons/app-icon.png", 512, 512)
png("assets/logo/sp16-tracker.svg", "docs/assets/images/logo.png", FULL_W * 4, ICON_SIDE * 4)
png("assets/logo/sp16-tracker-icon.svg", "docs/assets/images/icon-180.png", 180, 180)
convert = shutil.which("convert")
if convert:
    subprocess.run([convert, str(ROOT / "assets/logo/png/sp16-tracker-icon-16.png"),
                    str(ROOT / "assets/logo/png/sp16-tracker-icon-32.png"), str(ROOT / "docs/favicon.ico")],
                   check=True)
print("logo files written")
