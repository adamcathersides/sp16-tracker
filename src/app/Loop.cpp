#include "app/Loop.h"

#include "base/Log.h"

#include <cstring>

namespace app
{
Loop::Loop(hal::Platform& platform, LoopOptions options, base::os::TerminationRequests* termination)
    : platform_(platform), options_(options), termination_(termination)
{
    if (auto* d = platform_.display())
    {
        if (auto s = d->createSurface(hal::RenderBackend::Soft))
            surface_ = std::move(s.value());
        else
            APP_LOG_ERROR("loop", "no render surface: %s (%s)", s.error().message.c_str(), s.error().detail.c_str());
        options_.frameHz = d->mode().refreshHz > 0 ? d->mode().refreshHz : options_.frameHz;
    }
}

Loop::~Loop() = default;

void Loop::drawFrame(std::uint64_t frame)
{
    if (! surface_)
        return;
    auto* fb = surface_->backBuffer();
    if (fb == nullptr || fb->pixels == nullptr)
        return;
    // A dark background with a slowly moving bar along the bottom: the loop is alive.
    const int w = fb->size.width, h = fb->size.height;
    const int barX = static_cast<int>((frame * 4) % static_cast<std::uint64_t>(w > 0 ? w : 1));
    for (int y = 0; y < h; ++y)
    {
        auto* row = reinterpret_cast<std::uint32_t*>(static_cast<std::uint8_t*>(fb->pixels) + y * fb->strideBytes);
        if (fb->format == hal::PixelFormat::Xrgb8888)
            for (int x = 0; x < w; ++x)
                row[x] = (y >= h - 6 && x >= barX && x < barX + 80) ? 0x00E05A1Eu : 0x00141418u;
    }
    surface_->present({});
}

LoopResult Loop::run()
{
    LoopResult r;
    auto& clock = platform_.clock();
    const auto start = clock.monotonicNs();
    const auto frameNs = static_cast<std::int64_t>(1e9 / options_.frameHz);
    const auto endNs = options_.runSeconds > 0 ? start + static_cast<std::int64_t>(options_.runSeconds * 1e9) : 0;
    auto next = start;
    auto* panel = platform_.panel();
    while (! quit_.load(std::memory_order_relaxed))
    {
        if (! platform_.pumpEvents())
        {
            r.windowClosed = true;
            break;
        }
        if (panel != nullptr)
        {
            hal::ControlEvent e;
            while (panel->pop(e))
            {
                ++r.panelEvents;
                APP_LOG_DEBUG("input", "%s %.*s %d (source %u)", hal::kindName(e.kind).data(),
                              static_cast<int>(hal::nameOf(e.control).size()), hal::nameOf(e.control).data(), e.value,
                              e.source);
            }
        }
        if (frameHook_)
            frameHook_();
        drawFrame(r.frames++);
        base::Log::instance().drainRealtime();
        if (termination_ != nullptr)
            if (const int sig = termination_->consume(); sig != 0)
            {
                r.signal = sig;
                break;
            }
        if (endNs != 0 && clock.monotonicNs() >= endNs)
            break;
        next += frameNs;
        const auto now = clock.monotonicNs();
        if (now - next > 4 * frameNs)
            next = now; // fell behind (debugger, suspend): do not run a burst of frames
        clock.sleepUntilNs(next);
    }
    return r;
}
} // namespace app
