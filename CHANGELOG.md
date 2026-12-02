# Changelog

## Unreleased — 0.1.0

### Added
- deck as its own repository: freesp16's `base`, `hal` and `platform` layers with their history, as the CMake package
  `deck` (targets `deck::base`/`deck::os`, `deck::hal`, `deck::board_sp16`/`deck::board`, `deck::platform`).
- `DECK_PLATFORM` = `sp16 | linux | headless` (empty: from the target system); `imx6` is accepted as the old name.
- `deck/Config.h` (generated): `DECK_VERSION_*`, `DECK_PLATFORM_*`, `DECK_OS_*`, `DECK_RT_CHECKS`.
- `deck::hal::TestTone`, `deck_app_info()`, `deck_deliverable()`, `examples/minimal`, `scripts/sp16-build.sh`,
  `scripts/armel-check.sh`, `tools/lint/check-deck.py`, install + `find_package(deck CONFIG)`.

- The Raspberry Pi 5 platform (`DECK_PLATFORM=pi5`): DRM/KMS screen (dumb buffers, GBM + EGL), evdev touch and
  keyboards, GPIO buttons as controls, DIN MIDI on UARTs, the Pi's core map; `toolchains/pi5/pi5-aarch64.cmake`,
  presets `pi5` and `pi5-cross`. Hardware-untested.
- From app-template: `hal::AudioStats` errors / drops / gaps, `hal::AudioDevice::describe()`, the SP-16 codec group's
  main-stream restart, `hal::AnalogLoop::selectThru()`.
- Shared extras both apps carried: `deck::render` (the GUI's drawing; text sizes set by the app, an embedded atlas
  registered with `GlyphAtlas::setEmbedded()`), `deck::midi` (`Parser`, `DinBudget`), `deck::bootmenu`
  (`StandbyHandoff`), and `deck::sp16::StripInput` (the touch strip as control events) in the board.
- `platforms/pi5/io` is built only where `<linux/gpio.h>` exists (not with the SP-16 toolchain's kernel headers).

### Porting notes (from freesp16's layers)
- Namespaces `base`, `hal`, `sp16`, `platform` are now `deck::base`, `deck::hal`, `deck::sp16`, `deck::platform`.
- Includes `"base/…"`, `"base/os/…"`, `"hal/…"`, `"boards/…"` are now `"deck/base/…"`, `"deck/os/…"`, `"deck/hal/…"`,
  `"deck/boards/…"`; a platform's own headers are `"platforms/<p>/…"`.
- Macros `APP_*` are `DECK_*`; `APP_LINUX_JACK` / `APP_LINUX_WAYLAND` are `DECK_WITH_JACK` / `DECK_WITH_WAYLAND`.
