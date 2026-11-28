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

# Screens: one directory per screen (gui/screens/<screen>/), registered by gui/screens/Screens.cpp.
file(GLOB_RECURSE APP_GUI_SCREENS CONFIGURE_DEPENDS ${CMAKE_CURRENT_SOURCE_DIR}/screens/*.cpp)

app_module(gui
    SOURCES
        ${APP_THEME_HEADER}
        render/Damage.cpp
        render/GlyphAtlas.cpp
        render/OffscreenRenderer.cpp
        render/SoftRasterizer.cpp
        core/Columns.cpp
        core/Feeds.cpp
        core/Navigator.cpp
        core/Shell.cpp
        theme/Draw.cpp
        theme/Glyphs.cpp
        widgets/Button.cpp
        widgets/CcCard.cpp
        widgets/ContextBar.cpp
        widgets/EffectIcon.cpp
        widgets/EnvelopeEditor.cpp
        widgets/KnobStrip.cpp
        widgets/LfoGraph.cpp
        widgets/ListTable.cpp
        widgets/ListRow.cpp
        widgets/Meter.cpp
        widgets/ModuleCard.cpp
        widgets/OptionSelector.cpp
        widgets/ParamColumn.cpp
        widgets/PianoKeyboard.cpp
        widgets/RailItem.cpp
        widgets/RingView.cpp
        widgets/ScaleMap.cpp
        widgets/Scrollbar.cpp
        widgets/Segmented.cpp
        widgets/StatusRow.cpp
        widgets/StepGrid.cpp
        widgets/StepRuler.cpp
        widgets/StripPreview.cpp
        widgets/Toggle.cpp
        widgets/TrackTile.cpp
        widgets/WaveformEditor.cpp
        ${APP_GUI_SCREENS}
    DEPS app::base app::hal app::params)
target_include_directories(app_gui PUBLIC ${APP_GUI_GENERATED})
