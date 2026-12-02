# Compiler flags and the module helper.
#
# app_module(<name> [SOURCES ...] [DEPS ...] [LIBS ...])
#   A static library app_<name> (alias app::<name>) with src/ and the generated headers on the include path. DEPS are
#   other app::<module> targets; tools/lint/check-deps.py checks that #include lines respect the same layer rules
#   (plan §3.2).
#
# The target platform, OS and APP_RT_CHECKS reach code through the generated "base/Config.h", not through compile
# definitions: a public header that tests them then means the same in every target that includes it.

set(APP_WARNINGS -Wall -Wextra -Wpedantic -Wshadow -Wnon-virtual-dtor -Wcast-align -Wunused -Woverloaded-virtual
                 -Wnull-dereference -Wdouble-promotion -Wformat=2 -Wimplicit-fallthrough -Wundef)
if(APP_WERROR)
    list(APPEND APP_WARNINGS -Werror)
endif()

# Same floating-point rules everywhere: no contraction into fused multiply-add, so the scalar and SIMD paths of a
# kernel give the same bits on every architecture (plan §6.1 "no-fuse").
set(APP_FP_FLAGS -ffp-contract=off -fno-math-errno)

set(APP_ARCH_FLAGS "")
if(APP_ARCH STREQUAL "x86_64")
    list(APPEND APP_ARCH_FLAGS -msse2)
elseif(APP_ARCH STREQUAL "armv7" AND APP_PLATFORM STREQUAL "imx6")
    list(APPEND APP_ARCH_FLAGS -march=armv7-a -mtune=cortex-a9 -mfpu=neon -mfloat-abi=softfp -mthumb)
elseif(APP_ARCH STREQUAL "armv7")
    list(APPEND APP_ARCH_FLAGS -mfpu=neon)
endif()

set(APP_GENERATED_DIR ${PROJECT_BINARY_DIR}/generated)
foreach(p imx6 linux headless)
    set(APP_IS_PLATFORM_${p} 0)
endforeach()
set(APP_IS_PLATFORM_${APP_PLATFORM} 1)
foreach(os linux macos windows android)
    set(APP_IS_OS_${os} 0)
endforeach()
set(APP_IS_OS_${APP_OS} 1)
if(APP_RT_CHECKS)
    set(APP_RT_CHECKS_01 1)
else()
    set(APP_RT_CHECKS_01 0)
endif()
configure_file(${CMAKE_CURRENT_LIST_DIR}/Config.h.in ${APP_GENERATED_DIR}/base/Config.h @ONLY)

function(app_target_defaults target)
    target_compile_options(${target} PRIVATE ${APP_WARNINGS} ${APP_FP_FLAGS} ${APP_ARCH_FLAGS}
                                             -ffunction-sections -fdata-sections)
    target_include_directories(${target} PRIVATE ${APP_GENERATED_DIR})
    if(APP_SANITIZERS)
        target_compile_options(${target} PRIVATE -fsanitize=address,undefined -fno-omit-frame-pointer)
        target_link_options(${target} PRIVATE -fsanitize=address,undefined)
    endif()
endfunction()

function(app_module name)
    cmake_parse_arguments(M "" "" "SOURCES;DEPS;LIBS" ${ARGN})
    add_library(app_${name} STATIC ${M_SOURCES})
    add_library(app::${name} ALIAS app_${name})
    target_include_directories(app_${name} PUBLIC ${PROJECT_SOURCE_DIR}/src ${APP_GENERATED_DIR})
    target_link_libraries(app_${name} PUBLIC ${M_DEPS} ${M_LIBS})
    app_target_defaults(app_${name})
endfunction()

if(CMAKE_BUILD_TYPE STREQUAL "Release")
    add_link_options(-Wl,--gc-sections)
endif()
