# platforms: the one implementation of deck::hal this build runs on (DECK_PLATFORM), plus platforms/shared (OS-neutral
# pieces several platforms use: software audio devices, loopback MIDI, memory surfaces, desktop tuning). Their headers
# are deck's internals: an app needs deck::platform and deck/hal/Platform.h only.
#
#   deck::platform_shared        OS-neutral; may use base/os, never OS headers
#   deck::platform_shared_linux  ALSA and X11 pieces shared by linux and sp16
#   deck::platform_sp16_io  the unit's device-independent codecs and links (every Linux build: host-tested)
#   deck::platform_pi5_io   the Pi 5's evdev, GPIO and UART MIDI (Linux builds whose kernel headers have the GPIO v2 uAPI)
#   deck::platform_headless the headless backend, in every build (tests create it next to the real one)
#   deck::platform          the selected target (headless | linux | pi5 | sp16); defines deck::hal::createPlatform()
file(GLOB_RECURSE PLATFORM_SHARED_SOURCES CONFIGURE_DEPENDS shared/*.cpp)
list(FILTER PLATFORM_SHARED_SOURCES EXCLUDE REGEX "/shared/linux/")
deck_module(platform_shared PLATFORM SOURCES ${PLATFORM_SHARED_SOURCES} DEPS deck::hal)

if(DECK_OS STREQUAL "linux" AND NOT DECK_PLATFORM STREQUAL "headless")
    add_subdirectory(shared/linux)
endif()
if(DECK_OS STREQUAL "linux")
    add_subdirectory(sp16/io ${CMAKE_CURRENT_BINARY_DIR}/sp16_io)
    # The GPIO v2 uAPI (Linux 5.10): the unit's 2.6-era kernel headers lack it, so armel builds skip the Pi pieces.
    include(CheckIncludeFileCXX)
    check_include_file_cxx(linux/gpio.h DECK_HAVE_LINUX_GPIO_H)
    if(DECK_HAVE_LINUX_GPIO_H)
        add_subdirectory(pi5/io ${CMAKE_CURRENT_BINARY_DIR}/pi5_io)
    elseif(DECK_PLATFORM STREQUAL "pi5")
        message(FATAL_ERROR "deck: DECK_PLATFORM=pi5 needs the kernel's GPIO v2 uAPI header <linux/gpio.h>")
    endif()
endif()
add_subdirectory(headless)
if(NOT DECK_PLATFORM STREQUAL "headless")
    add_subdirectory(${DECK_PLATFORM})
endif()
