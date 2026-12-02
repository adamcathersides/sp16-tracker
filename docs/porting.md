# Porting deck to a new platform

A platform is two folders and a line of CMake, finished when it passes the contract suite. Linux-like systems reuse
almost everything (the Pi 5 took `src/deck/platforms/pi5` only); a new OS also needs its `src/deck/os/<os>` layer.
Every path below is under `src/deck/`, and code includes it from `src/` (`"deck/platforms/<name>/…"`).

## 1. The OS layer (new OS only)

`os/*.h` is deck's only OS boundary: threads, time, timers, WaitWord, Mutex, Poller, Event, files,
paths, DynLib, process, signals, sockets, CPU and FPU. Implement each header in `os/<os>/` (or reuse
`os/posix/`) and make `cmake/DeckPlatform.cmake` resolve `DECK_OS` for the system. `tests/unit/base_os` is the
portability gate: it must pass before anything above it.

Nothing outside `os/` may include an OS header; `tools/lint/check-deck.py` enforces the layers.

## 2. The backend (`platforms/<name>/`)

- A `hal::Platform` subclass: `id()`, `describe()`, `caps()`, `board()` and the services (`audio()`, `midi()`,
  `storage()`, `power()`, `sensors()`, `tuning()`, `threadMap()`, the optional devices). Start from
  `platforms/headless`, then replace one service at a time.
- `deck::platform::<name>::create(settings)`, the backend's own factory, and `hal::createPlatform()`, which sets the
  app identity and calls it. Read settings with `shared::setting(settings, key, fallback)`; read who the app is with
  `hal::appIdentity()` (folders, window title, client names), never a fixed name.
- The board: `hal::BoardProfile` with the outputs and inputs present and the logical screen
  (`screenWidth/screenHeight`). Platforms that run the SP-16 surface take `sp16::kScreenWidth/Height`.
- A thread map for the machine's cores (`boards/*.h`, see `platforms/pi5/boards/Pi5Board.h`).
- `platforms/shared` (software audio devices, loopback MIDI, memory surfaces, the queued panel, basic storage,
  desktop tuning) is OS- and board-neutral; `platforms/shared/linux` adds the ALSA, X11 and EGL pieces the Linux
  platforms share.
- Device-independent code (codecs, decoders, link protocols) goes in its own module built on every host
  (`platforms/sp16/io`, `platforms/pi5/io`) so its tests run in CI without the hardware.

## 3. CMake

- `platforms/<name>/CMakeLists.txt`: `deck_module(platform SOURCES … DEPS … LIBS …)`.
- Add the name to `_deck_implemented` in `cmake/DeckPlatform.cmake` (and its `DECK_PLATFORM_<name>` macro to
  `cmake/Config.h.in`), a configure preset, and the packaging in `deck_package_app()` (`cmake/DeckApp.cmake`).
- System libraries the backend links must also be found in `cmake/deckConfig.cmake.in`, so an installed deck works.

## 4. Done when

- `ctest -L contract` passes on the target, with its real devices (`DECK_CONTRACT_AUDIO=1`,
  `DECK_CONTRACT_DISPLAY=…`), at the buffer size the plan sets for it, without xruns for 10 minutes;
- `scripts/consumer-check.sh <name>` passes (FetchContent and `find_package()`);
- the platform has a CI job and a row in [platforms.md](platforms.md).
