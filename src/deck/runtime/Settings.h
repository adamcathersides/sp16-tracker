// A program's settings: key=value pairs from the command line, the environment and a settings file, in that order of
// precedence (a key already set is kept). The same map is handed to the platform (hal::PlatformSettings).
//
//   <program> [--<key>=<value> | <key>=<value> | --<flag>] …
//
// Environment: <PREFIX>_<KEY>=value is the setting <key>. Started by the boot menu (its docs/apps.md), the prefix is
// the one the menu makes of the app's id (BOOTMENU_APP_ID: "my-app" → MY_APP_), and the menu exports the key=value
// lines of <stick>/<id>.conf with it; without the menu the prefix comes from the app's own id.
// Settings file: one key=value per line, '#' starts a comment; keys are read in lower case.
#pragma once

#include "deck/base/Result.h"
#include "deck/hal/Platform.h"

#include <span>
#include <string>
#include <string_view>
#include <utility>

namespace deck::runtime
{
// Parses argv without argv[0]. "--help" / "-h" set the key "help"; "--flag" alone sets "flag" to "1".
base::Result<hal::PlatformSettings> parseCommandLine(std::span<const char* const> args);
// Parses one key=value text (a settings file's contents) into `out`, keeping keys already present.
void mergeConfigText(std::string_view text, hal::PlatformSettings& out);
// A settings file the user named (Missing::Error) or one the app looks for (Missing::Ignore: no file, no settings).
enum class Missing
{
    Error,
    Ignore
};
// Merges a key=value file under `settings` (existing keys are kept).
base::Result<void> mergeConfigFile(const std::string& path, hal::PlatformSettings& settings,
                                   Missing missing = Missing::Error);
// The environment prefix of an app id, as the boot menu makes it: upper case, every other character '_', then '_'.
std::string environmentPrefix(std::string_view appId);
// Merges the `prefix`ed (name, value) pairs under `out` as lower-case keys (existing keys are kept).
void mergeEnvironment(std::span<const std::pair<std::string, std::string>> vars, std::string_view prefix,
                      hal::PlatformSettings& out);
// The prefix this process reads: the boot menu's (BOOTMENU_APP_ID) when it started us, else `appId`'s.
std::string appEnvironmentPrefix(std::string_view appId);
// mergeEnvironment of this process's variables under appEnvironmentPrefix(appId). Returns the prefix it used.
std::string mergeAppEnvironment(std::string_view appId, hal::PlatformSettings& out);

// Lookups with a default.
std::string get(const hal::PlatformSettings& s, const std::string& key, std::string fallback = {});
double getNumber(const hal::PlatformSettings& s, const std::string& key, double fallback);
} // namespace deck::runtime
