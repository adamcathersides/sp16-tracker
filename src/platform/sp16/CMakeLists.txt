# platform/sp16: the SP-16 (plan §13.1). The device-independent codecs and links are app::platform_sp16_io (io/, built
# and host-tested on every Linux build); this target adds the ALSA, frame-buffer and /proc pieces of the unit itself.
app_module(platform
    SOURCES
        Imx6Platform.cpp
        audio/AnalogLoop.cpp
        audio/CodecGroup.cpp
        audio/Imx6AudioSystem.cpp
        display/Imx6Display.cpp
        midi/Imx6MidiSystem.cpp
        system/Imx6Power.cpp
        system/Imx6Storage.cpp
        system/Imx6Tuning.cpp
    DEPS app::platform_sp16_io app::platform_shared app::platform_shared_linux)
