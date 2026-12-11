# deck::runtime: what every app's start-up and UI thread repeat — the entry point (DECK_MAIN), its settings from the
# command line, the boot menu's environment and a settings file, and the frame loop that drains the platform's input
# and draws at the display's rate.
deck_module(runtime
    SOURCES
        Loop.cpp
        Settings.cpp
    DEPS deck::hal deck::board_sp16)
