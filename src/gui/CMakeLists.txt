# gui/: the GUI (plan §12): render (DrawList, damage, the offline glyph atlas, the software rasteriser), theme (generated
# from resources/design/tokens.json by tools/gen/gen_theme.py). Includes base, viewmodel, params and hal.
find_package(Python3 3.8 REQUIRED COMPONENTS Interpreter)
set(APP_GUI_GENERATED ${CMAKE_BINARY_DIR}/generated)
set(APP_THEME_HEADER ${APP_GUI_GENERATED}/gui/ThemeTokens.h)
add_custom_command(
    OUTPUT ${APP_THEME_HEADER}
    COMMAND Python3::Interpreter ${PROJECT_SOURCE_DIR}/tools/gen/gen_theme.py ${PROJECT_SOURCE_DIR}/resources/design/tokens.json
            ${APP_THEME_HEADER}
    DEPENDS ${PROJECT_SOURCE_DIR}/resources/design/tokens.json ${PROJECT_SOURCE_DIR}/tools/gen/gen_theme.py
    COMMENT "Generating the theme from tokens.json"
    VERBATIM)

# Screens: one directory per screen (gui/screens/<screen>/), registered by gui/screens/Screens.cpp.
file(GLOB_RECURSE APP_GUI_SCREENS CONFIGURE_DEPENDS ${CMAKE_CURRENT_SOURCE_DIR}/screens/*.cpp)
# Widgets (gui/widgets/) and the feature popups (gui/popups/, registered by gui/screens/Screens.cpp registerPopups):
# globbed so the screen lanes add files without touching this list.
file(GLOB APP_GUI_WIDGETS CONFIGURE_DEPENDS ${CMAKE_CURRENT_SOURCE_DIR}/widgets/*.cpp)
file(GLOB_RECURSE APP_GUI_POPUPS CONFIGURE_DEPENDS ${CMAKE_CURRENT_SOURCE_DIR}/popups/*.cpp)

app_module(gui
    SOURCES
        ${APP_THEME_HEADER}
        EmbeddedAtlas.cpp
        core/Columns.cpp
        core/Feeds.cpp
        core/Navigator.cpp
        core/Shell.cpp
        theme/Draw.cpp
        theme/Glyphs.cpp
        ${APP_GUI_WIDGETS}
        ${APP_GUI_POPUPS}
        ${APP_GUI_SCREENS}
    DEPS deck::base deck::hal deck::board deck::render app::params)
target_include_directories(app_gui PUBLIC ${APP_GUI_GENERATED})
# The unit's build carries its 0.625 atlas inside the program (gui::registerEmbeddedAtlas → deck's
# GlyphAtlas::setEmbedded): a boot menu starts it from a RAM disk, where no resources/ folder sits beside it.
# The desktop build (fork, 2026-12-11) carries both scales: the release ships it as one file, with no resources/ beside
# it (a window picks 0.625 or 1.0 by its scale); without them the text did not render.
set(APP_ATLAS_DIR ${PROJECT_SOURCE_DIR}/resources/atlas)
if(DECK_PLATFORM STREQUAL "sp16")
    set_source_files_properties(EmbeddedAtlas.cpp PROPERTIES
        COMPILE_DEFINITIONS "APP_EMBED_ATLAS_0625=\"${APP_ATLAS_DIR}/atlas-inter-4.1-0.625.bin\""
        OBJECT_DEPENDS ${APP_ATLAS_DIR}/atlas-inter-4.1-0.625.bin)
elseif(DECK_PLATFORM STREQUAL "linux")
    set_source_files_properties(EmbeddedAtlas.cpp PROPERTIES
        COMPILE_DEFINITIONS "APP_EMBED_ATLAS_0625=\"${APP_ATLAS_DIR}/atlas-inter-4.1-0.625.bin\";APP_EMBED_ATLAS_1=\"${APP_ATLAS_DIR}/atlas-inter-4.1-1.bin\""
        OBJECT_DEPENDS "${APP_ATLAS_DIR}/atlas-inter-4.1-0.625.bin;${APP_ATLAS_DIR}/atlas-inter-4.1-1.bin")
endif()
