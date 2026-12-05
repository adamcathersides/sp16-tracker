# Compiler flags, the generated deck/Config.h and the module helper.
#
# deck_module(<name> [SOURCES ...] [DEPS ...] [LIBS ...])
#   A static library deck_<name> (alias deck::<name>) with src/ and the generated headers on its public include path:
#   code includes "deck/<module>/…" and a backend's own headers as "deck/platforms/<p>/…". DEPS are other
#   deck::<module> targets, LIBS system libraries; both are linked publicly.
#
# The platform, the OS and DECK_RT_CHECKS reach code through the generated "deck/Config.h", never through compile
# definitions: a public header that tests them means the same in every target that includes it, deck's or the app's.
# The warnings, the FP rules and the architecture flags stay PRIVATE to deck's own targets.

set(DECK_WARNINGS -Wall -Wextra -Wpedantic -Wshadow -Wnon-virtual-dtor -Wcast-align -Wunused -Woverloaded-virtual
                  -Wnull-dereference -Wdouble-promotion -Wformat=2 -Wimplicit-fallthrough -Wundef)
if(DECK_WERROR)
    list(APPEND DECK_WARNINGS -Werror)
endif()

# Same floating-point rules everywhere: no contraction into fused multiply-add, so the scalar and SIMD paths of a
# kernel give the same bits on every architecture.
set(DECK_FP_FLAGS -ffp-contract=off -fno-math-errno)

# The unit's Release builds are optimised (the engine is budgeted for -O2 or more): a cache that lost the level fails
# here, not as a slow binary on the unit.
if(DECK_PLATFORM STREQUAL "sp16" AND CMAKE_BUILD_TYPE STREQUAL "Release" AND
   NOT CMAKE_CXX_FLAGS_RELEASE MATCHES "-O[23]( |$)")
    message(FATAL_ERROR "SP-16 Release builds need -O2 or -O3 in CMAKE_CXX_FLAGS_RELEASE (it is '${CMAKE_CXX_FLAGS_RELEASE}')")
endif()

set(DECK_ARCH_FLAGS "")
if(DECK_ARCH STREQUAL "x86_64")
    list(APPEND DECK_ARCH_FLAGS -msse2)
elseif(DECK_ARCH STREQUAL "armv7" AND DECK_PLATFORM STREQUAL "sp16")
    list(APPEND DECK_ARCH_FLAGS -march=armv7-a -mtune=cortex-a9 -mfpu=neon -mfloat-abi=softfp -mthumb)
elseif(DECK_ARCH STREQUAL "armv7")
    list(APPEND DECK_ARCH_FLAGS -mfpu=neon)
endif()

# deck/Config.h: every macro defined 0 or 1, so `#if DECK_OS_linux` reads the same everywhere and -Wundef catches a
# file that forgot the include.
set(DECK_GENERATED_DIR ${PROJECT_BINARY_DIR}/generated)
foreach(p sp16 linux headless pi5 macos windows android)
    set(DECK_IS_PLATFORM_${p} 0)
endforeach()
set(DECK_IS_PLATFORM_${DECK_PLATFORM} 1)
foreach(os linux macos windows android)
    set(DECK_IS_OS_${os} 0)
endforeach()
set(DECK_IS_OS_${DECK_OS} 1)
if(DECK_RT_CHECKS)
    set(DECK_RT_CHECKS_01 1)
else()
    set(DECK_RT_CHECKS_01 0)
endif()
configure_file(${CMAKE_CURRENT_LIST_DIR}/Config.h.in ${DECK_GENERATED_DIR}/deck/Config.h @ONLY)

function(deck_target_defaults target)
    target_compile_options(${target} PRIVATE ${DECK_WARNINGS} ${DECK_FP_FLAGS} ${DECK_ARCH_FLAGS}
                                             -ffunction-sections -fdata-sections)
    target_include_directories(${target} PRIVATE ${DECK_GENERATED_DIR})
    if(DECK_SANITIZERS)
        target_compile_options(${target} PRIVATE -fsanitize=address,undefined -fno-omit-frame-pointer)
        target_link_options(${target} PRIVATE -fsanitize=address,undefined)
    endif()
endfunction()

function(deck_module name)
    cmake_parse_arguments(M "" "" "SOURCES;DEPS;LIBS" ${ARGN})
    add_library(deck_${name} STATIC ${M_SOURCES})
    add_library(deck::${name} ALIAS deck_${name})
    set_target_properties(deck_${name} PROPERTIES EXPORT_NAME ${name})
    target_compile_features(deck_${name} PUBLIC cxx_std_20)
    target_include_directories(deck_${name} PUBLIC $<BUILD_INTERFACE:${deck_SOURCE_DIR}/src>
                                                   $<BUILD_INTERFACE:${DECK_GENERATED_DIR}>
                                                   $<INSTALL_INTERFACE:include>)
    target_link_libraries(deck_${name} PUBLIC ${M_DEPS} ${M_LIBS})
    deck_target_defaults(deck_${name})
    set_property(GLOBAL APPEND PROPERTY DECK_MODULES deck_${name})
endfunction()

if(PROJECT_IS_TOP_LEVEL AND CMAKE_BUILD_TYPE STREQUAL "Release")
    add_link_options(-Wl,--gc-sections)
endif()
