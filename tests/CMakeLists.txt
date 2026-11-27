# Tests (Catch2 v3.7.1, vendored amalgamated in third_party/catch2).
#
#   tests/unit/<module>/*.cpp   → executable tests_<module>, ctest label "unit:<module>" (ctest -L is a regex: -L unit, -L hal, -L "unit:base$")
#
# Each test executable links exactly the modules it tests (no whole-archive linking, no static registrars).
include(Catch)

set(APP_TEST_ARTIFACTS ${CMAKE_BINARY_DIR}/artifacts)
file(MAKE_DIRECTORY ${APP_TEST_ARTIFACTS})

# Cross builds (the unit) cannot run the test binaries at build time: list them when ctest runs (on the device, or
# through CMAKE_CROSSCOMPILING_EMULATOR such as qemu-arm).
set(APP_DISCOVERY_MODE POST_BUILD)
if(CMAKE_CROSSCOMPILING)
    set(APP_DISCOVERY_MODE PRE_TEST)
endif()

# ENV: environment entries for the tests (e.g. ASAN_OPTIONS for tests that load GPU drivers, which leak by design).
function(app_unit_tests module)
    cmake_parse_arguments(T "" "" "DEPS;ENV" ${ARGN})
    file(GLOB sources CONFIGURE_DEPENDS ${CMAKE_CURRENT_SOURCE_DIR}/unit/${module}/*.cpp)
    if(NOT sources)
        return()
    endif()
    set(target tests_${module})
    add_executable(${target} ${sources})
    target_link_libraries(${target} PRIVATE ${T_DEPS} Catch2::Catch2WithMain)
    target_include_directories(${target} PRIVATE ${PROJECT_SOURCE_DIR}/src ${CMAKE_CURRENT_SOURCE_DIR})
    target_compile_definitions(${target} PRIVATE APP_SOURCE_DIR="${PROJECT_SOURCE_DIR}"
                                                 APP_ARTIFACT_DIR="${APP_TEST_ARTIFACTS}")
    app_target_defaults(${target})
    if(T_ENV)
        catch_discover_tests(${target} TEST_PREFIX "${module}: " DISCOVERY_MODE ${APP_DISCOVERY_MODE}
                             PROPERTIES LABELS "unit:${module}" ENVIRONMENT "${T_ENV}")
    else()
        catch_discover_tests(${target} TEST_PREFIX "${module}: " DISCOVERY_MODE ${APP_DISCOVERY_MODE}
                             PROPERTIES LABELS "unit:${module}")
    endif()
endfunction()

app_unit_tests(base DEPS app::base)
app_unit_tests(base_os DEPS app::base)
app_unit_tests(hal DEPS app::hal)
app_unit_tests(model DEPS app::model)
app_unit_tests(params DEPS app::params)
app_unit_tests(edit DEPS app::edit)
app_unit_tests(services DEPS app::services)
app_unit_tests(platform_shared DEPS app::platform_shared)
app_unit_tests(app DEPS app::app)
if(APP_PLATFORM STREQUAL "headless")
    app_unit_tests(platform_headless DEPS app::app)
endif()
if(APP_PLATFORM STREQUAL "linux")
    app_unit_tests(platform_linux DEPS app::platform)
    # Real X display and GPU driver (skipped without DISPLAY). The drivers' own allocations are never freed.
    app_unit_tests(platform_linux_gpu DEPS app::platform ENV "ASAN_OPTIONS=detect_leaks=0")
endif()
