# app: start-up wiring, the UI loop and the executable.
app_module(app SOURCES Settings.cpp Bootstrap.cpp Document.cpp Loop.cpp DevConsole.cpp EngineHost.cpp GuiHost.cpp
                      ModelParamSource.cpp SampleHost.cpp SettingsValues.cpp UiRouter.cpp UiSync.cpp
                      views/FrameArea.cpp views/SystemArea.cpp views/TrackArea.cpp views/system/Controllers.cpp
                      MidiHost.cpp ExtAudioHost.cpp UtilitySync.cpp PluginHost.cpp
                      ControllerHost.cpp ControllerProfiles.cpp
           DEPS app::platform app::services app::edit app::params app::domain app::gui app::engine
                app::midi app::sync app::audio app::plugin)
add_executable(freesp16 Main.cpp)
target_link_libraries(freesp16 PRIVATE app::app app::plugin)
app_target_defaults(freesp16)
