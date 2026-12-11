#include "deck/platforms/pi5/io/UartMidi.h"

#include "deck/os/Time.h"

#include <asm/termbits.h> // termios2, BOTHER: <termios.h> cannot be included next to it
#include <fcntl.h>
#include <sys/ioctl.h>
#include <unistd.h>

#include <atomic>
#include <cerrno>
#include <cstring>

namespace deck::platform::pi5
{
namespace
{
class UartMidiPort final : public hal::MidiPort
{
public:
    UartMidiPort(int fd, hal::MidiPortInfo info) : fd_(fd), info_(std::move(info)) {}
    ~UartMidiPort() override { ::close(fd_); }
    UartMidiPort(const UartMidiPort&) = delete;
    UartMidiPort& operator= (const UartMidiPort&) = delete;

    const hal::MidiPortInfo& info() const noexcept override { return info_; }
    int inputHandle() const noexcept override { return fd_; }
    int outputHandle() const noexcept override { return fd_; }

    int read(std::span<std::uint8_t> buffer, std::int64_t& timeNs) noexcept override
    {
        const ssize_t n = ::read(fd_, buffer.data(), buffer.size());
        if (n > 0)
        {
            timeNs = base::os::monotonicNs();
            return static_cast<int>(n);
        }
        if (n < 0 && errno != EAGAIN && errno != EINTR)
            lost_.store(true, std::memory_order_relaxed);
        return lost_.load(std::memory_order_relaxed) ? -1 : 0;
    }

    int write(std::span<const std::uint8_t> bytes) noexcept override
    {
        const ssize_t n = ::write(fd_, bytes.data(), bytes.size());
        if (n >= 0)
            return static_cast<int>(n);
        if (errno != EAGAIN && errno != EINTR)
        {
            lost_.store(true, std::memory_order_relaxed);
            return -1;
        }
        return 0;
    }

    bool lost() const noexcept override { return lost_.load(std::memory_order_relaxed); }

private:
    int fd_;
    hal::MidiPortInfo info_;
    std::atomic<bool> lost_ {false};
};
} // namespace

hal::MidiPortInfo uartMidiInfo(const std::string& device)
{
    hal::MidiPortInfo p;
    p.id = "uart:" + device;
    const auto slash = device.find_last_of('/');
    p.name = "DIN MIDI (" + (slash == std::string::npos ? device : device.substr(slash + 1)) + ")";
    p.kind = hal::MidiPortKind::DinUart;
    p.input = p.output = true;
    p.bytesPerSecond = kDinBaud / 10; // 8N1: ten bits a byte
    return p;
}

base::Result<std::unique_ptr<hal::MidiPort>> openUartMidi(const std::string& device, int baud)
{
    using R = base::Result<std::unique_ptr<hal::MidiPort>>;
    const int fd = ::open(device.c_str(), O_RDWR | O_NOCTTY | O_NONBLOCK | O_CLOEXEC);
    if (fd < 0)
        return R::failure("Cannot open the MIDI UART", device + ": " + std::strerror(errno));
    termios2 t {};
    if (::ioctl(fd, TCGETS2, &t) < 0)
    {
        const int err = errno;
        ::close(fd);
        return R::failure("Not a serial port", device + ": " + std::strerror(err));
    }
    // Raw 8N1, no flow control, the receiver on; the custom rate in both directions.
    t.c_iflag = 0;
    t.c_oflag = 0;
    t.c_lflag = 0;
    t.c_cflag = CS8 | CREAD | CLOCAL | BOTHER | (BOTHER << IBSHIFT);
    t.c_ispeed = static_cast<speed_t>(baud);
    t.c_ospeed = static_cast<speed_t>(baud);
    t.c_cc[VMIN] = 0;
    t.c_cc[VTIME] = 0;
    if (::ioctl(fd, TCSETS2, &t) < 0)
    {
        const int err = errno;
        ::close(fd);
        return R::failure("The UART refuses 31,250 baud", device + ": " + std::strerror(err));
    }
    return std::unique_ptr<hal::MidiPort>(std::make_unique<UartMidiPort>(fd, uartMidiInfo(device)));
}
} // namespace deck::platform::pi5
