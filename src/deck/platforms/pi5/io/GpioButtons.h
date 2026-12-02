// Buttons on GPIO lines as panel controls (a HAT's or a breadboard's), through the GPIO character device (v2 uAPI):
//
//   gpio_buttons=<chip>:<line>:<control>[:high],…     e.g. "gpiochip0:17:play,gpiochip0:27:stop,gpiochip0:22:pad.1"
//
// <control> is a control name of the SP-16 board (sp16::controlFromName: "play", "pad.1", "shift" …). A button pulls
// its line to ground by default (pull-up, falling edge = press); ":high" is a button to 3.3 V (pull-down). Lines are
// debounced 5 ms by the kernel. parseGpioButtons is pure (tested); GpioButtons reads the edges from pump().
#pragma once

#include "deck/base/Result.h"
#include "deck/hal/Controls.h"

#include <cstdint>
#include <string>
#include <string_view>
#include <vector>

namespace deck::platform::pi5
{
struct GpioButtonSpec
{
    std::string chip; // "/dev/gpiochip0" (a bare "gpiochip0" is completed)
    unsigned line = 0;
    hal::Control control = hal::kNoControl;
    bool activeHigh = false;
};

// The entries of `text` that parse; `bad` names the others.
std::vector<GpioButtonSpec> parseGpioButtons(std::string_view text, std::string& bad);

class GpioButtons
{
public:
    GpioButtons() = default;
    ~GpioButtons();
    GpioButtons(const GpioButtons&) = delete;
    GpioButtons& operator= (const GpioButtons&) = delete;

    // Requests every line (one request per button). False when one could not be requested; the others work.
    bool open(const std::vector<GpioButtonSpec>& specs, std::string& note);
    // The edges since the last call, as Press / Release. [UI thread]
    void pump(std::int64_t nowNs, std::vector<hal::ControlEvent>& out);
    bool empty() const noexcept { return lines_.empty(); }

private:
    struct Line
    {
        int fd = -1;
        GpioButtonSpec spec;
    };
    std::vector<Line> lines_;
};
} // namespace deck::platform::pi5
