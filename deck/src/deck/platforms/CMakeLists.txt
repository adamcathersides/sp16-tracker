# platforms: the one implementation of deck::hal this build runs on (DECK_PLATFORM), plus platforms/shared (OS-neutral
# pieces several platforms use: software audio devices, loopback MIDI, memory surfaces, desktop tuning). Their headers
# are deck's internals: an app needs deck::platform and deck/hal/Platform.h only.
#
#   deck::platform_shared        OS-neutral; may use base/os, never OS headers
#   deck::platform_shared_linux  ALSA and X11 pieces shared by linux and sp16
#   deck::platform_sp16_io  the unit's device-independent codecs and links (every Linux build: host-tested)
#   deck::platform_headless the headless backend, in every build (tests create it next to the real one)
#   deck::platform          the selected target (headless | linux | sp16); defines deck::hal::createPlatform()
file(GLOB_RECURSE PLATFORM_SHARED_SOURCES CONFIGURE_DEPENDS shared/*.cpp)
list(FILTER PLATFORM_SHARED_SOURCES EXCLUDE REGEX "/shared/linux/")
deck_module(platform_shared SOURCES ${PLATFORM_SHARED_SOURCES} DEPS deck::hal)

if(DECK_OS STREQUAL "linux" AND NOT DECK_PLATFORM STREQUAL "headless")
    add_subdirectory(shared/linux)
endif()
if(DECK_OS STREQUAL "linux")
    add_subdirectory(sp16/io ${CMAKE_CURRENT_BINARY_DIR}/sp16_io)
endif()
add_subdirectory(headless)
if(NOT DECK_PLATFORM STREQUAL "headless")
    add_subdirectory(${DECK_PLATFORM})
endif()
