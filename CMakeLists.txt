# deck: the hardware, board and OS layer of the SP-16 apps (freesp16, app-template …), as one CMake package.
#
#   DECK_PLATFORM = sp16       the TORAIZ SP-16 (armel, glibc 2.13; toolchains/sp16/sp16-armel.cmake)
#                   linux      the Linux desktop (x86-64, aarch64, armv7hf)
#                   headless   tests and CI: virtual clock, offline audio, offscreen display
#                   pi5        Raspberry Pi 5 without a desktop: DRM/KMS, evdev, GPIO buttons, UART MIDI
#                   planned: macos | windows | android
#   empty = from the target system (Linux → linux; the sp16 toolchain file sets sp16)
#
# Targets: deck::base (base + the OS boundary, also deck::os), deck::hal, deck::board_sp16 (deck::board),
# deck::platform (the selected backend; defines deck::hal::createPlatform). Use it with
#
#   FetchContent_Declare(deck GIT_REPOSITORY … GIT_TAG v0.1.0)   # or -DFETCHCONTENT_SOURCE_DIR_DECK=<checkout>
#   FetchContent_MakeAvailable(deck)
#   target_link_libraries(my_app PRIVATE deck::platform deck::board)
cmake_minimum_required(VERSION 3.25)

project(deck VERSION 0.1.0 DESCRIPTION "Hardware, board and OS layer for SP-16 apps" LANGUAGES C CXX)

# Plain ISO C++20 for deck's own targets (directory scope: a consumer's settings stay its own). No GNU extensions also
# keeps the `linux` macro undefined.
set(CMAKE_CXX_STANDARD 20)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_CXX_EXTENSIONS OFF)
if(PROJECT_IS_TOP_LEVEL)
    set(CMAKE_EXPORT_COMPILE_COMMANDS ON)
endif()

set(DECK_PLATFORM "" CACHE STRING "Target platform: sp16 | linux | headless | pi5 (planned: macos | windows | android)")
set_property(CACHE DECK_PLATFORM PROPERTY STRINGS sp16 linux headless pi5)
option(DECK_BUILD_TESTS "Build deck's tests" ${PROJECT_IS_TOP_LEVEL})
option(DECK_BUILD_EXAMPLES "Build deck's examples" ${PROJECT_IS_TOP_LEVEL})
option(DECK_RT_CHECKS "Abort on allocation from a real-time thread (debug allocator hook)" OFF)
option(DECK_SANITIZERS "Build deck with ASan + UBSan (host only)" OFF)
option(DECK_WERROR "Treat warnings as errors in deck's own targets" ${PROJECT_IS_TOP_LEVEL})
option(DECK_INSTALL "Install the headers, libraries and the CMake package" ${PROJECT_IS_TOP_LEVEL})

include(cmake/DeckPlatform.cmake) # resolves DECK_PLATFORM, sets DECK_OS and DECK_ARCH
include(cmake/DeckFlags.cmake)    # deck_target_defaults(), deck_module(), the generated deck/Config.h
include(cmake/DeckApp.cmake)      # deck_app_info(), deck_deliverable(): helpers for the apps

add_subdirectory(src)
add_subdirectory(platforms)
if(DECK_BUILD_EXAMPLES)
    add_subdirectory(examples)
endif()

if(DECK_BUILD_TESTS)
    enable_testing()
    add_subdirectory(third_party/catch2)
    add_subdirectory(tests)
endif()

if(DECK_INSTALL)
    include(cmake/DeckInstall.cmake)
endif()
