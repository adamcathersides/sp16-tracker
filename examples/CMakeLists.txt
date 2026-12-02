# deck's examples, built with DECK_BUILD_EXAMPLES (on at the top level).
add_executable(deck_minimal minimal/Main.cpp)
set_target_properties(deck_minimal PROPERTIES OUTPUT_NAME minimal)
target_link_libraries(deck_minimal PRIVATE deck::platform deck::board)
deck_target_defaults(deck_minimal)
if(DECK_PLATFORM STREQUAL "sp16")
    # What the boot menu lists: the app-info note, and the stripped program in deliverables/<build>/.
    deck_app_info(deck_minimal NAME "deck minimal" VERSION ${PROJECT_VERSION} ID org.freesp16.deck.minimal
                  ICON ${deck_SOURCE_DIR}/tests/app_info/icon.png)
    deck_deliverable(deck_minimal)
endif()
