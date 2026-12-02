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
install(DIRECTORY ${deck_SOURCE_DIR}/include/deck DESTINATION ${CMAKE_INSTALL_INCLUDEDIR})
install(FILES ${DECK_GENERATED_DIR}/deck/Config.h DESTINATION ${CMAKE_INSTALL_INCLUDEDIR}/deck)
# The platforms' own headers, for tests and tools that reach into a backend ("platforms/<p>/…").
install(DIRECTORY ${deck_SOURCE_DIR}/platforms DESTINATION ${CMAKE_INSTALL_INCLUDEDIR}/deck/internal
        FILES_MATCHING PATTERN "*.h")
install(FILES ${deck_SOURCE_DIR}/cmake/DeckApp.cmake DESTINATION ${CMAKE_INSTALL_LIBDIR}/cmake/deck)
install(DIRECTORY ${deck_SOURCE_DIR}/cmake/package DESTINATION ${CMAKE_INSTALL_LIBDIR}/cmake/deck)
install(FILES ${deck_SOURCE_DIR}/tools/gen_app_info.py DESTINATION ${CMAKE_INSTALL_LIBDIR}/cmake/tools)

install(EXPORT deckTargets NAMESPACE deck:: DESTINATION ${CMAKE_INSTALL_LIBDIR}/cmake/deck)
configure_package_config_file(${deck_SOURCE_DIR}/cmake/deckConfig.cmake.in ${PROJECT_BINARY_DIR}/deckConfig.cmake
                              INSTALL_DESTINATION ${CMAKE_INSTALL_LIBDIR}/cmake/deck)
write_basic_package_version_file(${PROJECT_BINARY_DIR}/deckConfigVersion.cmake COMPATIBILITY SameMajorVersion)
install(FILES ${PROJECT_BINARY_DIR}/deckConfig.cmake ${PROJECT_BINARY_DIR}/deckConfigVersion.cmake
        DESTINATION ${CMAKE_INSTALL_LIBDIR}/cmake/deck)
