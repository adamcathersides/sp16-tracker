# Run by deck_package_app() at build time (cmake -P): lays out one package from the built program and the files
# configured from cmake/package/*.in.
#
#   -DMODE=appdir|deb -DPROGRAM=<built file> -DNAME=<program name> -DID=<app id> -DICON=<png or empty>
#   -DCONFIGURED=<dir of the configured templates> -DOUT=<package dir> [-DDEB=<.deb file> -DSTRIP=<strip tool>]
#   [-DAPPIMAGETOOL=<tool> -DAPPIMAGE=<.AppImage file>]
cmake_minimum_required(VERSION 3.25)

file(REMOVE_RECURSE "${OUT}")
file(MAKE_DIRECTORY "${OUT}/usr/bin")
if(STRIP)
    execute_process(COMMAND "${STRIP}" -o "${OUT}/usr/bin/${NAME}" "${PROGRAM}" COMMAND_ERROR_IS_FATAL ANY)
else()
    file(COPY_FILE "${PROGRAM}" "${OUT}/usr/bin/${NAME}")
endif()
file(MAKE_DIRECTORY "${OUT}/usr/share/applications")
file(COPY_FILE "${CONFIGURED}/app.desktop" "${OUT}/usr/share/applications/${ID}.desktop")
if(ICON)
    file(MAKE_DIRECTORY "${OUT}/usr/share/icons/hicolor/128x128/apps")
    file(COPY_FILE "${ICON}" "${OUT}/usr/share/icons/hicolor/128x128/apps/${ID}.png")
endif()

# 0755 folders, 0644 files whatever the umask; the program and AppRun get their execute bits back below.
file(CHMOD_RECURSE "${OUT}" FILE_PERMISSIONS OWNER_READ OWNER_WRITE GROUP_READ WORLD_READ
                            DIRECTORY_PERMISSIONS OWNER_READ OWNER_WRITE OWNER_EXECUTE GROUP_READ GROUP_EXECUTE WORLD_READ
                                                  WORLD_EXECUTE)
set(executable OWNER_READ OWNER_WRITE OWNER_EXECUTE GROUP_READ GROUP_EXECUTE WORLD_READ WORLD_EXECUTE)
file(CHMOD "${OUT}/usr/bin/${NAME}" PERMISSIONS ${executable})

if(MODE STREQUAL "appdir")
    # The AppDir's root: AppRun, the desktop entry and the icon (what appimagetool and AppImage launchers read).
    file(COPY_FILE "${CONFIGURED}/AppRun" "${OUT}/AppRun")
    file(CHMOD "${OUT}/AppRun" PERMISSIONS ${executable})
    file(COPY_FILE "${CONFIGURED}/app.desktop" "${OUT}/${ID}.desktop")
    file(CHMOD "${OUT}/${ID}.desktop" PERMISSIONS OWNER_READ OWNER_WRITE GROUP_READ WORLD_READ)
    if(ICON)
        file(COPY_FILE "${ICON}" "${OUT}/${ID}.png")
        file(CHMOD "${OUT}/${ID}.png" PERMISSIONS OWNER_READ OWNER_WRITE GROUP_READ WORLD_READ)
    endif()
    if(APPIMAGETOOL)
        execute_process(COMMAND "${CMAKE_COMMAND}" -E env ARCH=${ARCH} "${APPIMAGETOOL}" "${OUT}" "${APPIMAGE}"
                        COMMAND_ERROR_IS_FATAL ANY)
    endif()
elseif(MODE STREQUAL "deb")
    file(MAKE_DIRECTORY "${OUT}/lib/systemd/system" "${OUT}/DEBIAN")
    file(COPY_FILE "${CONFIGURED}/kiosk.service" "${OUT}/lib/systemd/system/${NAME}.service")
    file(COPY_FILE "${CONFIGURED}/control" "${OUT}/DEBIAN/control")
    file(CHMOD_RECURSE "${OUT}/lib" "${OUT}/DEBIAN" FILE_PERMISSIONS OWNER_READ OWNER_WRITE GROUP_READ WORLD_READ
                       DIRECTORY_PERMISSIONS ${executable})
    find_program(DPKG_DEB dpkg-deb REQUIRED)
    execute_process(COMMAND "${DPKG_DEB}" --root-owner-group --build "${OUT}" "${DEB}" COMMAND_ERROR_IS_FATAL ANY)
else()
    message(FATAL_ERROR "Assemble.cmake: MODE must be appdir or deb, not '${MODE}'")
endif()
