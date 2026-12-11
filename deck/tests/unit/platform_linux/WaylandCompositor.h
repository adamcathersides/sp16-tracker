// A Wayland compositor for tests: a private headless KWin (kwin_wayland --virtual, 1920 × 1200) when it is installed,
// else the session's ($WAYLAND_DISPLAY), else none (ok = false). DECK_TEST_WAYLAND=session uses the session's even
// when KWin is installed.
#pragma once

#include "deck/os/Process.h"
#include "deck/os/Time.h"
#include "deck/platforms/linux/display/WaylandWindow.h"

#include <signal.h>
#include <unistd.h>

#include <filesystem>
#include <optional>
#include <string>

namespace test_wayland
{
struct Compositor
{
    std::optional<deck::base::os::Child> kwin;
    std::string socket; // empty: $WAYLAND_DISPLAY
    bool ok = false;

    Compositor()
    {
        const auto runtime = deck::base::os::environment("XDG_RUNTIME_DIR");
        const bool session = deck::base::os::environment("DECK_TEST_WAYLAND").value_or("") == "session";
        if (runtime && ! session && ::access("/usr/bin/kwin_wayland", X_OK) == 0)
        {
            const std::string name = "decktest-test-" + std::to_string(deck::base::os::processId());
            auto child = deck::base::os::Child::spawn("/usr/bin/kwin_wayland",
                                                {"--virtual", "--socket", name, "--width", "1920", "--height", "1200"},
                                                "/dev/null");
            if (child)
            {
                kwin.emplace(std::move(child.value()));
                const auto deadline = deck::base::os::monotonicNs() + 10'000'000'000LL;
                while (deck::base::os::monotonicNs() < deadline && ! ok)
                {
                    int w = 0, h = 0;
                    ok = std::filesystem::exists(*runtime + "/" + name) &&
                         deck::platform::linux_desktop::waylandScreenSize(w, h, name);
                    if (! ok)
                        ::usleep(50'000);
                }
                if (ok)
                {
                    socket = name;
                    return;
                }
                stop();
            }
        }
        int w = 0, h = 0;
        ok = deck::base::os::environment("WAYLAND_DISPLAY").has_value() &&
             deck::platform::linux_desktop::waylandScreenSize(w, h);
    }
    ~Compositor() { stop(); }

    void stop()
    {
        if (kwin)
        {
            ::kill(static_cast<pid_t>(kwin->pid()), SIGTERM);
            if (! kwin->wait(5'000'000'000LL))
                kwin->kill();
            kwin.reset();
        }
    }
};
} // namespace test_wayland
