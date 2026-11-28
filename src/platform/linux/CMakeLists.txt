# platform/linux: the Linux desktop (plan §13.2).
find_package(PkgConfig REQUIRED)
pkg_check_modules(ALSA REQUIRED IMPORTED_TARGET alsa)
find_package(X11 REQUIRED)

# The JACK backend: libjack is loaded with dlopen at run time (no build or link dependency).
option(APP_LINUX_JACK "JACK audio + MIDI backend (libjack loaded at run time)" ON)
set(LINUX_JACK_SOURCES "")
if(APP_LINUX_JACK)
    set(LINUX_JACK_SOURCES audio/JackApi.cpp audio/JackAudioDevice.cpp audio/JackMidi.cpp)
endif()

app_module(platform
    SOURCES
        LinuxPlatform.cpp
        audio/LinuxAudioSystem.cpp
        ${LINUX_JACK_SOURCES}
        input/KeyMap.cpp
        input/XKeyMap.cpp
        input/X11Input.cpp
        midi/LinuxMidiSystem.cpp
        system/DBus.cpp
        system/DesktopPower.cpp
        system/Rtkit.cpp
    DEPS app::platform_shared app::platform_shared_linux)
target_compile_definitions(app_platform PUBLIC APP_LINUX_JACK=$<BOOL:${APP_LINUX_JACK}>)
