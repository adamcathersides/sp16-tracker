// freesp16 entry point: settings from the command line, then app::run (plan §14); or the CLAP probe process.
#include "app/Bootstrap.h"
#include "app/Settings.h"
#include "deck/runtime/Main.h"
#include "plugin/scan/Probe.h"
#include "plugin/scan/ScanTool.h"

#include <cstdio>
#include <span>
#include <string_view>
#include <utility>

namespace
{
int run(std::span<const char* const> args)
{
    // The CLAP scanner's probe process (plugin/scan): load one plug-in binary in isolation, report, exit.
    if (! args.empty() && std::string_view(args[0]) == plugin::scan::kProbeFlag)
        return plugin::scan::probeMain(args.subspan(1));
    if (! args.empty() && std::string_view(args[0]) == plugin::scan::kScanFlag)
        return plugin::scan::scanMain(args.subspan(1));
    auto settings = app::parseCommandLine(args);
    if (! settings)
    {
        std::fprintf(stderr, "freesp16: %s: %s\n%s", settings.error().message.c_str(), settings.error().detail.c_str(),
                     app::usage());
        return 2;
    }
    return app::run(std::move(settings.value()));
}
} // namespace

DECK_MAIN(run)
