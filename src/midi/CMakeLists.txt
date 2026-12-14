# midi/: the platform-independent MIDI subsystem (plan §9.2): the port manager and its reader / writer threads, the
# parser (with SysEx), the per-port deadline writer, the DIN budget, the OUT MODE merge.
# Includes base, hal and the engine's API (engine/midi_rt/MidiWire: the wire to the MIDI stage).
app_module(midi
    SOURCES
        Merge.cpp
        PortManager.cpp
        Writer.cpp
    DEPS app::engine deck::hal deck::midi deck::base)
