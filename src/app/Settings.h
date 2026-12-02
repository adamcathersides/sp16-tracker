// Program settings: key=value pairs from the command line, the environment and a config file, in that order of
// precedence. The same map is handed to the platform (hal::PlatformSettings).
//
//   freesp16 [--config=<file>] [--<key>=<value> | <key>=<value>] …
//
// Environment: FREESP16_<KEY>=value is the setting <key> (FREESP16_AUDIO_DEVICE → audio_device). Started by the boot
// menu (github.com/freesp16/bootmenu, docs/apps.md), the prefix is the one the menu gives the app's id
// (BOOTMENU_APP_ID; a stick file renamed freesp16-v2 reads FREESP16_V2_*), and the menu exports the key=value lines
// of <stick>/<id>.conf with it.
// Config file: one key=value per line, '#' starts a comment. The merging is deck's (deck/runtime/Settings.h).
#pragma once

#include "deck/runtime/Settings.h"

namespace app
{
using deck::runtime::environmentPrefix;
using deck::runtime::get;
using deck::runtime::getNumber;
using deck::runtime::mergeAppEnvironment;
using deck::runtime::mergeConfigFile;
using deck::runtime::mergeConfigText;
using deck::runtime::mergeEnvironment;
using deck::runtime::parseCommandLine;

// freesp16's --help text.
const char* usage() noexcept;
} // namespace app
