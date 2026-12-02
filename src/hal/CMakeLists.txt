# deck::hal: the interfaces every platform implements (audio, display, input, MIDI, storage, power, tuning …), the
# generic control and board vocabulary, the app identity. No OS code: implementations live in platforms/<platform>.
deck_module(hal
    SOURCES App.cpp Clock.cpp
    DEPS deck::base)
