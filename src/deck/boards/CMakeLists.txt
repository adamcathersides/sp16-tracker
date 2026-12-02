# Boards: what a board's controls mean. deck::hal::Control is an opaque id; a board names the ids and describes them in
# its control table and may emulate its surface on a computer keyboard, which every desktop platform shares.
#
#   deck::board_sp16   the SP-16 family: the SP-16's panel, strip, screen and extension controls, the DJS-1000's own
#                      controls (one table: the units share most of them), the ports, the keyboard emulation; and the
#                      DJS-1000's header (djs1000/Board.h). The sp16 platform finds out at start-up which unit it runs.
#   deck::board        the board vocabulary this build uses: the SP-16 family
deck_module(board_sp16
    SOURCES
        sp16/keyboard/KeyBindings.cpp
        sp16/keyboard/KeyMap.cpp
    DEPS deck::hal)
add_library(deck::board ALIAS deck_board_sp16)
