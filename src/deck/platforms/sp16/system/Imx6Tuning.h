// The unit's system tuning (plan §7.1): the unit's core map (audio alone on core 1, the engine's helpers on core 3, the
// control threads on core 2, UI and render on core 0), the core mask widened (the boot scripts start us on core 0),
// the interrupts placed beside their threads (io/IrqPlan.h), the panel's and the strip's transfer kthreads moved to the
// control core once they exist, memory locked, every core's cpufreq governor set (performance: no frequency steps under
// load). restore() puts every interrupt and governor back as it found them.
//
// Settings: realtime=off, thread_map=…, irq_pinning=0 (leave the interrupts alone), lock_memory=0,
// cpu_governor=<name> (default performance; keep = leave it).
#pragma once

#include "deck/hal/Platform.h"
#include "deck/platforms/sp16/boards/Sp16Board.h"

#include <cstdint>
#include <string>
#include <utility>
#include <vector>

namespace deck::platform::imx6
{
class Imx6Tuning final : public hal::SystemTuning
{
public:
    explicit Imx6Tuning(const hal::PlatformSettings& settings, std::string procRoot = "/proc", std::string sysRoot = "/sys")
        : settings_(settings), proc_(std::move(procRoot)), sys_(std::move(sysRoot))
    {
    }
    base::threads::ThreadMap threadMap() const override { return boards::unitThreadMap(); }
    hal::TuningReport apply(base::threads::ThreadMap& map) override;
    void restore() noexcept override;

    // Moves the panel's and the strip's FIFO transfer kthreads onto `cores` (bit n = core n); how many moved.
    int pinInputDriverThreads(std::uint64_t cores) noexcept;

private:
    hal::PlatformSettings settings_;
    std::string proc_, sys_;
    std::vector<std::pair<std::string, std::string>> movedIrqs_, savedGovernors_; // path, what it held before
};
} // namespace deck::platform::imx6
