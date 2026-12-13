#include "domain/Projects.h"

#include "domain/SceneOps.h"
#include "services/library/FileOps.h"
#include "services/store/Bundle.h"
#include "services/store/Cbor.h"
#include "services/store/ModelCodec.h"

#include "core/Names.h"

#include <algorithm>
#include <array>
#include <chrono>
#include <cstdio>
#include <ctime>
#include <system_error>

namespace domain::projects
{
namespace fs = std::filesystem;

namespace
{
std::int64_t seconds(fs::file_time_type t)
{
    const auto sys = std::chrono::file_clock::to_sys(t);
    return std::chrono::duration_cast<std::chrono::seconds>(sys.time_since_epoch()).count();
}

// The encoded size of each scene at its defaults (what an untouched scene's chunk holds).
const std::array<std::size_t, core::kScenes>& defaultSceneBytes()
{
    static const auto sizes = [] {
        std::array<std::size_t, core::kScenes> out {};
        for (int s = 0; s < core::kScenes; ++s)
            out[static_cast<std::size_t>(s)] =
                services::store::cbor::encode(services::store::toCbor(scenes::defaultScene(s))).size();
        return out;
    }();
    return sizes;
}

bool isBundle(const fs::directory_entry& e)
{
    std::error_code ec;
    return e.is_directory(ec) && e.path().extension() == kExtension && ! e.path().stem().empty() &&
           e.path().filename().string().front() != '.';
}
} // namespace

std::optional<std::string_view> validateName(std::string_view name) noexcept
{
    return core::validateName(name);
}

fs::path bundleFor(const fs::path& folder, std::string_view name)
{
    return folder / (std::string(name) + std::string(kExtension));
}

int scenesWithContent(const fs::path& bundle)
{
    const auto& defaults = defaultSceneBytes();
    int n = 0;
    for (int s = 0; s < core::kScenes; ++s)
    {
        std::error_code ec;
        const auto size = fs::file_size(bundle / services::store::sceneChunkName(s), ec);
        if (! ec && size > defaults[static_cast<std::size_t>(s)])
            ++n;
    }
    return n;
}

std::vector<Info> list(const fs::path& folder)
{
    std::vector<Info> out;
    std::error_code ec;
    for (fs::directory_iterator it(folder, ec), end; ! ec && it != end; it.increment(ec))
    {
        if (! isBundle(*it))
            continue;
        Info info;
        info.path = it->path();
        info.name = it->path().stem().string();
        std::error_code tec;
        auto when = fs::last_write_time(it->path() / "manifest.cbor", tec);
        if (tec)
            when = fs::last_write_time(it->path(), tec);
        info.modifiedSeconds = tec ? 0 : seconds(when);
        info.scenesWithContent = scenesWithContent(it->path());
        out.push_back(std::move(info));
    }
    std::sort(out.begin(), out.end(), [](const Info& a, const Info& b) {
        return a.modifiedSeconds != b.modifiedSeconds ? a.modifiedSeconds > b.modifiedSeconds : a.name < b.name;
    });
    return out;
}

std::optional<Info> find(const fs::path& folder, std::string_view name)
{
    for (auto& i : list(folder))
        if (i.name == name)
            return i;
    return std::nullopt;
}

base::Result<fs::path> rename(const fs::path& bundle, std::string_view newName)
{
    if (const auto why = validateName(newName))
        return base::Result<fs::path>::failure(std::string(*why));
    const auto target = bundleFor(bundle.parent_path(), newName);
    std::error_code ec;
    if (target == bundle)
        return target;
    if (fs::exists(target, ec))
        return base::Result<fs::path>::failure("A project named " + std::string(newName) + " already exists");
    fs::rename(bundle, target, ec);
    if (ec)
        return base::Result<fs::path>::failure("Could not rename the project", ec.message());
    return target;
}

base::Result<fs::path> duplicate(const fs::path& bundle)
{
    std::error_code ec;
    if (! fs::is_directory(bundle, ec))
        return base::Result<fs::path>::failure("Project not found: " + bundle.stem().string());
    const auto folder = bundle.parent_path();
    const std::string stem = bundle.stem().string() + " COPY";
    auto target = bundleFor(folder, stem);
    for (int n = 2; fs::exists(target, ec); ++n)
        target = bundleFor(folder, stem + " " + std::to_string(n));
    if (validateName(target.stem().string()))
        return base::Result<fs::path>::failure("The copy's name would be too long");
    // Copied under a hidden name first, then renamed: a half-copied bundle is never listed.
    const auto staging = folder / ("." + target.filename().string() + ".copying");
    fs::remove_all(staging, ec);
    fs::copy(bundle, staging, fs::copy_options::recursive, ec);
    if (! ec)
        fs::rename(staging, target, ec);
    if (ec)
    {
        std::error_code ignore;
        fs::remove_all(staging, ignore);
        return base::Result<fs::path>::failure("Could not duplicate the project", ec.message());
    }
    return target;
}

base::Result<void> remove(const fs::path& bundle, const fs::path& trashFolder)
{
    std::error_code ec;
    if (! fs::is_directory(bundle, ec))
        return base::Result<void>::failure("Project not found: " + bundle.stem().string());
    services::library::FileOps ops(trashFolder);
    auto r = ops.trash(bundle);
    if (! r)
        return base::Result<void>::failure(r.error().message, r.error().detail);
    return {};
}

std::string modifiedText(std::int64_t when, std::int64_t now)
{
    const auto local = [](std::int64_t t) {
        const std::time_t tt = static_cast<std::time_t>(t);
        std::tm out {};
        if (const std::tm* p = std::localtime(&tt))
            out = *p;
        return out;
    };
    const std::tm w = local(when), n = local(now), y = local(now - 24 * 3600); // lint-ok: seconds per day
    const auto sameDay = [](const std::tm& a, const std::tm& b) { return a.tm_year == b.tm_year && a.tm_yday == b.tm_yday; };
    char buf[32];
    if (sameDay(w, n))
        std::strftime(buf, sizeof buf, "Today %H:%M", &w);
    else if (sameDay(w, y))
        std::strftime(buf, sizeof buf, "Yesterday %H:%M", &w);
    else
        std::strftime(buf, sizeof buf, "%d %b %Y", &w);
    return buf;
}
} // namespace domain::projects
