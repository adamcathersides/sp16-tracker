// freesp16 entry point: settings from the command line, then app::run (plan §14).
#include "app/Bootstrap.h"
#include "app/Settings.h"

#include <cstdio>
#include <span>

int main(int argc, char** argv)
{
    auto settings = app::parseCommandLine(std::span<const char* const>(argv + 1, static_cast<std::size_t>(argc - 1)));
    if (! settings)
    {
        std::fprintf(stderr, "freesp16: %s: %s\n%s", settings.error().message.c_str(), settings.error().detail.c_str(),
                     app::usage());
        return 2;
    }
    return app::run(std::move(settings.value()));
}
