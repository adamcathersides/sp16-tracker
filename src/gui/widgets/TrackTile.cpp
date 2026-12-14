#include "gui/widgets/TrackTile.h"

#include <cstring>

namespace gui
{
std::string_view TrackTile::middleTruncate(std::string_view name, float maxW, TextStyleId style,
                                           const TextMeasure& measure, char* out, std::size_t n)
{
    if (! measure || name.size() + 4 > n || measure(style, name) <= maxW)
        return name;
    // Keep head and tail halves, drop characters from the middle until it fits (UTF-8 safe on code point bounds).
    std::size_t keep = name.size();
    while (keep > 2)
    {
        --keep;
        std::size_t head = (keep + 1) / 2, tail = keep - head;
        while (head > 0 && (static_cast<unsigned char>(name[head]) & 0xC0) == 0x80)
            --head;
        std::size_t from = name.size() - tail;
        while (from < name.size() && (static_cast<unsigned char>(name[from]) & 0xC0) == 0x80)
            ++from;
        std::memcpy(out, name.data(), head);
        std::memcpy(out + head, "\xE2\x80\xA6", 3);
        std::memcpy(out + head + 3, name.data() + from, name.size() - from);
        const std::string_view v{out, head + 3 + name.size() - from};
        if (measure(style, v) <= maxW)
            return v;
    }
    return name.substr(0, 1);
}
} // namespace gui
