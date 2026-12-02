# platforms/pi5: the Raspberry Pi 5 without a desktop session. The Linux desktop's audio, MIDI, power and network
# (platforms/linux, compiled in here) with the Pi's DRM/KMS screen (libdrm; libgbm loaded at run time), evdev input,
# GPIO buttons and UART DIN MIDI (platforms/pi5/io, built on every Linux target).
find_package(PkgConfig REQUIRED)
pkg_check_modules(DRM REQUIRED IMPORTED_TARGET libdrm)

option(DECK_WITH_JACK "JACK audio + MIDI backend (libjack loaded at run time)" ON)
set(PI5_JACK_SOURCES "")
if(DECK_WITH_JACK)
    set(PI5_JACK_SOURCES ../linux/audio/JackApi.cpp ../linux/audio/JackAudioDevice.cpp ../linux/audio/JackMidi.cpp)
endif()

deck_module(platform PLATFORM
    SOURCES
        Pi5Platform.cpp
        display/KmsDisplay.cpp
        midi/Pi5MidiSystem.cpp
        ../linux/audio/LinuxAudioSystem.cpp
        ${PI5_JACK_SOURCES}
        ../linux/midi/LinuxMidiSystem.cpp
        ../linux/system/DBus.cpp
        ../linux/system/DesktopNetwork.cpp
        ../linux/system/DesktopPower.cpp
        ../linux/system/Rtkit.cpp
    DEPS deck::board_sp16 deck::platform_pi5_io deck::platform_shared deck::platform_shared_linux
    LIBS PkgConfig::DRM)
target_compile_definitions(deck_platform PUBLIC DECK_WITH_JACK=$<BOOL:${DECK_WITH_JACK}> DECK_WITH_WAYLAND=0)
