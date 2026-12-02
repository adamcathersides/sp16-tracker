// Storage rooted in a few directories (desktop: XDG; headless: one temp tree). No removable volumes.
#pragma once

#include "deck/hal/System.h"

namespace deck::platform::shared
{
class BasicStorage final : public hal::Storage
{
public:
    explicit BasicStorage(hal::StoragePaths paths);
    hal::StoragePaths paths() const override { return paths_; }
    std::vector<hal::Volume> volumes() override;

private:
    hal::StoragePaths paths_;
};

// XDG directories with a sub-directory named by the app id (hal::appIdentity) each; `dataOverride` replaces the data root when not empty.
hal::StoragePaths xdgPaths(const std::string& dataOverride = {});
// Everything under one root (headless): root/data, root/config, …
hal::StoragePaths rootedPaths(const std::string& root);
} // namespace deck::platform::shared
