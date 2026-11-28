// The projects folder (PRJ-001…061; v1 services/store/ProjectStore's file side): the bundles <name>.sixteen in
// <data>/Projects, their names (PRJ-004), listing with the modification time and the scenes with content, rename,
// duplicate ("<name> COPY", "<name> COPY 2", …) and delete (into the trash folder, never unlinked). The open
// document itself (open / save / save as) is app::Document. Blocking file I/O: message thread on request (a list of a
// few dozen bundles stats a few hundred small files) or a worker.
#pragma once

#include "base/Result.h"

#include <cstdint>
#include <filesystem>
#include <optional>
#include <string>
#include <string_view>
#include <vector>

namespace domain::projects
{
inline constexpr std::string_view kExtension = ".sixteen";
inline constexpr std::size_t kMaxNameLength = 64; // code points (PRJ-004)

// PRJ-004 on UTF-8: 1–64 code points, none of / \ : * ? " < > |, no leading '.'; no control characters, no trailing
// space or '.' (FAT drops them), valid UTF-8. nullopt = valid, else the reason in UI wording.
std::optional<std::string_view> validateName(std::string_view utf8) noexcept;

std::filesystem::path bundleFor(const std::filesystem::path& folder, std::string_view name);

struct Info
{
    std::string name;
    std::filesystem::path path;
    std::int64_t modifiedSeconds = 0; // since the epoch (the bundle's manifest, else the folder)
    int scenesWithContent = 0;        // from the scene chunks' sizes: a scene saved at its defaults is tiny
};
// The bundles in `folder`, newest first. Entries that are not folders ending in .sixteen are skipped.
std::vector<Info> list(const std::filesystem::path& folder);
std::optional<Info> find(const std::filesystem::path& folder, std::string_view name);
int scenesWithContent(const std::filesystem::path& bundle);

// Renames the bundle (same folder). Refused for an invalid name or one that exists. Returns the new path.
base::Result<std::filesystem::path> rename(const std::filesystem::path& bundle, std::string_view newName);
// A copy next to it named "<name> COPY" (then " COPY 2", …). Returns the copy's path.
base::Result<std::filesystem::path> duplicate(const std::filesystem::path& bundle);
// Moves the bundle into `trashFolder` (a unique name there).
base::Result<void> remove(const std::filesystem::path& bundle, const std::filesystem::path& trashFolder);

// Stock files on a disk (a USB stick from the stock firmware, PRJ-060): every .prj under `root`
// (services::interop::sp16::findStockProjects: the resume file, hidden staging copies and macOS metadata left out)
// and the .tpkg packages in the folders that hold them and in "PIONEER DJ SAMPLER/Projects". OPEN imports one as a
// new project. Sorted by path.
struct StockFile
{
    std::string name; // the file's stem
    std::filesystem::path path;
    std::int64_t modifiedSeconds = 0;
    bool package = false; // .tpkg
};
std::vector<StockFile> stockFiles(const std::filesystem::path& root);

// Display text of a modification time against `now` (local time): "Today 14:12", "Yesterday 22:40", "18 Nov 2026".
std::string modifiedText(std::int64_t whenSeconds, std::int64_t nowSeconds);
} // namespace domain::projects
