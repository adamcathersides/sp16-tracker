// Per-user directories. On the desktop these follow the XDG base-directory rules; on the unit the sp16 platform
// supplies fixed paths of its own and does not use these.
#pragma once

#include <string>

namespace deck::base::os
{
std::string homeDirectory();
std::string configDirectory(); // $XDG_CONFIG_HOME or ~/.config
std::string dataDirectory();   // $XDG_DATA_HOME or ~/.local/share
std::string cacheDirectory();  // $XDG_CACHE_HOME or ~/.cache
std::string runtimeDirectory(); // $XDG_RUNTIME_DIR, else the temp directory
std::string tempDirectory();   // $TMPDIR or /tmp
} // namespace deck::base::os
