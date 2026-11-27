# dsp/: pure signal kernels (plan §3.3): gain law, block operations, filters, delay lines, oscillators, ramps, the
# effects' kernels (kernels/). Includes base only; real-time safe (tools/rt-lint.py). SIMD only through base/simd.
app_module(dsp
    SOURCES
        DelayLine.cpp
        Filters.cpp
        Oscillator.cpp
        Ramps.cpp
    DEPS app::base)
