// The program's entry point, the same in every app on every platform:
//
//   int run(std::span<const char* const> args) { … }   // the command line without the program's name
//   DECK_MAIN(run)
//
// On sp16, linux, pi5 and headless it expands to main(). Platforms whose system owns the entry point (macOS, Windows,
// Android, not built yet) will run their event loop on the main thread and call `run` from it, so an app that pumps
// its events through hal::Platform::pumpEvents() on the thread `run` is called on needs no change there.
#pragma once

#include "deck/Config.h"

#include <cstddef>
#include <span>

namespace deck::runtime
{
using MainFn = int (*)(std::span<const char* const> args);

inline int runMain(int argc, char** argv, MainFn fn)
{
    const auto n = argc > 1 ? static_cast<std::size_t>(argc - 1) : std::size_t {0};
    return fn(std::span<const char* const>(argv + (argc > 0 ? 1 : 0), n));
}
} // namespace deck::runtime

#if DECK_OS_linux
#define DECK_MAIN(fn)                                                                                                  \
    int main(int argc, char** argv) { return ::deck::runtime::runMain(argc, argv, (fn)); }
#else
#error "DECK_MAIN: this OS has no entry point yet"
#endif
