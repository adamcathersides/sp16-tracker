// The null device: a real-time paced period thread whose outputs go nowhere. The engine runs exactly as with a sound
// card (headless smoke tests, a desktop without audio).
#pragma once

#include "deck/platforms/shared/audio/PacedAudioDevice.h"

namespace deck::platform::shared
{
class NullAudioDevice final : public PacedAudioDevice
{
public:
    using PacedAudioDevice::PacedAudioDevice;

    static hal::AudioDeviceInfo deviceInfo();

protected:
    void deliver(const PlanarBuffers&) noexcept override {}
};
} // namespace deck::platform::shared
