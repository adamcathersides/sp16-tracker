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
        interop/sp16/Exporter.cpp
        interop/sp16/Importer.cpp
        interop/sp16/MigrationReport.cpp
        interop/sp16/PrjBundle.cpp
        interop/sp16/PropDesc.cpp
        interop/sp16/StepMatrix.cpp
        interop/sp16/StockDisk.cpp
        interop/sp16/StockIR.cpp
        interop/sp16/ValueTreeCodec.cpp
    DEPS app::base app::model app::params app::edit
    LIBS app::zlib)
