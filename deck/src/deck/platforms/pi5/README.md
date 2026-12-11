# platforms/pi5 — Raspberry Pi 5

`DECK_PLATFORM=pi5`: the Pi 5 (BCM2712, four Cortex-A76, Raspberry Pi OS bookworm 64-bit) as an appliance, without a
desktop session. Under the Pi OS desktop, build the `linux` platform instead: it runs on the Pi's aarch64 as is.

| Service | On the Pi 5 |
| --- | --- |
| audio | ALSA (the Linux desktop's code): USB interfaces, I2S DAC/codec HATs, HDMI; JACK with `DECK_WITH_JACK`. The Pi 5 has no analog jack |
| MIDI | ALSA sequencer and raw MIDI, USB MIDI devices; DIN MIDI on the UARTs of `midi_uart=/dev/ttyAMA0,…` (31,250 baud) |
| screen | DRM/KMS full screen (`display/KmsDisplay`): dumb buffers for the software renderer, GBM + Mesa EGL for GLES2; `drm_device=`, `display_mode=WxH`, `display=none` |
| input | evdev: the touch screen (multi-touch), keyboards as the SP-16 surface, the power button as POWER; `gpio_buttons=gpiochip0:17:play,…` |
| tuning | `boards/Pi5Board.h`: audio on core 3, its DSP helper on core 1, MIDI and input on core 2 |
| storage, power, sensors, network | the Linux desktop's (XDG folders, logind and idle inhibitors, hwmon/cpufreq, interfaces); the backlight dims |

Setup on the Pi:

- the user in the `video`, `input`, `audio` and `gpio` groups (or a udev rule), no desktop session on the screen's
  card (boot to the console, or stop the display manager);
- `config.txt`: `dtoverlay=uart0` (or another UART) for DIN MIDI with the serial console off it, the HAT's overlay
  (`dtoverlay=hifiberry-dacplus` …) for I2S audio;
- the kernel command line: `isolcpus=1,3 nohz_full=1,3 rcu_nocbs=1,3` keeps the kernel off the audio cores.

Build on the Pi with `cmake --preset pi5`, or from an x86-64 host with `toolchains/pi5/pi5-aarch64.cmake` (preset
`pi5-cross`, a sysroot copied from the Pi in `PI5_SYSROOT`). The device-independent pieces (`io/`: evdev, GPIO
buttons, UART MIDI) are built and tested on every Linux build (`tests/unit/platform_pi5`).

Hardware-untested: the code runs on an x86-64 Linux host (where a desktop session owns the screen); the Pi itself is
still to be tried.
