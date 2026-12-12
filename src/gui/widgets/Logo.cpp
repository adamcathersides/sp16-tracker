// The logo's art and drawing (Logo.h). tools/logo/make-logo.py parses kIcon, kWordmark, kDark and kLight from this
// file: keep each a plain list of string / {'c', 0xRRGGBB} literals.
#include "gui/widgets/Logo.h"

#include <algorithm>
#include <cstddef>
#include <cstdint>
#include <string_view>

namespace gui::logo
{
namespace
{
// One char per art pixel: '.' none; p peach, m mint, l lavender, s sky, c cream, d dim, k the tile's ink; h the
// playhead bar (one rounded bar over the box of every h, drawn under the other pixels).
constexpr std::string_view kIcon[] = {
    "................",
    "................",
    "..ccc.mm.ss.dd..",
    "................",
    "..ddd.dd.dd.dd..",
    "................",
    ".hhhhhhhhhhhhhh.",
    ".hppphpphpphpph.",
    ".hhhhhhhhhhhhhh.",
    "................",
    "..ccc.mm.dd.ll..",
    "................",
    "..ddd.dd.dd.dd..",
    "................",
    "................",
    "................",
};
constexpr std::string_view kWordmark[] = {
    ".pppp.pppp....p.....pp......ccccc.cccc...ccc...ccc..c...c.ccccc.cccc.",
    "p.....p...p..pp....p..........c...c...c.c...c.c...c.c..c..c.....c...c",
    "p.....p...p...p...p...........c...c...c.c...c.c.....c.c...c.....c...c",
    ".ppp..pppp....p...pppp........c...cccc..ccccc.c.....cc....cccc..cccc.",
    "....p.p.......p...p...p.......c...c.c...c...c.c.....c.c...c.....c.c..",
    "....p.p.......p...p...p.......c...c..c..c...c.c...c.c..c..c.....c..c.",
    "pppp..p......ppp...ppp........c...c...c.c...c..ccc..c...c.ccccc.c...c",
    ".....................................................................",
    ".....................................................................",
    "lll.ddd.ddd.ddd...lll.mmm.ddd.ddd...lll.ddd.ddd.ddd...lll.ddd.ddd.ddd",
};

struct Ink
{
    char key;
    std::uint32_t rgb;
};
// On a dark background (the app, the icon's tile).
constexpr Ink kDark[] = {
    {'k', 0x1E1F2E}, {'p', 0xFFB4A2}, {'m', 0xA8E6CF}, {'l', 0xCDB4DB},
    {'s', 0xA2D2FF}, {'c', 0xF6F1E7}, {'d', 0x45475E}, {'h', 0x614C51},
};
// The wordmark on a light background.
constexpr Ink kLight[] = {
    {'k', 0x1E1F2E}, {'p', 0xEE8D7B}, {'m', 0x5DBB94}, {'l', 0xA88BC4},
    {'s', 0x6FA8E0}, {'c', 0x2A2B3D}, {'d', 0xCFCCDA}, {'h', 0x614C51},
};

constexpr float kIconSide = 16, kGap = 4, kWordW = 69, kWordH = 10;
constexpr float kWordTop = 3;     // the wordmark's top inside the full logo (centred on the icon)
constexpr float kArtShift = 0.5f; // the icon's art sits half a unit low: its rows centre on row 7.5
constexpr float kTileRadius = 3.5f, kBarRadius = 0.3f, kDotInset = 0.07f, kDotRadius = 0.2f;
constexpr float kBandRadius = 0.6f;

std::uint32_t colour(const Ink (&inks)[8], char key, float opacity) noexcept
{
    for (const auto& i : inks)
        if (i.key == key)
            return theme::withOpacity(0xFF000000u | i.rgb, opacity);
    return 0;
}

void drawIcon(DrawList& dl, float x, float y, float u, float opacity)
{
    dl.fill({x, y, kIconSide * u, kIconSide * u}, colour(kDark, 'k', opacity), kTileRadius * u);
    // The playhead bar: one rounded bar over the box of every 'h'.
    std::size_t c0 = kIconSide, c1 = 0, r0 = kIconSide, r1 = 0;
    for (std::size_t r = 0; r < std::size(kIcon); ++r)
        for (std::size_t c = 0; c < kIcon[r].size(); ++c)
            if (kIcon[r][c] == 'h')
            {
                c0 = std::min(c0, c);
                c1 = std::max(c1, c + 1);
                r0 = std::min(r0, r);
                r1 = std::max(r1, r + 1);
            }
    if (c1 > c0)
        dl.fill({x + static_cast<float>(c0) * u, y + (static_cast<float>(r0) + kArtShift) * u,
                 static_cast<float>(c1 - c0) * u, static_cast<float>(r1 - r0) * u},
                colour(kDark, 'h', opacity), kBandRadius * u);
    float ry = y + kArtShift * u;
    for (const auto row : kIcon)
    {
        // Runs of one colour are one bar.
        for (std::size_t c = 0; c < row.size();)
        {
            const char k = row[c];
            std::size_t e = c + 1;
            while (e < row.size() && row[e] == k)
                ++e;
            if (k != '.' && k != 'h')
                dl.fill({x + static_cast<float>(c) * u, ry, static_cast<float>(e - c) * u, u},
                        colour(kDark, k, opacity), kBarRadius * u);
            c = e;
        }
        ry += u;
    }
}

void drawWordmark(DrawList& dl, float x, float y, float u, float opacity, bool onLight)
{
    const auto& inks = onLight ? kLight : kDark;
    const auto last = std::size(kWordmark) - 1;
    float ry = y;
    for (std::size_t r = 0; r < std::size(kWordmark); ++r)
    {
        const auto row = kWordmark[r];
        for (std::size_t c = 0; c < row.size();)
        {
            const char k = row[c];
            std::size_t e = c + 1;
            if (r == last) // the step lamps: runs as bars
                while (e < row.size() && row[e] == k)
                    ++e;
            if (k != '.')
            {
                const float i = r == last ? 0 : kDotInset * u;
                dl.fill({x + static_cast<float>(c) * u + i, ry + i, static_cast<float>(e - c) * u - 2 * i, u - 2 * i},
                        colour(inks, k, opacity), (r == last ? kBarRadius : kDotRadius) * u);
            }
            c = e;
        }
        ry += u;
    }
}
} // namespace

RectF extent(Part part, float unit) noexcept
{
    switch (part)
    {
    case Part::Icon:
        return {0, 0, kIconSide * unit, kIconSide * unit};
    case Part::Wordmark:
        return {0, 0, kWordW * unit, kWordH * unit};
    case Part::Full:
        break;
    }
    return {0, 0, (kIconSide + kGap + kWordW) * unit, kIconSide * unit};
}

void draw(DrawList& dl, float x, float y, float unit, Part part, float opacity, bool onLight)
{
    switch (part)
    {
    case Part::Icon:
        drawIcon(dl, x, y, unit, opacity);
        return;
    case Part::Wordmark:
        drawWordmark(dl, x, y, unit, opacity, onLight);
        return;
    case Part::Full:
        drawIcon(dl, x, y, unit, opacity);
        drawWordmark(dl, x + (kIconSide + kGap) * unit, y + kWordTop * unit, unit, opacity, onLight);
        return;
    }
}

void drawSplash(DrawList& dl, std::string_view version, float opacity)
{
    constexpr float kUnit = 10;
    constexpr std::uint32_t kScreen = 0xFF15161F, kVersion = 0xFF8A8CA3;
    const auto canvas = deck::render::canvasSize();
    dl.fill({0, 0, canvas.width, canvas.height}, theme::withOpacity(kScreen, opacity));
    const auto e = extent(Part::Full, kUnit);
    const float x = (canvas.width - e.w) / 2, y = (canvas.height - e.h) / 2 - 24;
    draw(dl, x, y, kUnit, Part::Full, opacity);
    if (! version.empty())
        dl.text(canvas.width / 2, y + e.h + 56, Align::Centre, TextStyleId::Title, theme::withOpacity(kVersion, opacity),
                version);
}
} // namespace gui::logo
