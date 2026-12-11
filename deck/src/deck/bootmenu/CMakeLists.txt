# deck::bootmenu: a program's side of the boot menu's launcher protocol (docs/apps.md of the bootmenu repository):
# the standby handoff, by which the launcher switches the unit off only after the program saved and quit.
deck_module(bootmenu
    SOURCES
        StandbyHandoff.cpp
    DEPS deck::base)
