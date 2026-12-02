// A panel fed by inject(): the headless platform's scripted input, and the base of the desktop keyboard/virtual
// panel (which inject from the UI thread as window events arrive). Pad presses and releases also go to the
// TriggerSink at once, like the unit's reader thread does. inject() may be called from any thread.
#pragma once

#include "deck/os/Time.h"
#include "deck/base/rt/MpscQueue.h"
#include "deck/hal/Input.h"

#include <atomic>

namespace deck::platform::shared
{
class QueuedPanel : public hal::Panel
{
public:
    // The board's pad fast path index of a control (0-based, −1 = not a pad), e.g. sp16::padIndex; none = no fast path.
    using PadIndexFn = int (*)(hal::Control) noexcept;

    explicit QueuedPanel(hal::PanelCaps caps = {}, PadIndexFn padIndex = nullptr) : caps_(caps), padIndex_(padIndex) {}

    hal::PanelCaps caps() const noexcept override { return caps_; }
    base::Result<void> start(hal::TriggerSink* triggers) override
    {
        triggers_.store(triggers, std::memory_order_release);
        return {};
    }
    void stop() override { triggers_.store(nullptr, std::memory_order_release); }
    bool pop(hal::ControlEvent& out) noexcept override { return queue_.pop(out); }

    // False when the queue is full (the event is dropped).
    bool inject(hal::ControlEvent e) noexcept
    {
        if (e.timeNs == 0)
            e.timeNs = base::os::monotonicNs();
        if (const int pad = padIndex_ != nullptr ? padIndex_(e.control) : -1; pad >= 0)
            if (auto* t = triggers_.load(std::memory_order_acquire))
            {
                if (e.kind == hal::ControlEvent::Kind::Press)
                    t->padHit(pad, e.value, e.timeNs);
                else if (e.kind == hal::ControlEvent::Kind::Release)
                    t->padRelease(pad, e.timeNs);
            }
        return queue_.push(e);
    }

    // Convenience: a press followed by a release.
    void tap(hal::Control c, std::int16_t value = 127, std::uint8_t source = hal::kSourceScript) noexcept
    {
        inject({hal::ControlEvent::Kind::Press, c, value, source, 0});
        inject({hal::ControlEvent::Kind::Release, c, 0, source, 0});
    }

private:
    hal::PanelCaps caps_;
    PadIndexFn padIndex_ = nullptr;
    std::atomic<hal::TriggerSink*> triggers_ {nullptr};
    base::rt::MpscQueue<hal::ControlEvent, 512> queue_;
};
} // namespace deck::platform::shared
