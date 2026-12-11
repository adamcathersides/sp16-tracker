# install(): the public headers, the generated deck/Config.h, the libraries of this build's platform and the CMake
# package, so an app finds a prebuilt deck with find_package(deck CONFIG) (FetchContent's FIND_PACKAGE_ARGS too).
include(GNUInstallDirs)
include(CMakePackageConfigHelpers)

get_property(deck_modules GLOBAL PROPERTY DECK_MODULES)
install(TARGETS ${deck_modules} EXPORT deckTargets
        ARCHIVE DESTINATION ${CMAKE_INSTALL_LIBDIR}
        LIBRARY DESTINATION ${CMAKE_INSTALL_LIBDIR}
        INCLUDES DESTINATION ${CMAKE_INSTALL_INCLUDEDIR})
if(TARGET deck_wayland_protocols)
    install(TARGETS deck_wayland_protocols EXPORT deckTargets ARCHIVE DESTINATION ${CMAKE_INSTALL_LIBDIR})
endif()
# Every header of src/deck, the platforms' own included (tests and tools reach into a backend: "deck/platforms/…").
# Header by header, so the folders of planned platforms (a README only) are not created.
file(GLOB_RECURSE deck_headers RELATIVE ${deck_SOURCE_DIR}/src ${deck_SOURCE_DIR}/src/deck/*.h)
foreach(header IN LISTS deck_headers)
    get_filename_component(dir ${header} DIRECTORY)
    install(FILES ${deck_SOURCE_DIR}/src/${header} DESTINATION ${CMAKE_INSTALL_INCLUDEDIR}/${dir})
endforeach()
install(FILES ${DECK_GENERATED_DIR}/deck/Config.h DESTINATION ${CMAKE_INSTALL_INCLUDEDIR}/deck)
install(FILES ${deck_SOURCE_DIR}/cmake/DeckApp.cmake DESTINATION ${CMAKE_INSTALL_LIBDIR}/cmake/deck)
install(DIRECTORY ${deck_SOURCE_DIR}/cmake/package DESTINATION ${CMAKE_INSTALL_LIBDIR}/cmake/deck)
install(FILES ${deck_SOURCE_DIR}/tools/gen_app_info.py DESTINATION ${CMAKE_INSTALL_LIBDIR}/cmake/tools)

install(EXPORT deckTargets NAMESPACE deck:: DESTINATION ${CMAKE_INSTALL_LIBDIR}/cmake/deck)
configure_package_config_file(${deck_SOURCE_DIR}/cmake/deckConfig.cmake.in ${PROJECT_BINARY_DIR}/deckConfig.cmake
                              INSTALL_DESTINATION ${CMAKE_INSTALL_LIBDIR}/cmake/deck)
write_basic_package_version_file(${PROJECT_BINARY_DIR}/deckConfigVersion.cmake COMPATIBILITY SameMajorVersion)
install(FILES ${PROJECT_BINARY_DIR}/deckConfig.cmake ${PROJECT_BINARY_DIR}/deckConfigVersion.cmake
        DESTINATION ${CMAKE_INSTALL_LIBDIR}/cmake/deck)
