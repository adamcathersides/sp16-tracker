# DECK_PLATFORM → operating system and architecture. Planned platforms stop here: their folders hold only a README.

set(_deck_implemented sp16 linux headless pi5)
set(_deck_planned macos windows android)

# The unit's platform was called imx6 before deck: old build trees and command lines keep working.
if(DECK_PLATFORM STREQUAL "imx6")
    message(DEPRECATION "DECK_PLATFORM=imx6 is now DECK_PLATFORM=sp16")
    set_property(CACHE DECK_PLATFORM PROPERTY VALUE "sp16")
    set(DECK_PLATFORM "sp16")
endif()

# Empty: the target system decides (a cross toolchain file sets DECK_PLATFORM itself).
if(DECK_PLATFORM STREQUAL "")
    if(CMAKE_SYSTEM_NAME STREQUAL "Linux")
        set(DECK_PLATFORM "linux")
    elseif(CMAKE_SYSTEM_NAME STREQUAL "Darwin")
        set(DECK_PLATFORM "macos")
    elseif(CMAKE_SYSTEM_NAME STREQUAL "Windows")
        set(DECK_PLATFORM "windows")
    elseif(CMAKE_SYSTEM_NAME STREQUAL "Android")
        set(DECK_PLATFORM "android")
    endif()
endif()

if(DECK_PLATFORM IN_LIST _deck_planned)
    message(FATAL_ERROR "DECK_PLATFORM=${DECK_PLATFORM}: planned, not implemented yet "
                        "(see src/deck/platforms/${DECK_PLATFORM}/README.md)")
elseif(NOT DECK_PLATFORM IN_LIST _deck_implemented)
    message(FATAL_ERROR "DECK_PLATFORM=${DECK_PLATFORM}: unknown platform (use one of: ${_deck_implemented})")
endif()

# Every implemented platform runs on Linux today (the unit, the desktop host, the CI hosts).
set(DECK_OS "linux")
if(NOT CMAKE_SYSTEM_NAME STREQUAL "Linux")
    message(FATAL_ERROR "DECK_PLATFORM=${DECK_PLATFORM} needs a Linux target system (got ${CMAKE_SYSTEM_NAME})")
endif()

# Target architecture, for base/simd and the flags.
if(CMAKE_SYSTEM_PROCESSOR MATCHES "^(x86_64|AMD64|amd64)$")
    set(DECK_ARCH "x86_64")
elseif(CMAKE_SYSTEM_PROCESSOR MATCHES "^(aarch64|arm64)$")
    set(DECK_ARCH "aarch64")
elseif(CMAKE_SYSTEM_PROCESSOR MATCHES "^arm")
    set(DECK_ARCH "armv7")
else()
    set(DECK_ARCH "other")
endif()

# What was resolved, for the project that includes deck (FetchContent / add_subdirectory) as well.
set_property(CACHE DECK_PLATFORM PROPERTY VALUE "${DECK_PLATFORM}")
set(DECK_OS "${DECK_OS}" CACHE INTERNAL "deck: the target's operating system")
set(DECK_ARCH "${DECK_ARCH}" CACHE INTERNAL "deck: the target architecture")

message(STATUS "deck ${PROJECT_VERSION}: platform ${DECK_PLATFORM}, os ${DECK_OS}, arch ${DECK_ARCH}")
