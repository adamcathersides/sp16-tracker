# boards/: what a board's controls mean. hal::Control is an opaque id; a board names the ids and describes them in its
# control table (boards/sp16: the SP-16's panel, strip, screen and the extension controls). Header-only; the app,
# the surface and the platforms that drive the board's hardware or emulate it include it.
add_library(app_board_sp16 INTERFACE)
add_library(app::board_sp16 ALIAS app_board_sp16)
target_link_libraries(app_board_sp16 INTERFACE app::hal)
