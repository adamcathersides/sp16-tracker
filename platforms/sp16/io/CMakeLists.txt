# platforms/sp16/io: the unit's device-independent pieces — the panel, touch and strip codecs, the lamp schedule, the
# SPI link threads over a file descriptor, the unit's MIDI helpers, the codec port map. Built on every Linux target
# (no device needed) so tests/unit/platform_sp16 runs them on the host; the sp16 platform links it.
deck_module(platform_sp16_io PLATFORM
    SOURCES
        CdcStrip.cpp
        CodecMap.cpp
        IrqPlan.cpp
        LampSchedule.cpp
        PanelCodec.cpp
        PanelLink.cpp
        SpiDevice.cpp
        TouchCalibrationFile.cpp
        TouchDecoder.cpp
        UnitMidi.cpp
        UsbGadget.cpp
    DEPS deck::hal deck::board_sp16 deck::platform_shared)
