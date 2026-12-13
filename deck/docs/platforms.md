# Platform matrix

What each `DECK_PLATFORM` implements today, service by service. Every backend implements the same `deck::hal`
interfaces; an absent device returns null (`Platform::display()`, `panel()`, `strip()` …) and the contract suite
(`tests/contract`) skips what a platform does not offer.

| Service | `sp16` | `linux` | `headless` |
| --- | --- | --- | --- |
| Audio | ALSA: AK4458 TDM16 + AK4452 codec group, analog filter loop, USB class-compliant interfaces | ALSA PCM, JACK (loaded at run time) | null, offline, file:\<wav\> |
| MIDI | /dev/din_midi, USB-B gadget, USB-A rawmidi, hardware THRU | ALSA seq + rawmidi, JACK MIDI | loopback loop:1…4 |
| Display | /dev/fb0 RGB565, Vivante GLES2 or soft | X11 or Wayland, EGL GLES2 or shm | memory surface (`display=offscreen`) |
| Touch and pointer | LCD touch decoder + calibration file | XI2, wl_touch | scripted |
| Panel / strip | SPI panel link (+ `setPadCurve`), AD7147 strip | key map + Ctrl+wheel strip emulation | scripted (`QueuedPanel::inject`) |
| Storage | /root/data/\<id\>, eMMC, USB sticks | XDG folders, mountinfo, udisks eject | one temp tree (`data_root`) |
| Power | HardMute, backlight dim, the boot menu's standby (`deck::bootmenu`) | logind and idle inhibitors (DBus) | no-op |
| Tuning | core map, IRQ + kthread pinning, mlock | rtkit or SCHED_FIFO, mlock | none |
| Sensors | SoC temperature, cpufreq | hwmon, cpufreq | null |
| Screen (board) | 800 × 480 LCD | the SP-16's, scaled to the window | the SP-16's |
| Units (boards) | the SP-16 and the DJS-1000, detected at start-up (`unit=`, `BOOTMENU_UNIT`, the stock DJS-1000 program) | the SP-16 surface | the SP-16 surface |
| State | implemented | implemented | implemented |

`macos`, `windows` and `android` are planned (the integration plan's platform order: macOS, then Windows, then
Android); `DECK_PLATFORM` names them and stops at configure until they exist.

## OS layer (`src/deck/os`)

| | posix + linux (sp16, linux, headless) | macos | windows | android |
| --- | --- | --- | --- | --- |
| Time, timer | clock_gettime, timerfd | planned | planned | the linux code (bionic) |
| WaitWord | futex | planned | planned | futex |
| Mutex (PI) | pthread PI | planned | planned | pthread PI |
| Poller, event | epoll, eventfd | planned | planned | epoll, eventfd |
| Thread | pthread, SCHED_FIFO, affinity, rtkit | planned | planned | pthread |
| Signals, crash | signalfd, crash reporter | planned | planned | sigaction |
| File, paths | fsync, flock, mmap, XDG | planned | planned | paths from Java |
| DynLib, process, socket | dlopen, posix_spawn, BSD sockets | the posix code | planned | the posix code |
