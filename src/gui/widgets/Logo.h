// The SP16 TRACKER logo (fork, 0.3.0; Developer: "modern and stylish but reminiscent of trackers and older 8-bit music
// tech", "a modern pastel palette"). Pixel art on a unit grid, drawn as rounded rectangles so it is crisp at any size
// and needs no image (the web display replays it too):
//
//   Icon      16 × 16: a dark rounded tile holding five tracker rows (note · instrument · volume · fx fields; empty
//             fields dim), the middle one under a peach playhead bar.
//   Wordmark  69 × 10: "SP16" (peach) "TRACKER" (cream) in a 5 × 7 dot-matrix font, and under it a 16-step lamp row
//             (beat steps lavender, the playing step mint).
//   Full      89 × 16: the icon, 4 units of space, the wordmark (centred on the icon's height).
//
// The rows and the palette below (Logo.cpp) are the single source: tools/logo/make-logo.py reads them from Logo.cpp and
// writes the SVG masters and PNGs (assets/logo/, resources/icons/app-icon.png, the manual's and the web display's).
#pragma once

#include "gui/core/Widget.h"

namespace gui::logo
{
enum class Part : std::uint8_t
{
    Full,
    Icon,
    Wordmark
};

// The part's size in units (multiply by the unit in lpx).
RectF extent(Part part, float unit) noexcept;
// Draws `part` with its top-left corner at (x, y), one art pixel = `unit` lpx; `opacity` 0–1 for fades. `onLight`:
// the wordmark's colours for a light background (the icon keeps its own dark tile).
void draw(DrawList& dl, float x, float y, float unit, Part part = Part::Full, float opacity = 1, bool onLight = false);

// The start-up splash over the whole canvas: the logo centred on the logo's ink, the version under it.
void drawSplash(DrawList& dl, std::string_view version, float opacity = 1);
} // namespace gui::logo
