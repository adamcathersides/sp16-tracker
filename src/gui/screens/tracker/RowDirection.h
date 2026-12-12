// UTILITY › PADS & STRIP › ROW DIRECTION (tracker.rowDirection; 0.2.1, Developer 2026-12-12: "up should go up the
// page"): which way the ROW / LINE / POSITION knob and SELECT move through TRACKER's rows, PHRASE's lines and
// ARRANGER's positions. CW = DOWN (0, as before) or CW = UP (1). The web display's and the desktop's ↑ / ↓ turn the
// selected knob clockwise / anticlockwise, so with CW = UP ↑ moves up the page.
#pragma once

#include "gui/core/ScreenHost.h"

namespace gui::screens
{
// +1: a clockwise detent moves down (to the next row); −1: up.
inline int rowDirection(ScreenHost* host)
{
    if (host == nullptr || host->values().spec("tracker.rowDirection") == nullptr)
        return 1;
    return host->values().get("tracker.rowDirection", 0) >= 0.5f ? -1 : 1;
}
} // namespace gui::screens
