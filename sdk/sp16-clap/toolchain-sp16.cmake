# Toolchain file for plug-ins that run on the TORAIZ SP-16 (ARMv7-A Cortex-A9, armel softfp + NEON, glibc 2.13):
# the SP-16 cross toolchain (deck's toolchains/sp16/sp16-armel.cmake, inside the sp16-toolchain image), plus the
# SDK's static C++ runtime. Check the result with sdk/sp16-clap/check-plugin.sh before copying it to the unit's
# plug-in folder. SP16_TOOLCHAIN_FILE overrides where the toolchain file is looked for.
if(NOT SP16_TOOLCHAIN_FILE)
    foreach(candidate /opt/sp16/sp16-armel.cmake ${CMAKE_CURRENT_LIST_DIR}/../../../deck/toolchains/sp16/sp16-armel.cmake
                      /opt/sp16/cross.cmake)
        if(EXISTS ${candidate})
            set(SP16_TOOLCHAIN_FILE ${candidate})
            break()
        endif()
    endforeach()
endif()
include(${SP16_TOOLCHAIN_FILE})
set(SP16_CLAP_STATIC_RUNTIME ON CACHE BOOL "" FORCE)
