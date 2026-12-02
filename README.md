# deck

The hardware, board and OS layer of the SP-16 apps, as one CMake package. An app codes against `deck::hal`, picks its
platform with one CMake variable and links one target; deck brings the audio and MIDI devices, the display, the panel
and touch input, storage, power, real-time threads and the toolchain for the TORAIZ SP-16.

deck comes out of [freesp16](https://github.com/freesp16/freesp16) (its `base`, `hal` and `platform` layers, history
kept) and is what freesp16 and [app-template](https://github.com/freesp16/app-template) build on.

## Platforms

| `DECK_PLATFORM` | What | State |
| --- | --- | --- |
| `sp16` | the TORAIZ SP-16: AK4458/AK4452 codecs, the analog filter loop, the panel over SPI, the touch strip, DIN MIDI, USB-B gadget, fb0 + Vivante GLES2 | implemented |
| `linux` | the Linux desktop: ALSA, JACK, X11 or Wayland, EGL GLES2, the SP-16 surface on the computer keyboard | implemented |
| `headless` | tests and CI: virtual clock, null / offline / file audio, loopback MIDI, offscreen display, a scripted panel | implemented |
| `pi5` | Raspberry Pi 5 without a desktop: the Linux audio and MIDI, DRM/KMS, evdev touch and keys, GPIO buttons, UART DIN MIDI ([platforms/pi5](platforms/pi5/README.md)) | implemented, hardware-untested |
| `macos`, `windows`, `android` | CoreAudio, ASIO / WASAPI, AAudio … | planned |

Empty `DECK_PLATFORM` = from the target system; the SP-16 toolchain file selects `sp16`.

## Use it from an app

```cmake
include(FetchContent)
FetchContent_Declare(deck
    GIT_REPOSITORY https://github.com/freesp16/deck.git
    GIT_TAG        v0.1.0
    FIND_PACKAGE_ARGS 0.1 CONFIG)   # an installed deck wins over the download
FetchContent_MakeAvailable(deck)

add_executable(my_app src/Main.cpp)
target_link_libraries(my_app PRIVATE deck::platform deck::board)
deck_app_info(my_app NAME "My App" VERSION 1.0.0 ID org.example.myapp ICON resources/icon.png)  # SP-16 boot menu
deck_deliverable(my_app)   # deliverables/<build>/my_app, stripped in Release
```

Work on deck and an app together with `-DFETCHCONTENT_SOURCE_DIR_DECK=/path/to/deck`.

```cpp
#include "deck/hal/Platform.h"

auto platform = deck::hal::createPlatform({"my_app", "My App"}, settings); // names folders, window, MIDI clients
```

[`examples/minimal`](examples/minimal/Main.cpp) is a complete app: platform, board, test tone, controls.

## Layout

| Path | Target | What |
| --- | --- | --- |
| `include/deck/base`, `src/base` | `deck::base` | real-time queues, SIMD, threads and roles, log, results, WAV writer |
| `include/deck/os`, `src/os/<os>` | `deck::os` (= `deck::base`) | the only OS boundary: threads, time, futex, poller, files, paths, processes, sockets |
| `include/deck/hal`, `src/hal` | `deck::hal` | the interfaces: audio, MIDI, display, input, storage, power, tuning, clock, platform, app identity |
| `include/deck/boards/sp16`, `src/boards` | `deck::board_sp16` (`deck::board`) | the SP-16's controls, ports, touch strip input and keyboard emulation |
| `include/deck/render`, `src/render` | `deck::render` | the GUI's 2D drawing: draw lists, damage, glyph atlas, software / GLES2 / offscreen renderers |
| `include/deck/midi` | `deck::midi` | the MIDI byte-stream parser and the DIN byte budget (header-only) |
| `include/deck/bootmenu`, `src/bootmenu` | `deck::bootmenu` | the boot menu's launcher protocol: the standby handoff |
| `platforms/<platform>` | `deck::platform` | the selected backend; `platforms/shared` holds what several backends use |
| `toolchains/sp16` | | the armel cross toolchain (Docker image), `sp16-armel.cmake`, the glibc check |
| `cmake/DeckApp.cmake` | | `deck_app_info()`, `deck_deliverable()` |

Namespaces follow: `deck::base` (with `deck::base::os`), `deck::hal`, `deck::sp16`, `deck::render`, `deck::midi`,
`deck::bootmenu`, `deck::platform::…`. Macros and options start with `DECK_`; `deck/Config.h` (generated) holds
`DECK_PLATFORM_*`, `DECK_OS_*`, `DECK_RT_CHECKS`.

## Build and test deck itself

```bash
cmake --preset linux-gcc && cmake --build --preset linux-gcc && ctest --preset linux-gcc
cmake --preset headless && cmake --build --preset headless && ctest --preset headless
scripts/sp16-build.sh       # the SP-16 build in the toolchain image, glibc ≤ 2.13 check
scripts/armel-check.sh      # the tests on the unit's ABI under qemu-arm
python3 tools/lint/check-deck.py
```

The toolchain image: `docker build -t sp16-toolchain:v2-gcc13 toolchains/sp16/`.

## Licence

AGPL-3.0-only or a commercial licence, like freesp16: see [LICENSING.md](LICENSING.md).
