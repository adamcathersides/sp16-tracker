# platforms/pi5/io: the Pi 5's device-independent pieces — the evdev decoder and reader, GPIO buttons, DIN MIDI on a
# UART. Linux kernel interfaces only (no Pi needed), so they are built on every Linux target with <linux/gpio.h> and
# tests/unit/platform_pi5 runs them on the host; the pi5 platform links them.
deck_module(platform_pi5_io PLATFORM
    SOURCES
        Evdev.cpp
        GpioButtons.cpp
        UartMidi.cpp
    DEPS deck::hal deck::board_sp16)
