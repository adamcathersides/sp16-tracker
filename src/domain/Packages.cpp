#include "domain/Packages.h"

#include "base/os/File.h"
#include "domain/Projects.h"
#include "services/interop/sp16/Exporter.h"
#include "services/interop/sp16/StockPackage.h"

#include <map>
#include <system_error>

namespace domain::packages
{
namespace
{
namespace fs = std::filesystem;
namespace sp = services::interop::sp16;

constexpr std::size_t kMaxSampleBytes = std::size_t {1} << 30;   // lint-ok: 1 GiB (a WAV's practical limit here)
constexpr std::size_t kMaxSidecarBytes = sp::kMaxWavDatBytes;
} // namespace

base::Result<Saved> savePackage(const model::Project& project, std::string_view name, const fs::path& folder,
                                const SampleFile& fileOf)
{
    using R = base::Result<Saved>;
    if (const auto why = projects::validateName(name))
        return R::failure(std::string(*why));
    // Each pool sample gets a URL of its own (two samples may share a file name: the package renames the second);
    // the file name part is what the package stores it as.
    std::map<std::string, fs::path> files; // URL → file
    std::map<std::string, std::string> urlOf; // pool id → URL (the exporter asks once per track)
    int index = 0;
    sp::ExportOptions eo;
    eo.sampleUrl = [&](const model::SampleRef& ref) -> std::optional<std::string> {
        if (const auto it = urlOf.find(ref.id); it != urlOf.end())
            return it->second;
        const auto file = fileOf ? fileOf(ref) : std::nullopt;
        std::string leaf = file ? file->filename().string() : (ref.name.empty() ? std::string("sample.wav") : ref.name);
        const std::string url = "$Int0/%Smp/" + std::to_string(index++) + "/" + leaf;
        if (file)
            files.emplace(url, *file);
        urlOf.emplace(ref.id, url);
        return url;
    };
    auto ex = sp::exportTree(project, nullptr, eo);
    if (! ex)
        return ex.error();
    Saved out;
    out.lost = ex.value().report.count(sp::Severity::Lost);
    std::optional<base::Error> readError;
    auto pack = sp::packTree(
        ex.value().tree, name,
        [&](const std::string& url) -> std::optional<sp::PackSample> {
            const auto it = files.find(url);
            std::error_code ec;
            if (it == files.end() || ! fs::is_regular_file(it->second, ec))
            {
                ++out.missing;
                return std::nullopt;
            }
            auto data = base::os::readFile(it->second.string(), kMaxSampleBytes);
            if (! data)
            {
                readError = base::Error {"Could not read " + it->second.filename().string(), data.error().detail};
                return std::nullopt;
            }
            sp::PackSample s {std::move(data.value()), std::nullopt};
            const fs::path dat = it->second.string() + ".dat";
            if (fs::is_regular_file(dat, ec))
                if (auto d = base::os::readFile(dat.string(), kMaxSidecarBytes))
                    s.sidecar = std::move(d.value());
            ++out.samples;
            return s;
        });
    if (readError)
        return *readError;
    if (! pack)
        return pack.error();
    auto bytes = sp::writePackage(pack.value());
    if (! bytes)
        return bytes.error();
    std::error_code ec;
    fs::create_directories(folder, ec);
    out.file = folder / (std::string(name) + std::string(sp::kPackageExtension));
    const fs::path staging = out.file.string() + ".new";
    if (auto w = base::os::writeFileSynced(staging.string(), bytes.value()); ! w)
        return R::failure("Could not write the package", w.error().detail);
    fs::rename(staging, out.file, ec);
    if (ec)
    {
        fs::remove(staging, ec);
        return R::failure("Could not write the package", ec.message());
    }
    return out;
}
} // namespace domain::packages
