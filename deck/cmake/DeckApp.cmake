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
#
# deck_add_app(<target> NAME <name> VERSION <x.y.z> ID <reverse-dns id> [ICON <png>] [MAINTAINER <who>]
#              [PROGRAM <file name>] SOURCES <file> …)
#   The app's executable (named PROGRAM, default <target>), linked to deck::platform, deck::board and deck::runtime, with deck's compile settings, then
#   deck_package_app() on it.
#
# deck_package_app(<executable target> NAME <name> VERSION <x.y.z> ID <reverse-dns id> [ICON <png>]
#                  [MAINTAINER <who>])
#   What this platform ships:
#     sp16      the app-info note (ICON required) and the deliverable
#     linux     the deliverable; target <target>_appdir lays out package/<program>.AppDir (AppRun, desktop entry,
#               icon), and an AppImage beside it when appimagetool is on the PATH
#     pi5       the deliverable; target <target>_deb builds package/<program>_<version>_<arch>.deb: the program, its
#               desktop entry and icon, and <program>.service (full screen at boot, not enabled by the package)
#     headless  the deliverable
get_filename_component(DECK_BUILD_NAME "${CMAKE_BINARY_DIR}" NAME)
set(DECK_DELIVERABLES_DIR "${CMAKE_SOURCE_DIR}/deliverables/${DECK_BUILD_NAME}"
    CACHE PATH "Where deck_deliverable() copies the programs")
set(DECK_APP_INFO_TOOL "${CMAKE_CURRENT_LIST_DIR}/../tools/gen_app_info.py" CACHE INTERNAL "")
set(DECK_PACKAGE_TEMPLATES "${CMAKE_CURRENT_LIST_DIR}/package" CACHE INTERNAL "")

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

function(deck_add_app target)
    cmake_parse_arguments(A "" "NAME;VERSION;ID;ICON;MAINTAINER;PROGRAM" "SOURCES" ${ARGN})
    if(NOT A_SOURCES)
        message(FATAL_ERROR "deck_add_app(${target}): SOURCES is required")
    endif()
    add_executable(${target} ${A_SOURCES})
    if(A_PROGRAM)
        set_target_properties(${target} PROPERTIES OUTPUT_NAME ${A_PROGRAM})
    endif()
    target_link_libraries(${target} PRIVATE deck::platform deck::board deck::runtime)
    if(COMMAND deck_target_defaults) # deck's own build; an installed deck leaves the app's flags to the app
        deck_target_defaults(${target})
    endif()
    set(pass NAME "${A_NAME}" VERSION "${A_VERSION}" ID "${A_ID}")
    foreach(opt ICON MAINTAINER)
        if(A_${opt})
            list(APPEND pass ${opt} "${A_${opt}}")
        endif()
    endforeach()
    deck_package_app(${target} ${pass})
endfunction()

function(deck_package_app target)
    cmake_parse_arguments(A "" "NAME;VERSION;ID;ICON;MAINTAINER" "" ${ARGN})
    foreach(arg NAME VERSION ID)
        if(NOT A_${arg})
            message(FATAL_ERROR "deck_package_app(${target}): ${arg} is required")
        endif()
    endforeach()
    if(DECK_PLATFORM STREQUAL "sp16")
        if(NOT A_ICON)
            message(FATAL_ERROR "deck_package_app(${target}): the SP-16 boot menu needs an ICON")
        endif()
        deck_app_info(${target} NAME "${A_NAME}" VERSION ${A_VERSION} ID ${A_ID} ICON ${A_ICON})
    endif()
    deck_deliverable(${target})
    if(NOT DECK_PLATFORM STREQUAL "linux" AND NOT DECK_PLATFORM STREQUAL "pi5")
        return()
    endif()

    get_target_property(program ${target} OUTPUT_NAME)
    if(NOT program)
        set(program ${target})
    endif()
    string(TOLOWER "${CMAKE_SYSTEM_PROCESSOR}" cpu)
    if(cpu MATCHES "^(aarch64|arm64)$")
        set(arch arm64)
        set(appimage_arch aarch64)
    elseif(cpu MATCHES "^(x86_64|amd64)$")
        set(arch amd64)
        set(appimage_arch x86_64)
    elseif(cpu MATCHES "^arm")
        set(arch armhf)
        set(appimage_arch armhf)
    else()
        set(arch ${cpu})
        set(appimage_arch ${cpu})
    endif()
    set(DECK_PKG_NAME "${A_NAME}")
    set(DECK_PKG_PROGRAM "${program}")
    set(DECK_PKG_ID "${A_ID}")
    set(DECK_PKG_VERSION "${A_VERSION}")
    set(DECK_PKG_ARCH "${arch}")
    set(DECK_PKG_MAINTAINER "${A_MAINTAINER}")
    if(NOT DECK_PKG_MAINTAINER)
        set(DECK_PKG_MAINTAINER "${A_NAME} <noreply@localhost>")
    endif()
    set(configured "${CMAKE_CURRENT_BINARY_DIR}/package-files/${target}")
    foreach(file app.desktop AppRun kiosk.service control)
        configure_file("${DECK_PACKAGE_TEMPLATES}/${file}.in" "${configured}/${file}" @ONLY)
    endforeach()
    set(strip "")
    if(CMAKE_BUILD_TYPE STREQUAL "Release" AND CMAKE_STRIP)
        set(strip "${CMAKE_STRIP}")
    endif()
    set(icon "")
    if(A_ICON)
        get_filename_component(icon "${A_ICON}" ABSOLUTE)
    endif()
    set(common -DPROGRAM=$<TARGET_FILE:${target}> -DNAME=${program} -DID=${A_ID} -DICON=${icon}
               -DCONFIGURED=${configured} -DSTRIP=${strip} -DARCH=${appimage_arch})
    set(packages "${CMAKE_BINARY_DIR}/package")
    if(DECK_PLATFORM STREQUAL "linux")
        find_program(DECK_APPIMAGETOOL appimagetool)
        set(tool "")
        set(byproducts "")
        if(DECK_APPIMAGETOOL)
            set(tool "${DECK_APPIMAGETOOL}")
            set(byproducts "${packages}/${program}-${A_VERSION}-${appimage_arch}.AppImage")
        endif()
        add_custom_target(${target}_appdir
                          COMMAND "${CMAKE_COMMAND}" -DMODE=appdir ${common} -DOUT=${packages}/${program}.AppDir
                                  -DAPPIMAGETOOL=${tool} -DAPPIMAGE=${byproducts}
                                  -P "${DECK_PACKAGE_TEMPLATES}/Assemble.cmake"
                          DEPENDS ${target}
                          BYPRODUCTS ${byproducts}
                          COMMENT "AppDir: package/${program}.AppDir"
                          VERBATIM)
    else()
        set(deb "${packages}/${program}_${A_VERSION}_${arch}.deb")
        add_custom_target(${target}_deb
                          COMMAND "${CMAKE_COMMAND}" -DMODE=deb ${common} -DOUT=${packages}/${program}-deb -DDEB=${deb}
                                  -P "${DECK_PACKAGE_TEMPLATES}/Assemble.cmake"
                          DEPENDS ${target}
                          BYPRODUCTS ${deb}
                          COMMENT "Debian package: package/${program}_${A_VERSION}_${arch}.deb"
                          VERBATIM)
    endif()
endfunction()
