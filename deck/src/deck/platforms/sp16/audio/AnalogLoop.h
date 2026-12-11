// The analog filter board's digital controls as hal::AnalogLoop (ported from v1 platform/sp16/panel/AnalogBoard;
// kernel GPL sources gpiodrv / dac_spi and the sp16-emulator's hardware_stub.c):
//
//   filter select  GPIO5_IO05 "SEL_xDSF/THRU" (line (5 − 1)·32 + 5 of /dev/gpiodrv: seek, write one byte; never
//                  read(): the driver turns the line into an input). Held at 0: the filter on the send / return loop,
//                  ACTIVE or not (ACTIVE only decides whether the engine sends). 1 is the factory AUDIO TEST position
//                  (EP085_Main_R 0x005361a4: the MAIN-only test drops the line the loop tests raise); with 1 and
//                  MASTER off the loop, ACTIVE did nothing on the unit (917427f, 0a6f1e8), with 0 and the loop the
//                  filter worked (160f075); livesp16 ERR-11 holds it at 0 too.
//   limiter        GPIO5_IO06 "LMT_xOFF/ON" (line 134).
//   HP CUTOFF      the 12-bit DAC (DAC7811 type) on /dev/dac_spi4.0: two bytes little-endian, code 4…3276, gliding
//                  to each new value over about 50 ms (io::CvSlew; the caller calls every UI frame).
//
// Message thread; every write only on change. A device that does not open fails once, is logged once and is not
// retried; a DAC write error is retried at the next change, given up after kDacRetries.
#pragma once

#include "deck/hal/Audio.h"
#include "deck/platforms/sp16/io/CodecMap.h"

#include <cstdint>
#include <string>

namespace deck::platform::imx6
{
class Imx6AnalogLoop final : public hal::AnalogLoop
{
public:
    static constexpr int kSelectLine = 4 * 32 + 5;
    static constexpr int kLimitLine = 4 * 32 + 6;
    static constexpr int kDacRetries = 50;

    explicit Imx6AnalogLoop(std::string gpio = "/dev/gpiodrv", std::string dac = "/dev/dac_spi4.0")
        : gpioPath_(std::move(gpio)), dacPath_(std::move(dac))
    {
    }
    ~Imx6AnalogLoop() override;
    Imx6AnalogLoop(const Imx6AnalogLoop&) = delete;
    Imx6AnalogLoop& operator= (const Imx6AnalogLoop&) = delete;

    void selectLoop() override;
    void selectThru() override;
    void setLimiter(bool on) override;
    // `value12bit`: the afs.hpCutoff value 0…1023 scaled by the caller, or a raw code; values above 1023 are taken as
    // DAC codes, the others go through the board's law (CodecMap.h hpCutoffDacCode).
    void setHighpassCv(std::uint16_t value12bit) override;

private:
    bool writeLine(int line, unsigned char level, const char* what) noexcept;

    std::string gpioPath_, dacPath_;
    int gpioFd_ = -1, dacFd_ = -1;
    bool gpioFailed_ = false, dacFailed_ = false;
    int lastSelect_ = -1; // the select line's level written last (−1 = not yet)
    int lastLimiter_ = -1, lastCode_ = -1, dacErrors_ = 0;
    io::CvSlew slew_;
    std::int64_t lastStepNs_ = 0;
};
} // namespace deck::platform::imx6
