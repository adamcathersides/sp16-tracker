// Which of a connector's modes the KMS display drives (pure; tested): the one asked for (display_mode=<w>x<h>) when
// the screen offers it, else the screen's preferred mode, else its first (the kernel lists the best one first).
#pragma once

#include <cstddef>
#include <span>

namespace deck::platform::pi5
{
struct KmsMode
{
    int width = 0, height = 0;
    int refreshHz = 0;
    bool preferred = false;
};

// The index of the mode to use; −1 when there is none. wantWidth/wantHeight 0 = no wish.
constexpr int chooseKmsMode(std::span<const KmsMode> modes, int wantWidth, int wantHeight) noexcept
{
    if (modes.empty())
        return -1;
    if (wantWidth > 0 && wantHeight > 0)
    {
        int best = -1;
        for (std::size_t i = 0; i < modes.size(); ++i)
            if (modes[i].width == wantWidth && modes[i].height == wantHeight &&
                (best < 0 || modes[i].refreshHz > modes[static_cast<std::size_t>(best)].refreshHz))
                best = static_cast<int>(i);
        if (best >= 0)
            return best;
    }
    for (std::size_t i = 0; i < modes.size(); ++i)
        if (modes[i].preferred)
            return static_cast<int>(i);
    return 0;
}
} // namespace deck::platform::pi5
