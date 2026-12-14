// TrackTile: what is left of HOME's track tile (07-ui-design/screens/home.md; fork, P4: HOME went) — the middle
// truncation of a name to a width, which the screens and widgets share.
#pragma once

#include "gui/core/Widget.h"

#include <cstddef>
#include <string_view>

namespace gui
{
class TrackTile
{
public:
    // Copies `name` into `out` (capacity n) middle-truncated with "…" so it fits `maxW` lpx in `style`; returns the
    // view.
    static std::string_view middleTruncate(std::string_view name, float maxW, TextStyleId style,
                                           const TextMeasure& measure, char* out, std::size_t n);
};
} // namespace gui
