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
- `deck::runtime`: `DECK_MAIN`, the settings both apps merged the same way (command line, the boot menu's
  `<PREFIX>_<KEY>` environment, a settings file), and freesp16's frame loop (`runtime::Loop`).
- `deck_add_app()` / `deck_package_app()`: the executable plus what each platform ships (SP-16 note and deliverable,
  Linux AppDir / AppImage, Pi 5 .deb with a systemd kiosk unit); `scripts/consumer-check.sh` builds the example
  through FetchContent and through `find_package()`.
- `deck::platform_headless` in every build, and a named factory per backend (`deck::platform::<p>::create()`).
- `hal::BoardProfile::screenWidth/screenHeight` (the board's logical screen, no more 800 x 480 in the platforms) and
  `hal::Panel::setPadCurve()` (PAD THRESHOLD / SENSITIVITY in the SP-16 panel's decoder).
- The DJS-1000 (Jérémi Panneton's port, tested on his unit): the `sp16` platform detects the unit (`unit=`,
  `BOOTMENU_UNIT`, the stock DJS-1000 program) and drives either with one build. The DJS-1000's panel map (little-endian
  words, the DJ section's button byte, 2-bit lamps, its TX flags and start-up flag), its codec routing (stereo MAIN on
  `ak4452audio,1`, PHONES scaled by the front knob, outputs muted until a stream runs), its board profile, and 11
  controls appended to the family's table (`sp16::Control::TempoFader` …; `djs1000::Control` names the same).
  `deck/boards/djs1000/Board.h`. Hardware-untested in this form.
- Every file of the library is under `src/deck/` (headers next to their sources, the platforms in
  `src/deck/platforms/`); `src/` is the one include root. A backend's own headers are `"deck/platforms/<p>/…"`
  (were `"platforms/<p>/…"`), and installed with the rest under `include/deck/`. `deck_module()` lost `PLATFORM`.
- `platforms/pi5/io` is built only where `<linux/gpio.h>` exists (not with the SP-16 toolchain's kernel headers).

- `deck::audioio`: an app's audio devices as logical channels. `AudioIo` opens a master device and secondaries (USB
  interfaces), each with a patch between its channels and the app's logical ones; the app's `audioio::Client` gets
  only logical channels (an unpatched one is null). Rate conversion for a master off the app's rate, drift-locked
  bridges for the secondaries, and the device manager (`setWanted`, `setPatch`, `repatch`) come with it.
- `os::volumeId()` (the volume a path is on), `os::InputFile` (positional reads without access-time writes, a
  sequential hint, pages dropped after the read), `os::KeepDenormalMode`.
- SP-16 hardening (ideas after livesp16, rewritten): directory syncs fail on EIO/EROFS; USB STOP never unmounts the
  boot menu's stick (`hal::Volume::system`); temp files on the boot menu's RAM disk; 64-bit file offsets; the
  backlight and DIN MIDI ioctls checked against their char devices; the strip opens without the reset that slept 2 s;
  `MCL_CURRENT` only; default-NaN floats; the audio stream and recorder on core 2, the watchdog on core 0, DSP on
  core 3; a bounded codec stop; NEON TDM packing with TPDF dither (`dither=0` off, never on digital silence); capture
  fades over gaps; HP CUTOFF glide; soft page flip where the frame buffer has two pages; touch deadband and strip
  release hold; optional LTO (`DECK_LTO`), an -O2/-O3 guard and a float-ABI check for the unit build.

### Changed
- The SP-16 codec group returns the analog filter in phase (its return gain is negative): apps no longer invert it.

### Fixed
- SP-16 audio start-up: about 1 start in 3 fell into ~100 xruns over ~10 s, sometimes with MAIN silent. The codec
  group now prepares and prefills every stream, lets the audio thread write its first period and start them all
  together (no stream starts by itself), and reopens the streams after a MAIN error (drop + prepare left the DMA at
  its old position, so each restart xran again). A full MAIN buffer (`-EAGAIN` from the kernel although MAIN is
  blocking) is waited for with `snd_pcm_wait()` instead of retried, which kept the audio core at 100 %. On the unit:
  20 of 20 clean starts; a forced 50 ms stall costs one xrun.

### Porting notes (from freesp16's layers)
- Namespaces `base`, `hal`, `sp16`, `platform` are now `deck::base`, `deck::hal`, `deck::sp16`, `deck::platform`.
- Includes `"base/…"`, `"base/os/…"`, `"hal/…"`, `"boards/…"` are now `"deck/base/…"`, `"deck/os/…"`, `"deck/hal/…"`,
  `"deck/boards/…"`; a platform's own headers are `"platforms/<p>/…"`.
- Macros `APP_*` are `DECK_*`; `APP_LINUX_JACK` / `APP_LINUX_WAYLAND` are `DECK_WITH_JACK` / `DECK_WITH_WAYLAND`.
