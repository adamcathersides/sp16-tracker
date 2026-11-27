# engine/: the real-time engine (plan §5): block adapter, SceneImage, notes, sequencer, sources, voices, modulation,
# mixer and outputs. Includes base, dsp, fx, model (read-only PODs through the SceneImage) and params (ids).
app_module(engine
    SOURCES
        fx/FxModel.cpp
        fx/FxSlotBank.cpp
        mix/HeadphoneRouter.cpp
        mix/InputMonitor.cpp
        mix/Metronome.cpp
        mix/Mixer.cpp
        mix/OutputRouter.cpp
        mix/OutputRouterStage.cpp
        mix/StripKernels.cpp
        mod/AmpEnvelopeBank.cpp
        mod/AmpEnvelopeKernels.cpp
        mod/AmpEnvelopeParams.cpp
        mod/AmpEnvelopeTables.cpp
        notes/NoteRouter.cpp
        notes/TrackSettings.cpp
        sources/SampleInstrument.cpp
        sources/SourceBank.cpp
        sources/ThruSource.cpp
        transport/Transport.cpp
        voice/InterpKernels.cpp
        voice/Interpolators.cpp
        voice/PlaybackParams.cpp
        voice/PreviewVoice.cpp
        voice/SliceMap.cpp
        voice/TrackVoice.cpp
        voice/VoiceHead.cpp
        voice/stretch/StretcherBank.cpp
        voice/stretch/StretchGovernor.cpp
        voice/stretch/StretchMode.cpp
        voice/stretch/VoiceStretch.cpp
    DEPS app::fx app::params app::model app::dsp app::base)
