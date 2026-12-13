# app: start-up wiring, the UI loop and the executable.
app_module(app SOURCES Settings.cpp Bootstrap.cpp Document.cpp DevConsole.cpp EngineHost.cpp GuiHost.cpp
                      units/Unit.cpp units/sp16/Sp16Unit.cpp
                      units/djs1000/Djs1000Unit.cpp units/djs1000/DjsSection.cpp units/djs1000/DeckTempo.cpp
                      ModelParamSource.cpp SampleHost.cpp SettingsValues.cpp SurfaceHost.cpp UiRouter.cpp UiSync.cpp
                      MidiHost.cpp AudioBeatSync.cpp AudioHost.cpp UtilitySync.cpp PluginHost.cpp PluginPresets.cpp FxPresetSource.cpp
                      ControllerHost.cpp ControllerProfiles.cpp
                      PowerHost.cpp NetworkHost.cpp BootMenuSession.cpp TouchCalibrate.cpp web/WebProtocol.cpp web/WebServer.cpp web/WebRtcAudio.cpp stream/RtpProtocol.cpp stream/AudioStreamer.cpp SampleVolumes.cpp
                      views/FrameArea.cpp views/SystemArea.cpp views/TrackArea.cpp views/system/Controllers.cpp
                      views/frame/ProjectViews.cpp views/frame/RenderViews.cpp
                      views/frame/XfaderViews.cpp views/frame/XyFxViews.cpp
                      views/track/Shared.cpp views/track/Tracker.cpp views/track/Effects.cpp views/track/FxKeys.cpp
                      views/track/Browse.cpp views/track/Slices.cpp views/track/Lfo.cpp
                      views/track/TrackMisc.cpp views/track/Sampling.cpp views/track/Plugins.cpp
                      views/track/PluginPage.cpp views/track/PluginFx.cpp
           DEPS deck::platform deck::bootmenu deck::runtime app::services app::edit app::params app::domain app::surface app::gui app::engine
                app::midi app::sync app::audio app::plugin)
# fork 0.7.0: WEB AUDIO (web/WebRtcAudio.cpp) over WebRTC — libdatachannel on the vendored Mbed TLS (APP_WEBRTC).
if(APP_WEBRTC)
    target_link_libraries(app_app PRIVATE datachannel-static)
    target_compile_definitions(app_app PRIVATE APP_WEBRTC=1)
else()
    target_compile_definitions(app_app PRIVATE APP_WEBRTC=0)
endif()
# The release version (project() in the top CMakeLists.txt): UTILITY › INFORMATION › Version No. and the start-up log.
target_compile_definitions(app_app PRIVATE APP_VERSION="${SP16_TRACKER_VERSION}") # fork: the SP-16 Tracker version
add_executable(sp16-tracker Main.cpp)
target_link_libraries(sp16-tracker PRIVATE app::app app::plugin)

# The app-info ELF note (.note.appinfo): the name, version and 128 x 128 icon (resources/icons/app-icon.png) the boot
# menu shows without running the program (the boot menu's docs/apps.md). deck_app_info(): deck's cmake/DeckApp.cmake.
deck_app_info(sp16-tracker NAME sp16-tracker VERSION ${SP16_TRACKER_VERSION} ID ${SP16_TRACKER_APP_ID}
              ICON ${PROJECT_SOURCE_DIR}/resources/icons/app-icon.png)
app_target_defaults(sp16-tracker)
deck_deliverable(sp16-tracker)
