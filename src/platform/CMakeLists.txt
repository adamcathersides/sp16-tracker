# platform: the one implementation of hal/ this build runs on (APP_PLATFORM), plus platform/shared (OS-neutral pieces
# several platforms use: software audio devices, loopback MIDI, memory surfaces, desktop tuning).
#
#   app::platform_shared   OS-neutral; may use base/os, never OS headers
#   app::platform          the selected target (headless | linux | imx6); defines hal::createPlatform()
file(GLOB_RECURSE PLATFORM_SHARED_SOURCES CONFIGURE_DEPENDS shared/*.cpp)
list(FILTER PLATFORM_SHARED_SOURCES EXCLUDE REGEX "/shared/linux/")
app_module(platform_shared SOURCES ${PLATFORM_SHARED_SOURCES} DEPS app::hal)

add_subdirectory(${APP_PLATFORM})
