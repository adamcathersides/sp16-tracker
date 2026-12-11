# deck's examples, built with DECK_BUILD_EXAMPLES (on at the top level).
#
# minimal: deck_add_app() makes the program and what this platform ships (on the SP-16 the app-info note and the
# stripped program in deliverables/<build>/; on linux the <target>_appdir target; on pi5 the <target>_deb target).
deck_add_app(deck_minimal NAME "deck minimal" VERSION ${PROJECT_VERSION} ID org.freesp16.deck.minimal
             ICON ${deck_SOURCE_DIR}/tests/app_info/icon.png PROGRAM minimal SOURCES minimal/Main.cpp)
