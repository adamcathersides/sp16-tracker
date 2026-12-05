// The analog filter board's controls (see AnalogLoop.h).
#include "deck/platforms/sp16/audio/AnalogLoop.h"

#include "deck/base/Log.h"
#include "deck/os/Time.h"
#include "deck/platforms/sp16/io/CodecMap.h"

#include <fcntl.h>
#include <unistd.h>

#include <cerrno>
#include <algorithm>
#include <cstring>

namespace deck::platform::imx6
{
Imx6AnalogLoop::~Imx6AnalogLoop()
{
    for (int fd : {gpioFd_, dacFd_})
        if (fd >= 0)
            ::close(fd);
}

bool Imx6AnalogLoop::writeLine(int line, unsigned char level, const char* what) noexcept
{
    if (gpioFailed_)
        return false;
    if (gpioFd_ < 0 && (gpioFd_ = ::open(gpioPath_.c_str(), O_WRONLY | O_CLOEXEC)) < 0)
    {
        gpioFailed_ = true;
        DECK_LOG_WARN("afs", "%s: cannot open %s: %s", what, gpioPath_.c_str(), std::strerror(errno));
        return false;
    }
    if (::lseek(gpioFd_, line, SEEK_SET) != line || ::write(gpioFd_, &level, 1) != 1)
    {
        gpioFailed_ = true;
        DECK_LOG_WARN("afs", "%s: write to %s failed: %s", what, gpioPath_.c_str(), std::strerror(errno));
        return false;
    }
    return true;
}

void Imx6AnalogLoop::selectLoop()
{
    if (lastSelect_ != 0 && writeLine(kSelectLine, 0, "filter select"))
        lastSelect_ = 0;
}

void Imx6AnalogLoop::selectThru()
{
    if (lastSelect_ != 1 && writeLine(kSelectLine, 1, "filter select"))
        lastSelect_ = 1;
}

void Imx6AnalogLoop::setLimiter(bool on)
{
    if (lastLimiter_ == static_cast<int>(on))
        return;
    if (writeLine(kLimitLine, on ? 1 : 0, "limiter"))
        lastLimiter_ = on ? 1 : 0;
}

void Imx6AnalogLoop::setHighpassCv(std::uint16_t value)
{
    if (dacFailed_)
        return;
    const unsigned target = value > 1023 ? std::min<unsigned>(value, io::kDacMax) : io::hpCutoffDacCode(value);
    if (lastCode_ == static_cast<int>(target) && slew_.settled(target))
        return;
    const std::int64_t now = base::os::monotonicNs();
    const unsigned code = slew_.step(target, static_cast<double>(now - lastStepNs_) / 1e6);
    lastStepNs_ = now;
    if (lastCode_ == static_cast<int>(code))
        return;
    if (dacFd_ < 0 && (dacFd_ = ::open(dacPath_.c_str(), O_WRONLY | O_CLOEXEC)) < 0)
    {
        dacFailed_ = true;
        DECK_LOG_WARN("afs", "hp cutoff: cannot open %s: %s", dacPath_.c_str(), std::strerror(errno));
        return;
    }
    const unsigned char bytes[2] = {static_cast<unsigned char>(code & 0xFF),
                                    static_cast<unsigned char>((code >> 8) & 0x0F)}; // lint-ok: the DAC word's 12-bit high nibble
    if (! io::dacWriteOk(::write(dacFd_, bytes, 2)))
    {
        if (++dacErrors_ >= kDacRetries)
        {
            dacFailed_ = true;
            DECK_LOG_WARN("afs", "hp cutoff: %s keeps failing: %s", dacPath_.c_str(), std::strerror(errno));
        }
        return;
    }
    dacErrors_ = 0;
    lastCode_ = static_cast<int>(code);
}
} // namespace deck::platform::imx6
