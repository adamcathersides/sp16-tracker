# Tests (Catch2 v3.7.1, vendored amalgamated in third_party/catch2).
#
#   tests/unit/<module>/*.cpp   → executable tests_<module>, ctest label "unit:<module>" (ctest -L is a regex: -L unit, -L hal, -L "unit:base$")
#
# Each test executable links exactly the modules it tests (no whole-archive linking, no static registrars).
include(Catch)

set(APP_TEST_ARTIFACTS ${CMAKE_BINARY_DIR}/artifacts)
file(MAKE_DIRECTORY ${APP_TEST_ARTIFACTS})

function(app_unit_tests module)
    cmake_parse_arguments(T "" "" "DEPS" ${ARGN})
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
    catch_discover_tests(${target} TEST_PREFIX "${module}: " PROPERTIES LABELS "unit:${module}")
endfunction()

app_unit_tests(base DEPS app::base)
app_unit_tests(base_os DEPS app::base)
app_unit_tests(hal DEPS app::hal)
app_unit_tests(platform_shared DEPS app::platform_shared)
app_unit_tests(app DEPS app::app)
if(APP_PLATFORM STREQUAL "headless")
    app_unit_tests(platform_headless DEPS app::app)
endif()
if(APP_PLATFORM STREQUAL "linux")
    app_unit_tests(platform_linux DEPS app::platform)
endif()
