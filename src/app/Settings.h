// Program settings: key=value pairs from a config file and the command line (the command line wins). The same map
// is handed to the platform (hal::PlatformSettings).
//
//   freesp16 [--config=<file>] [--<key>=<value> | <key>=<value>] …
//
// Config file: one key=value per line, '#' starts a comment.
#pragma once

#include "base/Result.h"
#include "hal/Platform.h"

#include <span>
#include <string>

namespace app
{
// Parses argv (without argv[0]). "--help" sets the key "help".
base::Result<hal::PlatformSettings> parseCommandLine(std::span<const char* const> args);
// Merges a key=value file under `settings` (existing keys are kept).
base::Result<void> mergeConfigFile(const std::string& path, hal::PlatformSettings& settings);
// Parses one key=value text (a config file's contents) into `out`, keeping keys already present.
void mergeConfigText(std::string_view text, hal::PlatformSettings& out);

const char* usage() noexcept;
} // namespace app
