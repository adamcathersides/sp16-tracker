find_package(Threads REQUIRED)

add_subdirectory(base)
add_subdirectory(hal)
add_subdirectory(boards)
add_subdirectory(render)
add_subdirectory(bootmenu)
add_subdirectory(runtime)

# deck::midi: the MIDI byte-stream parser (running status, SysEx in chunks, realtime bytes anywhere) and the DIN byte
# budget. Header-only.
add_library(deck_midi INTERFACE)
add_library(deck::midi ALIAS deck_midi)
set_target_properties(deck_midi PROPERTIES EXPORT_NAME midi)
target_include_directories(deck_midi INTERFACE $<BUILD_INTERFACE:${deck_SOURCE_DIR}/include> $<INSTALL_INTERFACE:include>)
target_compile_features(deck_midi INTERFACE cxx_std_20)
set_property(GLOBAL APPEND PROPERTY DECK_MODULES deck_midi)
