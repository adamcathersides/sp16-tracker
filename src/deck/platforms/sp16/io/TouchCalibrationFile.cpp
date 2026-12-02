// The saved touch calibration (see TouchCalibrationFile.h).
#include "deck/platforms/sp16/io/TouchCalibrationFile.h"

#include "deck/hal/App.h"
#include "deck/platforms/sp16/io/TouchDecoder.h"

#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <string>

namespace deck::platform::imx6::io
{
namespace
{
// "<app id>-touch-calibration 1": each app keeps its own file, and files saved before keep their header.
std::string header()
{
    return hal::appIdentity().id + "-touch-calibration 1\n";
}
} // namespace

std::string formatTouchCalibration(const hal::TouchCalibration& c)
{
    char line[192];
    std::snprintf(line, sizeof line, "%.9g %.9g %.9g %.9g %.9g %.9g\n", static_cast<double>(c.a),
                  static_cast<double>(c.b), static_cast<double>(c.c), static_cast<double>(c.d),
                  static_cast<double>(c.e), static_cast<double>(c.f));
    return header() + line;
}

std::optional<hal::TouchCalibration> parseTouchCalibration(std::string_view text)
{
    const std::string head = header();
    if (! text.starts_with(head))
        return std::nullopt;
    const std::string body(text.substr(head.size()));
    const char* p = body.c_str();
    float v[6];
    for (float& x : v)
    {
        char* end = nullptr;
        x = std::strtof(p, &end);
        if (end == p || ! std::isfinite(x))
            return std::nullopt;
        p = end;
    }
    const hal::TouchCalibration c {v[0], v[1], v[2], v[3], v[4], v[5]};
    if (std::fabs(c.a * c.e - c.b * c.d) < 1e-6f)
        return std::nullopt;
    const TouchContact rect;
    const double rx = (rect.minX + rect.maxX) / 2.0, ry = (rect.minY + rect.maxY) / 2.0;
    const double x = static_cast<double>(c.a) * rx + static_cast<double>(c.b) * ry + static_cast<double>(c.c);
    const double y = static_cast<double>(c.d) * rx + static_cast<double>(c.e) * ry + static_cast<double>(c.f);
    if (x < 0.0 || x >= 800.0 || y < 0.0 || y >= 480.0) // lint-ok: the unit's screen, not a count
        return std::nullopt;
    return c;
}
} // namespace deck::platform::imx6::io
