# platform/linux: the Linux desktop (plan §13.2).
find_package(PkgConfig REQUIRED)
pkg_check_modules(ALSA REQUIRED IMPORTED_TARGET alsa)
find_package(X11 REQUIRED)

app_module(platform
    SOURCES
        LinuxPlatform.cpp
        audio/LinuxAudioSystem.cpp
        input/KeyBindings.cpp
        input/KeyMap.cpp
        input/XKeyMap.cpp
        input/X11Input.cpp
        midi/LinuxMidiSystem.cpp
    DEPS app::platform_shared app::platform_shared_linux)
