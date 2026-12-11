// Touch input fed by inject() (desktop pointer as touch, scripted touches in tests). Any thread may inject.
#pragma once

#include "deck/base/rt/MpscQueue.h"
#include "deck/hal/Input.h"

namespace deck::platform::shared
{
class QueuedTouch final : public hal::TouchInput
{
public:
    bool pop(hal::TouchEvent& out) noexcept override { return queue_.pop(out); }
    bool inject(const hal::TouchEvent& e) noexcept { return queue_.push(e); }

private:
    base::rt::MpscQueue<hal::TouchEvent, 256> queue_;
};
} // namespace deck::platform::shared
