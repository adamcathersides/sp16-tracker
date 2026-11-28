# app: start-up wiring, the UI loop and the executable.
app_module(app SOURCES Settings.cpp Bootstrap.cpp Document.cpp Loop.cpp DevConsole.cpp
           DEPS app::platform app::services app::edit app::params)
add_executable(freesp16 Main.cpp)
target_link_libraries(freesp16 PRIVATE app::app app::plugin)
app_target_defaults(freesp16)
