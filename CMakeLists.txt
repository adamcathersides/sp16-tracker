# freesp16 v2 (docs/v2/integration-plan.md), on deck: the hardware, board and OS layer (cmake/Deck.cmake).
#
# One target platform per build tree, chosen at configure time (plan §13, §15) and passed to deck:
#   APP_PLATFORM = sp16      the TORAIZ SP-16 (armel, glibc 2.13; deck's toolchains/sp16/sp16-armel.cmake); imx6 = old
#                            name
#                  linux     the Linux desktop host (x86-64, aarch64, armv7hf)
#                  headless  tests and CI: virtual clock, offline audio, offscreen display
#   planned in deck: pi5, macos, windows, android
cmake_minimum_required(VERSION 3.25)

project(freesp16 VERSION 0.5.0 LANGUAGES C CXX)

# SP-16 Tracker (this fork): its own release version, separate from freesp16's (the project() version above, which
# stays upstream's so merges from freesp16 stay clean). It names the release series: every merge to main is released,
# the first as this version, later ones with the patch bumped (scripts/tracker-next-version.sh, release.yml).
set(SP16_TRACKER_VERSION 0.7.0)
set(SP16_TRACKER_APP_ID io.github.adamcathersides.sp16tracker)

set(CMAKE_CXX_STANDARD 20)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_CXX_EXTENSIONS OFF) # plain ISO C++ (plan rule 10); also keeps the GNU `linux` macro undefined
set(CMAKE_EXPORT_COMPILE_COMMANDS ON)

set(APP_PLATFORM "linux" CACHE STRING "Target platform: sp16 | linux | headless (reserved: macos | windows | android)")
set_property(CACHE APP_PLATFORM PROPERTY STRINGS sp16 linux headless)
option(APP_BUILD_TESTS "Build the tests" ON)
option(APP_RT_CHECKS "Abort on allocation from a real-time thread (debug allocator hook)" OFF)
option(APP_SANITIZERS "Build with ASan + UBSan (host only)" OFF)
option(APP_WERROR "Treat warnings as errors" ON)
option(APP_LINUX_JACK "Linux desktop: JACK audio/MIDI backend (libjack is loaded at run time)" ON)

include(cmake/Deck.cmake)  # deck (FetchContent): deck::base, deck::hal, deck::board, deck::platform, deck_deliverable()
include(cmake/Flags.cmake) # app_target_defaults(), app_module()

add_subdirectory(third_party/zlib) # stock project import/export
add_subdirectory(third_party/clap) # PLUGIN tracks (header-only)
# fork 0.7.0: the web display's browser audio over WebRTC (docs/tracker/WEBRTC.md): libdatachannel (data channels
# only) on the vendored Mbed TLS. Foreign code: its own flags, no warnings.
option(APP_WEBRTC "Web display: MAIN to the browser over WebRTC (libdatachannel + Mbed TLS)" ON)
if(APP_WEBRTC)
    add_subdirectory(third_party/mbedtls)
    add_library(MbedTLS::MbedTLS ALIAS app_mbedtls) # libdatachannel uses this target when it exists
    set(USE_MBEDTLS ON CACHE BOOL "" FORCE)
    set(USE_NICE OFF CACHE BOOL "" FORCE)
    set(NO_MEDIA ON CACHE BOOL "" FORCE)
    set(NO_WEBSOCKET ON CACHE BOOL "" FORCE)
    set(NO_EXAMPLES ON CACHE BOOL "" FORCE)
    set(NO_TESTS ON CACHE BOOL "" FORCE)
    set(PREFER_SYSTEM_LIB OFF CACHE BOOL "" FORCE)
    set(sctp_werror OFF CACHE BOOL "" FORCE)
    set(sctp_build_programs OFF CACHE BOOL "" FORCE)
    set(JUICE_NO_TESTS ON CACHE BOOL "" FORCE)
    add_subdirectory(third_party/libdatachannel EXCLUDE_FROM_ALL)
    foreach(t datachannel-static juice-static usrsctp)
        if(TARGET ${t})
            target_compile_options(${t} PRIVATE -w)
        endif()
    endforeach()
    set_property(TARGET datachannel-static PROPERTY SYSTEM TRUE) # its headers: system headers for our -Werror code
endif()
add_subdirectory(src)
add_subdirectory(tools)

if(APP_BUILD_TESTS)
    enable_testing()
    add_subdirectory(third_party/catch2)
    add_subdirectory(tests)
endif()
