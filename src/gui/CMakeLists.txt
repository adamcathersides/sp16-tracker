# gui/: the GUI (plan §12): render (DrawList, damage, the offline glyph atlas, the software rasteriser), theme (generated
# from resources/design/tokens.json by tools/gen_theme.py). Includes base, viewmodel, params and hal.
find_package(Python3 3.8 REQUIRED COMPONENTS Interpreter)
set(APP_GUI_GENERATED ${CMAKE_BINARY_DIR}/generated)
set(APP_THEME_HEADER ${APP_GUI_GENERATED}/gui/ThemeTokens.h)
add_custom_command(
    OUTPUT ${APP_THEME_HEADER}
    COMMAND Python3::Interpreter ${PROJECT_SOURCE_DIR}/tools/gen_theme.py ${PROJECT_SOURCE_DIR}/resources/design/tokens.json
            ${APP_THEME_HEADER}
    DEPENDS ${PROJECT_SOURCE_DIR}/resources/design/tokens.json ${PROJECT_SOURCE_DIR}/tools/gen_theme.py
    COMMENT "Generating the theme from tokens.json"
    VERBATIM)

app_module(gui
    SOURCES
        ${APP_THEME_HEADER}
        render/Damage.cpp
        render/GlyphAtlas.cpp
        render/OffscreenRenderer.cpp
        render/SoftRasterizer.cpp
    DEPS app::base)
target_include_directories(app_gui PUBLIC ${APP_GUI_GENERATED})
