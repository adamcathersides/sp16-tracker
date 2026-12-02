# Helpers for the apps built on deck (also usable by deck's own examples).
#
# deck_deliverable(<executable target>)
#   Copies the program to DECK_DELIVERABLES_DIR (default <source>/deliverables/<build folder name> of the top-level
#   project), stripped in Release with the toolchain's strip (the file that goes on the stick), a plain copy otherwise.
#   The build tree keeps the original with its debug info; each build folder gets its own deliverables folder.
#
# deck_app_info(<executable target> NAME <name> VERSION <x.y.z> ID <reverse-dns id> ICON <png>)
#   Adds the boot menu's app-info ELF note (.note.appinfo: name, version, id and a square RGBA icon whose side is a
#   multiple of 128) that the SP-16 boot menu reads without running the program. Format and checker: deck's
#   tools/gen_app_info.py (`gen_app_info.py --check <program>`).
get_filename_component(DECK_BUILD_NAME "${CMAKE_BINARY_DIR}" NAME)
set(DECK_DELIVERABLES_DIR "${CMAKE_SOURCE_DIR}/deliverables/${DECK_BUILD_NAME}"
    CACHE PATH "Where deck_deliverable() copies the programs")
set(DECK_APP_INFO_TOOL "${CMAKE_CURRENT_LIST_DIR}/../tools/gen_app_info.py" CACHE INTERNAL "")

function(deck_deliverable target)
    get_target_property(name ${target} OUTPUT_NAME)
    if(NOT name)
        set(name ${target})
    endif()
    set(dest "${DECK_DELIVERABLES_DIR}/${name}${CMAKE_EXECUTABLE_SUFFIX}")
    if(CMAKE_BUILD_TYPE STREQUAL "Release" AND CMAKE_STRIP)
        set(copy "${CMAKE_STRIP}" -o "${dest}" "$<TARGET_FILE:${target}>")
        set(how "stripped")
    else()
        set(copy "${CMAKE_COMMAND}" -E copy "$<TARGET_FILE:${target}>" "${dest}")
        set(how "copied")
    endif()
    add_custom_command(OUTPUT "${dest}"
                       COMMAND "${CMAKE_COMMAND}" -E make_directory "${DECK_DELIVERABLES_DIR}"
                       COMMAND ${copy}
                       DEPENDS ${target} "$<TARGET_FILE:${target}>"
                       COMMENT "Deliverable (${how}): ${DECK_BUILD_NAME}/${name}${CMAKE_EXECUTABLE_SUFFIX}"
                       VERBATIM)
    add_custom_target(${target}_deliverable ALL DEPENDS "${dest}")
endfunction()

function(deck_app_info target)
    cmake_parse_arguments(A "" "NAME;VERSION;ID;ICON" "" ${ARGN})
    foreach(arg NAME VERSION ID ICON)
        if(NOT A_${arg})
            message(FATAL_ERROR "deck_app_info(${target}): ${arg} is required")
        endif()
    endforeach()
    find_package(Python3 3.8 REQUIRED COMPONENTS Interpreter)
    set(out ${CMAKE_CURRENT_BINARY_DIR}/generated/${target}/AppInfoNote.cpp)
    add_custom_command(
        OUTPUT ${out}
        COMMAND Python3::Interpreter ${DECK_APP_INFO_TOOL} ${A_ICON} ${out} ${A_NAME} ${A_VERSION} ${A_ID}
        DEPENDS ${DECK_APP_INFO_TOOL} ${A_ICON}
        COMMENT "Generating the app-info note of ${target}"
        VERBATIM)
    target_sources(${target} PRIVATE ${out})
endfunction()
