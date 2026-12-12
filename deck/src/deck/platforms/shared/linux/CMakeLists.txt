# platforms/shared/linux: Linux pieces shared by platforms/linux, platforms/sp16 and platforms/pi5 (ALSA, X11, netlink,
# evdev input). OS headers allowed.
find_package(PkgConfig REQUIRED)
pkg_check_modules(ALSA REQUIRED IMPORTED_TARGET alsa)
find_package(X11 REQUIRED)

deck_module(platform_shared_linux
    SOURCES
        audio/AlsaCards.cpp
        audio/AlsaPcmDevice.cpp
        display/EglSurface.cpp
        display/X11Window.cpp
        midi/RawMidi.cpp
        midi/SeqMidi.cpp
        system/LinuxStorage.cpp
        system/SysfsSensors.cpp
        system/Uevent.cpp
        input/Evdev.cpp
    DEPS deck::platform_shared deck::board_sp16
    LIBS PkgConfig::ALSA X11::X11 X11::Xext)
