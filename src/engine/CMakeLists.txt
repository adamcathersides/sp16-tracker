# engine/: the real-time engine (plan §5): block adapter, SceneImage, notes, sequencer, sources, voices, modulation,
# mixer and outputs. Includes base, dsp, fx, model (read-only PODs through the SceneImage) and params (ids).
app_module(engine
    SOURCES
        mix/HeadphoneRouter.cpp
        mix/InputMonitor.cpp
        mix/Mixer.cpp
        mix/OutputRouter.cpp
        mix/OutputRouterStage.cpp
        mix/StripKernels.cpp
    DEPS app::dsp app::base)
