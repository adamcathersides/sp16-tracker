# app: start-up wiring, the UI loop and the executable.
app_module(app SOURCES Settings.cpp Bootstrap.cpp Loop.cpp DevConsole.cpp DEPS app::platform)
add_executable(freesp16 Main.cpp)
target_link_libraries(freesp16 PRIVATE app::app)
app_target_defaults(freesp16)
