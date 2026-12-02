# boards/: what a board's controls mean. hal::Control is an opaque id; a board names the ids and describes them in its
# control table (boards/sp16: the SP-16's panel, strip, screen and the extension controls) and may emulate its surface
# on a computer keyboard (boards/sp16/keyboard: the default key map, KEYBOARD MAP remapping, Ctrl + wheel = strip),
# which every desktop platform shares. The app, the surface and the platforms include it.
app_module(board_sp16
    SOURCES
        sp16/keyboard/KeyBindings.cpp
        sp16/keyboard/KeyMap.cpp
    DEPS app::hal)
