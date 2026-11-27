# services/: worker-thread services above the engine (plan §3): store (atomic saves, bundle, autosave), library,
# interop. May include base, hal, model, params, edit, dsp.
app_module(services
    SOURCES
        store/AtomicWriter.cpp
        store/Autosave.cpp
        store/Bundle.cpp
        store/Cbor.cpp
        store/JsonDump.cpp
        store/Resume.cpp
    DEPS app::base app::model app::params app::edit)
