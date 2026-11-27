# dsp/: pure signal kernels (plan §3.3): gain law, block operations, filters, delay lines, oscillators, ramps,
# resampling, stretch. Includes base only; real-time safe (tools/rt-lint.py).
add_library(app_dsp INTERFACE)
add_library(app::dsp ALIAS app_dsp)
target_include_directories(app_dsp INTERFACE ${PROJECT_SOURCE_DIR}/src)
target_link_libraries(app_dsp INTERFACE app::base)
