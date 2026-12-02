# Changelog

## Unreleased — 0.1.0

### Added
- deck as its own repository: freesp16's `base`, `hal` and `platform` layers with their history, as the CMake package
  `deck` (targets `deck::base`/`deck::os`, `deck::hal`, `deck::board_sp16`/`deck::board`, `deck::platform`).
- `DECK_PLATFORM` = `sp16 | linux | headless` (empty: from the target system); `imx6` is accepted as the old name.
- `deck/Config.h` (generated): `DECK_VERSION_*`, `DECK_PLATFORM_*`, `DECK_OS_*`, `DECK_RT_CHECKS`.
- `deck::hal::TestTone`, `deck_app_info()`, `deck_deliverable()`, `examples/minimal`, `scripts/sp16-build.sh`,
  `scripts/armel-check.sh`, `tools/lint/check-deck.py`, install + `find_package(deck CONFIG)`.

### Porting notes (from freesp16's layers)
- Namespaces `base`, `hal`, `sp16`, `platform` are now `deck::base`, `deck::hal`, `deck::sp16`, `deck::platform`.
- Includes `"base/…"`, `"base/os/…"`, `"hal/…"`, `"boards/…"` are now `"deck/base/…"`, `"deck/os/…"`, `"deck/hal/…"`,
  `"deck/boards/…"`; a platform's own headers are `"platforms/<p>/…"`.
- Macros `APP_*` are `DECK_*`; `APP_LINUX_JACK` / `APP_LINUX_WAYLAND` are `DECK_WITH_JACK` / `DECK_WITH_WAYLAND`.
