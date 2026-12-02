# platforms/pi5 — planned

The Raspberry Pi 5 (BCM2712, four Cortex-A76, Raspberry Pi OS bookworm 64-bit). Mostly the Linux code
(`platforms/shared/linux`, `platforms/linux`): ALSA for USB interfaces, I2S DAC/codec HATs and HDMI (the Pi 5 has no
analog audio jack), ALSA sequencer and raw MIDI, sysfs sensors, the Linux storage. New for the Pi:

- display: DRM/KMS + GBM + EGL GLES2 on the V3D GPU, full screen with no desktop session (`DECK_PI5_DISPLAY=kms`, the
  default); Wayland or X11 under the Pi OS desktop through the linux backend's windows;
- input: evdev multi-touch (the official DSI touch display, USB touch screens), keys, the power button (KEY_POWER);
- HAT controllers over gpiochip, spidev and i2c-dev (`SpiDevice` reused), DIN MIDI on a UART at 31,250 baud (to
  verify on hardware);
- tuning: one isolated core for audio (isolcpus), SCHED_FIFO + mlock; an RT kernel optional;
- `toolchains/pi5` (aarch64, Pi OS bookworm sysroot) and a `.deb` with an optional systemd unit for kiosk start.

Configuring with `-DDECK_PLATFORM=pi5` stops with "planned, not implemented yet".
