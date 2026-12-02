# Boards: what a board's controls mean. deck::hal::Control is an opaque id; a board names the ids and describes them in
# its control table and may emulate its surface on a computer keyboard, which every desktop platform shares.
#
#   deck::board_sp16   the SP-16: its panel, strip, screen and extension controls, its ports, its keyboard emulation
#   deck::board        the board this build uses (DECK_BOARD; the SP-16 is the only one today)
deck_module(board_sp16
    SOURCES
        sp16/keyboard/KeyBindings.cpp
        sp16/keyboard/KeyMap.cpp
    DEPS deck::hal)
add_library(deck::board ALIAS deck_board_sp16)
