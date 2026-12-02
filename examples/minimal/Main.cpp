// The smallest complete deck app: it names itself, creates the platform this build is for, describes the board, plays
// deck's test tone on the default audio device for a few seconds and echoes the controls that arrive meanwhile.
//
//   minimal [seconds] [key=value …]      settings go to the platform (audio_device=null, display=offscreen …)
#include "deck/boards/sp16/Controls.h"
#include "deck/hal/Platform.h"
#include "deck/hal/TestTone.h"

#include <cstdio>
#include <cstdlib>
#include <string>

int main(int argc, char** argv)
{
    namespace hal = deck::hal;
    const double seconds = argc > 1 ? std::atof(argv[1]) : 2.0;
    hal::PlatformSettings settings;
    for (int i = 2; i < argc; ++i)
        if (const std::string kv = argv[i]; kv.find('=') != std::string::npos)
            settings[kv.substr(0, kv.find('='))] = kv.substr(kv.find('=') + 1);

    auto created = hal::createPlatform({"minimal", "deck minimal"}, settings);
    if (! created)
    {
        std::fprintf(stderr, "no platform: %s (%s)\n", created.error().message.c_str(), created.error().detail.c_str());
        return 1;
    }
    hal::Platform& platform = *created.value();
    std::printf("platform %s: %s\nboard %s (%s)\n", std::string(platform.id()).c_str(), platform.describe().c_str(),
                std::string(platform.board().name).c_str(), std::string(platform.board().id).c_str());

    hal::AudioRequest request;
    request.id = settings.contains("audio_device") ? settings.at("audio_device")
                 : platform.id() == "headless"      ? "null"
                                                    : "default";
    auto device = platform.audio().open(request);
    if (! device)
    {
        std::fprintf(stderr, "no audio: %s\n", device.error().message.c_str());
        return 1;
    }
    hal::TestTone tone(440.0);
    if (auto started = device.value()->start(tone); ! started)
    {
        std::fprintf(stderr, "audio did not start: %s\n", started.error().message.c_str());
        return 1;
    }
    hal::Panel* panel = platform.panel();
    if (panel != nullptr)
        (void) panel->start(nullptr);

    const auto end = platform.clock().monotonicNs() + static_cast<std::int64_t>(seconds * 1e9);
    while (platform.clock().monotonicNs() < end && platform.pumpEvents())
    {
        hal::ControlEvent e;
        while (panel != nullptr && panel->pop(e))
            std::printf("%s %s %d\n", std::string(hal::kindName(e.kind)).c_str(),
                        std::string(deck::sp16::nameOf(e.control)).c_str(), e.value);
        platform.clock().sleepUntilNs(platform.clock().monotonicNs() + 10'000'000);
    }
    if (panel != nullptr)
        panel->stop();
    device.value()->stop();
    std::printf("played %llu periods\n", static_cast<unsigned long long>(tone.periods()));
    return 0;
}
