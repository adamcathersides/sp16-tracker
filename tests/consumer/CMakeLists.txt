# A consumer of deck, as an app's own project sees it: examples/minimal built through deck_add_app(), with deck
# brought in one of the two supported ways (scripts/consumer-check.sh runs both):
#
#   -DDECK_CONSUME=fetch     FetchContent from a deck checkout (FETCHCONTENT_SOURCE_DIR_DECK)
#   -DDECK_CONSUME=package   find_package(deck CONFIG) of an installed deck (CMAKE_PREFIX_PATH)
cmake_minimum_required(VERSION 3.25)
project(deck_consumer LANGUAGES CXX)

set(DECK_CONSUME "fetch" CACHE STRING "fetch | package")
if(DECK_CONSUME STREQUAL "package")
    find_package(deck 0.1 CONFIG REQUIRED)
else()
    include(FetchContent)
    FetchContent_Declare(deck GIT_REPOSITORY https://github.com/freesp16/deck.git GIT_TAG main)
    FetchContent_MakeAvailable(deck)
endif()

deck_add_app(consumer NAME "deck consumer" VERSION 1.0.0 ID org.freesp16.deck.consumer
             ICON ${CMAKE_CURRENT_LIST_DIR}/../app_info/icon.png
             SOURCES ${CMAKE_CURRENT_LIST_DIR}/../../examples/minimal/Main.cpp)
message(STATUS "deck consumer: DECK_PLATFORM=${DECK_PLATFORM} (${DECK_CONSUME})")
