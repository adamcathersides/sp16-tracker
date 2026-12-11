// The unit's SPI input drivers as a file descriptor: the panel (/dev/subucom_spi0.1) and the CDC touch strip
// (/dev/cdc_spi2.0). Ported from v1 platform/sp16/panel/DriverIoctl.h + the open/configure code of PanelLink and
// StripSource; requests from the sp16-emulator's hardware_stub.c.
//
// The EBUSY rule: the drivers keep one transfer timer per device (not per fd) and refuse bits/bytes with EBUSY while
// it runs; the stock app leaves it on when it exits. So open() turns the timer off before configuring and on last, a
// step that still answers EBUSY is retried once after another timer-off, and close() turns it off again before
// close(2) so the device is idle for whoever opens it next.
//
// The ioctl is injectable (tests record the sequence and refuse steps); `adopt` runs the link over any descriptor
// (tests: a SOCK_SEQPACKET socket pair, one RX frame per packet).
#pragma once

#include "deck/base/Result.h"

#include <cstdint>
#include <span>
#include <string>

namespace deck::platform::imx6::io
{
using IoctlFn = int (*)(int fd, unsigned long request, void* arg) noexcept;
int systemIoctl(int fd, unsigned long request, void* arg) noexcept;

constexpr unsigned long kReqSetTimer = 0x40017001UL;    // u8: 0 = off, 1 = on (always allowed)
constexpr unsigned long kReqSetInterval = 0x40047002UL; // u32 ms
constexpr unsigned long kReqSetBits = 0x40027003UL;     // u16 word size
constexpr unsigned long kReqSetBytes = 0x40047004UL;    // u32 transfer size
constexpr unsigned long kReqStripReset = 0x40017006UL;  // u8: capacitive converter reset
constexpr unsigned long kReqSetEndian = 0x40017009UL;   // u8
constexpr unsigned long kReqTransfer = 0x40107000UL;    // SpiTransfer: one TX frame
// Read-backs of the same settings (the DJS-1000 port reads them to adopt a link the stock program left running).
constexpr unsigned long kReqGetTimer = 0x80017001UL;    // u8
constexpr unsigned long kReqGetInterval = 0x80047002UL; // u32 ms
constexpr unsigned long kReqGetBits = 0x80027003UL;     // u16
constexpr unsigned long kReqGetBytes = 0x80047004UL;    // u32

struct SpiTransfer // hardware_stub.c struct spi_message (16 bytes): multi 0, part 0 of 1
{
    std::uint8_t multiId, reserved, partId, partCount;
    std::uint32_t bytes;
    std::uint64_t txBuf;
};
static_assert(sizeof(SpiTransfer) == 16, "the SPI transfer descriptor is 16 bytes");

struct SpiStep
{
    const char* name;
    unsigned long request;
    std::uint32_t value;
    std::uint8_t size; // argument bytes: 1, 2 or 4
};

// The configuration sequences (between timer off and timer on).
inline constexpr SpiStep kPanelSteps[] = {
    {"set bits", kReqSetBits, 32, 2},     {"set endian", kReqSetEndian, 1, 1},
    {"set bytes", kReqSetBytes, 128, 4},  {"set interval", kReqSetInterval, 3, 4}};
// The DJS-1000's panel: the same link with a 2 ms transfer interval.
inline constexpr SpiStep kDjsPanelSteps[] = {
    {"set bits", kReqSetBits, 32, 2},     {"set endian", kReqSetEndian, 1, 1},
    {"set bytes", kReqSetBytes, 128, 4},  {"set interval", kReqSetInterval, 2, 4}};
// No converter reset: the driver answers it with a 2 s sleep inside the ioctl, and the strip runs without it.
inline constexpr SpiStep kStripSteps[] = {
    {"set bits", kReqSetBits, 32, 2}, {"set bytes", kReqSetBytes, 4, 4}, {"set interval", kReqSetInterval, 3, 4}};

class SpiDevice
{
public:
    SpiDevice(std::string name, std::string path, IoctlFn ioctl = &systemIoctl, int adoptFd = -1)
        : name_(std::move(name)), path_(std::move(path)), ioctl_(ioctl), adopted_(adoptFd)
    {
    }
    ~SpiDevice() { close(); }
    SpiDevice(const SpiDevice&) = delete;
    SpiDevice& operator= (const SpiDevice&) = delete;

    // Opens (or takes the adopted descriptor), timer off, `steps`, timer on. With `keepRunning` (the DJS-1000), a
    // link the stock program left running as 32-bit words, 128 bytes every 2 ms is adopted as it is (its timer stays
    // on), and close() leaves the timer running for whoever opens it next.
    base::Result<void> open(std::span<const SpiStep> steps, bool keepRunning = false);
    void close() noexcept; // timer off (unless kept running), close(2)
    int fd() const noexcept { return fd_; }
    bool isOpen() const noexcept { return fd_ >= 0; }
    // One frame: the bytes read (a frame is one read), 0 = nothing, −1 = an error other than EAGAIN/EINTR.
    int read(std::uint8_t* buffer, int bytes) noexcept;
    // Sends one TX frame through kReqTransfer.
    bool transmit(const std::uint8_t* frame, int bytes) noexcept;
    const std::string& path() const noexcept { return path_; }

private:
    bool step(const SpiStep& s, std::string& error) noexcept;
    void timer(bool on) noexcept;

    std::string name_, path_;
    IoctlFn ioctl_;
    int adopted_ = -1;
    int fd_ = -1;
    bool keepRunning_ = false;
};
} // namespace deck::platform::imx6::io
