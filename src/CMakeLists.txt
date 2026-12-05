find_package(Threads REQUIRED)

# Every deck file lives under src/deck/<module>/: a module's headers next to its sources, the platforms in
# src/deck/platforms/<platform>/. src/ is the one include root, so code includes "deck/<module>/…".
add_subdirectory(deck/base)
add_subdirectory(deck/hal)
add_subdirectory(deck/boards)
add_subdirectory(deck/render)
add_subdirectory(deck/audioio)
add_subdirectory(deck/bootmenu)
add_subdirectory(deck/runtime)

# deck::midi: the MIDI byte-stream parser (running status, SysEx in chunks, realtime bytes anywhere) and the DIN byte
# budget. Header-only.
add_library(deck_midi INTERFACE)
add_library(deck::midi ALIAS deck_midi)
set_target_properties(deck_midi PROPERTIES EXPORT_NAME midi)
target_include_directories(deck_midi INTERFACE $<BUILD_INTERFACE:${deck_SOURCE_DIR}/src> $<INSTALL_INTERFACE:include>)
target_compile_features(deck_midi INTERFACE cxx_std_20)
set_property(GLOBAL APPEND PROPERTY DECK_MODULES deck_midi)

add_subdirectory(deck/platforms)
