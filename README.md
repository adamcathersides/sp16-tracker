# deck

The hardware, board and OS layer of the SP-16 apps, as one CMake package. An app codes against `deck::hal`, picks its
platform with one CMake variable and links one target; deck brings the audio and MIDI devices, the display, the panel
and touch input, storage, power, real-time threads and the toolchain for the TORAIZ SP-16.

deck comes out of [freesp16](https://github.com/freesp16/freesp16) (its `base`, `hal` and `platform` layers, history
kept) and is what freesp16 and [app-template](https://github.com/freesp16/app-template) build on.

## Platforms

| `DECK_PLATFORM` | What | State |
| --- | --- | --- |
| `sp16` | the TORAIZ SP-16: AK4458/AK4452 codecs, the analog filter loop, the panel over SPI, the touch strip, DIN MIDI, USB-B gadget, fb0 + Vivante GLES2; the same build drives the DJS-1000 (detected at start-up) | implemented |
| `linux` | the Linux desktop: ALSA, JACK, X11 or Wayland, EGL GLES2, the SP-16 surface on the computer keyboard | implemented |
| `headless` | tests and CI: virtual clock, null / offline / file audio, loopback MIDI, offscreen display, a scripted panel | implemented |
| `pi5` | Raspberry Pi 5 without a desktop: the Linux audio and MIDI, DRM/KMS, evdev touch and keys, GPIO buttons, UART DIN MIDI ([src/deck/platforms/pi5](src/deck/platforms/pi5/README.md)) | implemented, hardware-untested |
| `macos`, `windows`, `android` | CoreAudio, ASIO / WASAPI, AAudio … | planned |

Empty `DECK_PLATFORM` = from the target system; the SP-16 toolchain file selects `sp16`.

## Use it from an app

```cmake
include(FetchContent)
FetchContent_Declare(deck
    GIT_REPOSITORY https://github.com/freesp16/deck.git
    GIT_TAG        main             # a release tag once v0.1.0 is out
    FIND_PACKAGE_ARGS 0.1 CONFIG)   # an installed deck wins over the download
FetchContent_MakeAvailable(deck)

deck_add_app(my_app NAME "My App" VERSION 1.0.0 ID org.example.myapp ICON resources/icon.png
             SOURCES src/Main.cpp)   # links deck::platform, deck::board, deck::runtime
```

`deck_add_app()` also makes what the platform ships: on the SP-16 the boot menu's app-info note and
`deliverables/<build>/my_app` (stripped in Release); on `linux` a `my_app_appdir` target (an AppDir, and an AppImage
when `appimagetool` is installed); on `pi5` a `my_app_deb` target (a .deb with a systemd unit that starts the app full
screen at boot once enabled). An existing executable gets the same with `deck_package_app()`.

Work on deck and an app together with `-DFETCHCONTENT_SOURCE_DIR_DECK=/path/to/deck`.

```cpp
#include "deck/hal/Platform.h"
#include "deck/runtime/Main.h"
#include "deck/runtime/Settings.h"

int run(std::span<const char* const> args)
{
    auto settings = deck::runtime::parseCommandLine(args).value();      // then the boot menu's MY_APP_<KEY> variables
    deck::runtime::mergeAppEnvironment("my_app", settings);
    auto platform = deck::hal::createPlatform({"my_app", "My App"}, settings); // names folders, window, MIDI clients
    …                                                                     // deck::runtime::Loop runs the frames
}
DECK_MAIN(run)
```

[`examples/minimal`](examples/minimal/Main.cpp) is a complete app: settings, platform, board, test tone, the frame
loop. `scripts/consumer-check.sh [platform]` builds it as an app would, through FetchContent and through
`find_package()` of an installed deck.

## Layout

| Path | Target | What |
| --- | --- | --- |
| `src/deck/base` | `deck::base` | real-time queues, SIMD, threads and roles, log, results, WAV writer |
| `src/deck/os`, `src/deck/os/<os>` | `deck::os` (= `deck::base`) | the only OS boundary: threads, time, futex, poller, files, paths, processes, sockets |
| `src/deck/hal` | `deck::hal` | the interfaces: audio, MIDI, display, input, storage, power, tuning, clock, platform, app identity |
| `src/deck/boards/sp16` | `deck::board_sp16` (`deck::board`) | the SP-16 family's controls (the DJS-1000's included), ports, touch strip input and keyboard emulation |
| `src/deck/boards/djs1000` | (in `deck::board_sp16`) | the DJS-1000: its id, screen, and the family's control names |
| `src/deck/render` | `deck::render` | the GUI's 2D drawing: draw lists, damage, glyph atlas, software / GLES2 / offscreen renderers |
| `src/deck/midi` | `deck::midi` | the MIDI byte-stream parser and the DIN byte budget (header-only) |
| `src/deck/bootmenu` | `deck::bootmenu` | the boot menu's launcher protocol: the standby handoff |
| `src/deck/runtime` | `deck::runtime` | `DECK_MAIN`, settings (command line, the boot menu's environment, a file), the frame loop |
| `src/deck/platforms/<platform>` | `deck::platform` | the selected backend; `src/deck/platforms/shared` holds what several backends use |
| `src/deck/platforms/headless` | `deck::platform_headless` | built in every configuration: tests create it next to the real platform |
| `toolchains/sp16` | | the armel cross toolchain (Docker image), `sp16-armel.cmake`, the glibc check |
| `cmake/DeckApp.cmake`, `cmake/package` | | `deck_add_app()`, `deck_package_app()`, `deck_app_info()`, `deck_deliverable()` |

All the library code is under `src/deck/`: each module keeps its headers next to its sources, and `src/` is the
one include root, so deck, its tests and the apps write `#include "deck/hal/Platform.h"` and a backend's own headers
as `"deck/platforms/<p>/…"`.

Namespaces follow: `deck::base` (with `deck::base::os`), `deck::hal`, `deck::sp16`, `deck::render`, `deck::midi`,
`deck::bootmenu`, `deck::runtime`, `deck::platform::…`. Macros and options start with `DECK_`; `deck/Config.h` (generated) holds
`DECK_PLATFORM_*`, `DECK_OS_*`, `DECK_RT_CHECKS`.

## Build and test deck itself

```bash
cmake --preset linux-gcc && cmake --build --preset linux-gcc && ctest --preset linux-gcc
cmake --preset headless && cmake --build --preset headless && ctest --preset headless
scripts/sp16-build.sh       # the SP-16 build in the toolchain image, glibc ≤ 2.13 check
scripts/armel-check.sh      # the tests on the unit's ABI under qemu-arm
scripts/consumer-check.sh   # the example built as an app: FetchContent and find_package()
python3 tools/lint/check-deck.py
```

`ctest -L contract` runs the hal contract suite (`tests/contract`) on the build's platform; real devices are opt-in:
`DECK_CONTRACT_AUDIO=1` (the default sound card), `DECK_CONTRACT_DISPLAY=x11|offscreen|…`. Each platform's state is
in [docs/platforms.md](docs/platforms.md); a new one follows [docs/porting.md](docs/porting.md).

The toolchain image: `docker build -t sp16-toolchain:v2-gcc13 toolchains/sp16/`.

## Licence

AGPL-3.0-only or a commercial licence, like freesp16: see [LICENSING.md](LICENSING.md).
