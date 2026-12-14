# services/: worker-thread services above the engine (plan §3): store (atomic saves, bundle, autosave), library
# (sample files, decoding, the sample pool, the stock .wav.dat sidecars), analysis (AUDIO INPUT BPM, the AUDIO IN
# sync's beat tracker).
# May include base, hal, model, params, edit, dsp.
app_module(services
    SOURCES
        analysis/BeatTracker.cpp
        analysis/BpmDetector.cpp
        store/AtomicWriter.cpp
        store/Autosave.cpp
        store/Bundle.cpp
        store/Cbor.cpp
        store/JsonDump.cpp
        store/Resume.cpp
        library/AudioFile.cpp
        library/Decoder.cpp
        library/FileOps.cpp
        library/Hash.cpp
        library/Locations.cpp
        library/PreviewService.cpp
        library/Resampler.cpp
        library/SampleLibrary.cpp
        library/SamplePool.cpp
        library/TrackSamples.cpp
        library/WavDat.cpp
        library/Workers.cpp
    DEPS deck::base app::dsp app::model app::params app::edit)
