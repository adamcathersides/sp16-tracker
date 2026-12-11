#include "deck/platforms/shared/audio/NullAudioDevice.h"

namespace deck::platform::shared
{
hal::AudioDeviceInfo NullAudioDevice::deviceInfo()
{
    hal::AudioDeviceInfo i;
    i.id = "null";
    i.name = "No audio output";
    i.kind = hal::AudioDeviceKind::Virtual;
    for (double r : {44100.0, 48000.0, 88200.0, 96000.0})
        i.layouts.push_back({r, 2, 2, {hal::SampleFormat::F32}});
    return i;
}
} // namespace deck::platform::shared
