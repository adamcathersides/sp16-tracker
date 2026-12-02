# platforms/sp16: the SP-16 (plan §13.1). The device-independent codecs and links are deck::platform_sp16_io (io/, built
# and host-tested on every Linux build); this target adds the ALSA, frame-buffer and /proc pieces of the unit itself.
deck_module(platform PLATFORM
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
    DEPS deck::platform_sp16_io deck::platform_shared deck::platform_shared_linux)
