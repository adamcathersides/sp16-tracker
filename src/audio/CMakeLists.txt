# audio/: the app's side of deck::audioio — its logical channels (the engine's outputs and inputs, named) and the
# patches that put them on devices: the master by its channels' names (or the desktop's order), the desktop's analog
# filter pairs, a USB interface's mirror of the outputs and the external inputs. Pure functions, no device code.
app_module(audio
    SOURCES
        Patches.cpp
    DEPS deck::audioio app::model)
