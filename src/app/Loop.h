// The UI thread's frame loop: platform events, panel events, a frame, the real-time log, termination requests.
// Until the GUI exists the frame is a plain fill that shows the loop is alive.
#pragma once

#include "base/os/Signals.h"
#include "hal/Platform.h"

#include <atomic>
#include <cstdint>
#include <memory>

namespace app
{
struct LoopOptions
{
    double runSeconds = 0.0; // 0 = until asked to quit
    double frameHz = 60.0;
};

struct LoopResult
{
    std::uint64_t frames = 0;
    std::uint64_t panelEvents = 0;
    int signal = 0;            // the termination signal that ended it
    bool windowClosed = false; // pumpEvents() returned false
};

class Loop
{
public:
    Loop(hal::Platform& platform, LoopOptions options, base::os::TerminationRequests* termination);
    ~Loop();
    // Runs on the calling (UI) thread.
    LoopResult run();
    // Asks run() to return after the current frame. [any]
    void quit() noexcept { quit_.store(true, std::memory_order_relaxed); }

private:
    void drawFrame(std::uint64_t frame);

    hal::Platform& platform_;
    LoopOptions options_;
    base::os::TerminationRequests* termination_;
    std::unique_ptr<hal::RenderSurface> surface_;
    std::atomic<bool> quit_ {false};
};
} // namespace app
