# deck: the hardware, board and OS layer freesp16 runs on (base, the OS boundary, hal, the SP-16 board, the platforms),
# a CMake package of its own. freesp16's options become deck's before it is added.
#
# deck lives in this repository (deck/, imported from freesp16/deck at 8d3297f when upstream was archived,
# 2026-12-11): it is ours to fix, and a deck change and the app change that needs it land in one commit.
include(FetchContent)

if(APP_PLATFORM STREQUAL "imx6")
    message(DEPRECATION "APP_PLATFORM=imx6 is now APP_PLATFORM=sp16")
    set_property(CACHE APP_PLATFORM PROPERTY VALUE "sp16")
    set(APP_PLATFORM "sp16")
endif()
set(DECK_PLATFORM "${APP_PLATFORM}" CACHE STRING "" FORCE)
set(DECK_RT_CHECKS ${APP_RT_CHECKS} CACHE BOOL "" FORCE)
set(DECK_SANITIZERS ${APP_SANITIZERS} CACHE BOOL "" FORCE)
set(DECK_WERROR ${APP_WERROR} CACHE BOOL "" FORCE)
set(DECK_WITH_JACK ${APP_LINUX_JACK} CACHE BOOL "" FORCE)
if(DEFINED APP_DELIVERABLES_DIR)
    set(DECK_DELIVERABLES_DIR "${APP_DELIVERABLES_DIR}" CACHE PATH "" FORCE)
endif()

# Always the in-repo copy (an older build folder may still name the sibling ../deck checkout: replaced).
set(FETCHCONTENT_SOURCE_DIR_DECK "${PROJECT_SOURCE_DIR}/deck" CACHE PATH "deck's sources (this repository's deck/)" FORCE)
FetchContent_Declare(deck SOURCE_DIR "${PROJECT_SOURCE_DIR}/deck")
FetchContent_MakeAvailable(deck)
message(STATUS "freesp16: deck from ${deck_SOURCE_DIR}")
