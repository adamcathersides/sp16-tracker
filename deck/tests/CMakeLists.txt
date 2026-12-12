# deck's tests (Catch2 v3.7.1, vendored amalgamated in third_party/catch2).
#
#   tests/unit/<module>/*.cpp   → executable tests_<module>, ctest label "unit:<module>"
#
# Each test executable links exactly the modules it tests.
include(Catch)

set(DECK_TEST_ARTIFACTS ${CMAKE_BINARY_DIR}/artifacts)
file(MAKE_DIRECTORY ${DECK_TEST_ARTIFACTS})

# Cross builds (the unit) cannot run the test binaries at build time: list them when ctest runs (on the device, or
# through CMAKE_CROSSCOMPILING_EMULATOR such as qemu-arm).
set(DECK_DISCOVERY_MODE POST_BUILD)
if(CMAKE_CROSSCOMPILING)
    set(DECK_DISCOVERY_MODE PRE_TEST)
endif()

# ENV: environment entries for the tests (e.g. ASAN_OPTIONS for tests that load GPU drivers, which leak by design).
function(deck_unit_tests module)
    cmake_parse_arguments(T "" "" "DEPS;ENV" ${ARGN})
    file(GLOB sources CONFIGURE_DEPENDS ${CMAKE_CURRENT_SOURCE_DIR}/unit/${module}/*.cpp)
    if(NOT sources)
        return()
    endif()
    set(target tests_${module})
    add_executable(${target} ${sources})
    target_link_libraries(${target} PRIVATE ${T_DEPS} Catch2::Catch2WithMain)
    target_include_directories(${target} PRIVATE ${CMAKE_CURRENT_SOURCE_DIR})
    target_compile_definitions(${target} PRIVATE DECK_SOURCE_DIR="${deck_SOURCE_DIR}"
                                                 DECK_ARTIFACT_DIR="${DECK_TEST_ARTIFACTS}")
    deck_target_defaults(${target})
    if(T_ENV)
        catch_discover_tests(${target} TEST_PREFIX "${module}: " DISCOVERY_MODE ${DECK_DISCOVERY_MODE}
                             PROPERTIES LABELS "unit:${module}" ENVIRONMENT "${T_ENV}")
    else()
        catch_discover_tests(${target} TEST_PREFIX "${module}: " DISCOVERY_MODE ${DECK_DISCOVERY_MODE}
                             PROPERTIES LABELS "unit:${module}")
    endif()
endfunction()

deck_unit_tests(base DEPS deck::base)
deck_unit_tests(base_os DEPS deck::base)
deck_unit_tests(hal DEPS deck::hal deck::board_sp16)
deck_unit_tests(boards DEPS deck::board_sp16)
deck_unit_tests(audioio DEPS deck::audioio)
deck_unit_tests(render DEPS deck::render)
deck_unit_tests(midi DEPS deck::midi)
deck_unit_tests(bootmenu DEPS deck::bootmenu)
deck_unit_tests(runtime DEPS deck::runtime deck::platform_headless)
deck_unit_tests(platform_shared DEPS deck::platform_shared deck::board_sp16)
if(TARGET deck_platform_sp16_io)
    deck_unit_tests(platform_sp16 DEPS deck::platform_sp16_io)
endif()
if(TARGET deck_platform_pi5_io)
    deck_unit_tests(platform_pi5 DEPS deck::platform_pi5_io deck::platform_shared_linux)
endif()
if(DECK_PLATFORM STREQUAL "linux")
    # libjack and libdbus (loaded with dlopen) keep allocations of their own for the process's life (libjack's
    # constructors, libdbus's shared bus connection): LeakSanitizer cannot name them once unloaded.
    deck_unit_tests(platform_linux DEPS deck::platform ENV "ASAN_OPTIONS=detect_leaks=0")
    # Real X display and GPU driver (skipped without DISPLAY). The drivers' own allocations are never freed.
    deck_unit_tests(platform_linux_gpu DEPS deck::platform ENV "ASAN_OPTIONS=detect_leaks=0")
endif()

# The hal contract (tests/contract): one suite against whatever platform this build selected. The XDG folders point
# into the build tree, so a desktop run writes nothing in the user's home.
file(GLOB contract_sources CONFIGURE_DEPENDS ${CMAKE_CURRENT_SOURCE_DIR}/contract/*.cpp)
add_executable(tests_contract ${contract_sources})
target_link_libraries(tests_contract PRIVATE deck::platform Catch2::Catch2WithMain)
target_compile_definitions(tests_contract PRIVATE DECK_ARTIFACT_DIR="${DECK_TEST_ARTIFACTS}")
deck_target_defaults(tests_contract)
set(contract_env "XDG_DATA_HOME=${DECK_TEST_ARTIFACTS}/contract/xdg-data"
                 "XDG_CONFIG_HOME=${DECK_TEST_ARTIFACTS}/contract/xdg-config"
                 "XDG_CACHE_HOME=${DECK_TEST_ARTIFACTS}/contract/xdg-cache"
                 "XDG_STATE_HOME=${DECK_TEST_ARTIFACTS}/contract/xdg-state" "ASAN_OPTIONS=detect_leaks=0")
catch_discover_tests(tests_contract TEST_PREFIX "contract ${DECK_PLATFORM}: " DISCOVERY_MODE ${DECK_DISCOVERY_MODE}
                     PROPERTIES LABELS "contract" ENVIRONMENT "${contract_env}")

# The app-info note: deck_app_info() on a tiny program, read back as the boot menu reads it.
find_package(Python3 3.8 REQUIRED COMPONENTS Interpreter)
add_executable(deck_app_info_probe app_info/Probe.cpp)
deck_app_info(deck_app_info_probe NAME "deck probe" VERSION ${PROJECT_VERSION} ID org.freesp16.deck.probe
              ICON ${CMAKE_CURRENT_SOURCE_DIR}/app_info/icon.png)
add_test(NAME "app_info: note" COMMAND Python3::Interpreter ${DECK_APP_INFO_TOOL} --check
                                       $<TARGET_FILE:deck_app_info_probe>)
set_tests_properties("app_info: note" PROPERTIES LABELS "unit:app_info" PASS_REGULAR_EXPRESSION
                     "app-info: deck probe ${PROJECT_VERSION} \\(org.freesp16.deck.probe\\), icon 128 x 128")
