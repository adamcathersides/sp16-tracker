// The smallest complete deck app: it names itself, reads its settings (command line, then the boot menu's
// environment), creates the platform this build is for, plays deck's test tone on the default audio device and runs
// deck's frame loop for a few seconds, echoing the controls that arrive meanwhile.
//
//   minimal [--seconds=<s>] [--<key>=<value> …]     the other settings go to the platform (audio_device=null,
//                                                   display=offscreen …); MINIMAL_<KEY>=<value> in the environment too
#include "deck/boards/sp16/Controls.h"
#include "deck/hal/Platform.h"
#include "deck/hal/TestTone.h"
#include "deck/os/Signals.h"
#include "deck/runtime/Loop.h"
#include "deck/runtime/Main.h"
#include "deck/runtime/Settings.h"

#include <cstdio>
#include <span>
#include <string>

namespace
{
namespace hal = deck::hal;
namespace runtime = deck::runtime;

int run(std::span<const char* const> args)
{
    auto parsed = runtime::parseCommandLine(args);
    if (! parsed)
    {
        std::fprintf(stderr, "minimal: %s: %s\n", parsed.error().message.c_str(), parsed.error().detail.c_str());
        return 2;
    }
    auto settings = std::move(parsed.value());
    runtime::mergeAppEnvironment("minimal", settings);
    deck::base::os::TerminationRequests termination; // before any thread: Ctrl+C ends the loop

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
    request.id = runtime::get(settings, "audio_device", platform.id() == "headless" ? "null" : "default");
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
    if (auto* panel = platform.panel())
        (void) panel->start(nullptr);

    runtime::Loop loop(platform, {.runSeconds = runtime::getNumber(settings, "seconds", 2.0)}, &termination);
    loop.setControlHook([](const hal::ControlEvent& e) {
        std::printf("%s %s %d\n", std::string(hal::kindName(e.kind)).c_str(),
                    std::string(deck::sp16::nameOf(e.control)).c_str(), e.value);
    });
    const auto result = loop.run();

    if (auto* panel = platform.panel())
        panel->stop();
    device.value()->stop();
    std::printf("%llu frames, played %llu periods\n", static_cast<unsigned long long>(result.frames),
                static_cast<unsigned long long>(tone.periods()));
    return 0;
}
} // namespace

DECK_MAIN(run)
