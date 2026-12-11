#include "deck/platforms/pi5/io/GpioButtons.h"

#include "deck/boards/sp16/Controls.h"

#include <fcntl.h>
#include <linux/gpio.h>
#include <sys/ioctl.h>
#include <unistd.h>

#include <cerrno>
#include <charconv>
#include <cstring>

namespace deck::platform::pi5
{
namespace
{
std::string_view trim(std::string_view s) noexcept
{
    while (! s.empty() && (s.front() == ' ' || s.front() == '\t'))
        s.remove_prefix(1);
    while (! s.empty() && (s.back() == ' ' || s.back() == '\t'))
        s.remove_suffix(1);
    return s;
}

std::vector<std::string_view> split(std::string_view s, char by)
{
    std::vector<std::string_view> out;
    for (;;)
    {
        const auto at = s.find(by);
        out.push_back(s.substr(0, at));
        if (at == std::string_view::npos)
            return out;
        s.remove_prefix(at + 1);
    }
}
} // namespace

std::vector<GpioButtonSpec> parseGpioButtons(std::string_view text, std::string& bad)
{
    std::vector<GpioButtonSpec> out;
    for (const auto raw : split(text, ','))
    {
        const auto entry = trim(raw);
        if (entry.empty())
            continue;
        const auto parts = split(entry, ':');
        GpioButtonSpec s;
        bool good = parts.size() == 3 || (parts.size() == 4 && parts[3] == "high");
        if (good)
        {
            const auto chip = trim(parts[0]);
            s.chip = chip.starts_with("/") ? std::string(chip) : "/dev/" + std::string(chip);
            const auto line = trim(parts[1]);
            const auto [end, ec] = std::from_chars(line.data(), line.data() + line.size(), s.line);
            good = ! chip.empty() && ec == std::errc {} && end == line.data() + line.size();
            if (const auto c = sp16::controlFromName(trim(parts[2])); good && c)
                s.control = *c;
            else
                good = false;
            s.activeHigh = parts.size() == 4;
        }
        if (good)
            out.push_back(s);
        else
            bad += (bad.empty() ? "" : ", ") + std::string(entry);
    }
    return out;
}

GpioButtons::~GpioButtons()
{
    for (auto& l : lines_)
        if (l.fd >= 0)
            ::close(l.fd);
}

bool GpioButtons::open(const std::vector<GpioButtonSpec>& specs, std::string& note)
{
    bool all = true;
    for (const auto& spec : specs)
    {
        const int chip = ::open(spec.chip.c_str(), O_RDWR | O_CLOEXEC);
        if (chip < 0)
        {
            note += (note.empty() ? "" : ", ") + spec.chip + ": " + std::strerror(errno);
            all = false;
            continue;
        }
        gpio_v2_line_request req {};
        req.offsets[0] = spec.line;
        req.num_lines = 1;
        std::strncpy(req.consumer, "deck button", sizeof req.consumer - 1);
        // Active-low for a button to ground: the "rising" edge (inactive → active) is then the press either way.
        req.config.flags = GPIO_V2_LINE_FLAG_INPUT | GPIO_V2_LINE_FLAG_EDGE_RISING | GPIO_V2_LINE_FLAG_EDGE_FALLING |
                           (spec.activeHigh ? GPIO_V2_LINE_FLAG_BIAS_PULL_DOWN
                                            : GPIO_V2_LINE_FLAG_BIAS_PULL_UP | GPIO_V2_LINE_FLAG_ACTIVE_LOW);
        req.config.num_attrs = 1;
        req.config.attrs[0].attr.id = GPIO_V2_LINE_ATTR_ID_DEBOUNCE;
        req.config.attrs[0].attr.debounce_period_us = 5000;
        req.config.attrs[0].mask = 1;
        const int r = ::ioctl(chip, GPIO_V2_GET_LINE_IOCTL, &req);
        const int err = errno;
        ::close(chip);
        if (r < 0 || req.fd < 0)
        {
            note += (note.empty() ? "" : ", ") + spec.chip + " line " + std::to_string(spec.line) + ": " +
                    std::strerror(err);
            all = false;
            continue;
        }
        const int flags = ::fcntl(req.fd, F_GETFL);
        ::fcntl(req.fd, F_SETFL, flags | O_NONBLOCK);
        lines_.push_back({req.fd, spec});
    }
    return all;
}

void GpioButtons::pump(std::int64_t nowNs, std::vector<hal::ControlEvent>& out)
{
    using Kind = hal::ControlEvent::Kind;
    for (auto& l : lines_)
    {
        gpio_v2_line_event e {};
        while (l.fd >= 0 && ::read(l.fd, &e, sizeof e) == static_cast<ssize_t>(sizeof e))
        {
            const bool press = e.id == GPIO_V2_LINE_EVENT_RISING_EDGE;
            const auto value = static_cast<std::int16_t>(press ? 127 : 0);
            out.push_back({press ? Kind::Press : Kind::Release, l.spec.control, value, hal::kSourcePanel, nowNs});
        }
    }
}
} // namespace deck::platform::pi5
