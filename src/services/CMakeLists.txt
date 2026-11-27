# services/: worker-thread services above the engine (plan §3): store (atomic saves, bundle, autosave), library,
# interop. May include base, hal, model, params, edit, dsp.
app_module(services
    SOURCES
        store/AtomicWriter.cpp
    DEPS app::base)
