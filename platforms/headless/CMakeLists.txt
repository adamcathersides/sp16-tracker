# platforms/headless: no window, no sound card, no device (plan §13: CI, tests, offline rendering). Built in every
# configuration as deck::platform_headless, so a test can create it (deck::platform::headless::create) next to the
# real platform; a headless build (DECK_PLATFORM=headless) also makes it deck::platform.
deck_module(platform_headless PLATFORM SOURCES HeadlessPlatform.cpp DEPS deck::board_sp16 deck::platform_shared)
if(DECK_PLATFORM STREQUAL "headless")
    deck_module(platform PLATFORM SOURCES CreatePlatform.cpp DEPS deck::platform_headless)
endif()
