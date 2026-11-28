# app: start-up wiring, the UI loop and the executable.
app_module(app SOURCES Settings.cpp Bootstrap.cpp Document.cpp Loop.cpp DevConsole.cpp EngineHost.cpp GuiHost.cpp
                      ModelParamSource.cpp SampleHost.cpp SettingsValues.cpp SurfaceHost.cpp UiRouter.cpp UiSync.cpp
                      MidiHost.cpp ExtAudioHost.cpp UtilitySync.cpp PluginHost.cpp ControllerHost.cpp ControllerProfiles.cpp
                      PowerHost.cpp TouchCalibrate.cpp SampleVolumes.cpp
                      views/FrameArea.cpp views/SystemArea.cpp views/TrackArea.cpp views/system/Controllers.cpp
                      views/frame/ProjectViews.cpp views/frame/RenderViews.cpp
                      views/track/Shared.cpp views/track/Sequence.cpp views/track/Effects.cpp views/track/FxKeys.cpp
                      views/track/Browse.cpp views/track/Motion.cpp views/track/Slices.cpp views/track/Lfo.cpp
                      views/track/TrackMisc.cpp views/track/Sampling.cpp views/track/Plugins.cpp
           DEPS app::platform app::services app::edit app::params app::domain app::surface app::gui app::engine
                app::midi app::sync app::audio app::plugin)
add_executable(freesp16 Main.cpp)
target_link_libraries(freesp16 PRIVATE app::app app::plugin)
app_target_defaults(freesp16)
app_deliverable(freesp16)
