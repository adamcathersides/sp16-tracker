// domain::projects: PRJ-004 names on UTF-8, the projects folder listing (newest first, scenes with content from the
// chunk sizes), rename / duplicate / delete into the trash, and the modification time texts.
#include "domain/Projects.h"

#include "model/Project.h"
#include "services/store/Bundle.h"

#include <catch_amalgamated.hpp>

#include "base/os/File.h"
#include "base/os/Process.h"

#include <filesystem>
#include <thread>

namespace fs = std::filesystem;
using namespace domain::projects;

namespace
{
fs::path scratch(const std::string& name)
{
    const auto dir = fs::path(APP_ARTIFACT_DIR) / "domain" / ("projects-" + name);
    fs::remove_all(dir);
    fs::create_directories(dir);
    return dir;
}
} // namespace

TEST_CASE("projects: names (PRJ-004)")
{
    CHECK_FALSE(validateName("Groove_Sketch_03"));
    CHECK_FALSE(validateName("Caf\xC3\xA9 Night"));
    CHECK(validateName(""));
    CHECK(validateName(".hidden"));
    CHECK(validateName("a/b"));
    CHECK(validateName("what?"));
    CHECK(validateName("trailing "));
    CHECK(validateName("trailing."));
    CHECK(validateName("tab\there"));
    CHECK(validateName("bad \xC3"));         // cut short
    CHECK(validateName("over \xC0\xAF"));    // an overlong '/'
    CHECK_FALSE(validateName(std::string(64, 'x')));
    CHECK(validateName(std::string(65, 'x')));
    std::string accents;
    for (int i = 0; i < 64; ++i)
        accents += "\xC3\xA9"; // 64 code points, 128 bytes
    CHECK_FALSE(validateName(accents));
}

TEST_CASE("projects: list, rename, duplicate, delete")
{
    const auto dir = scratch("folder");
    const auto projects = dir / "Projects";
    fs::create_directories(projects);
    auto empty = model::newProject();
    REQUIRE(services::store::saveBundle(*empty, bundleFor(projects, "Empty")));
    auto full = model::newProject();
    full->scenes[0].patterns[0].cells[0][0].trig = model::Trig::Full;
    full->scenes[3].name = "B";
    REQUIRE(services::store::saveBundle(*full, bundleFor(projects, "Full")));
    fs::create_directories(projects / "not a bundle");

    auto all = list(projects);
    REQUIRE(all.size() == 2);
    const auto f = find(projects, "Full");
    REQUIRE(f);
    CHECK(f->scenesWithContent == 2);
    CHECK(find(projects, "Empty")->scenesWithContent == 0);

    CHECK_FALSE(domain::projects::rename(f->path, "Empty")); // exists
    CHECK_FALSE(domain::projects::rename(f->path, "bad/name"));
    const auto renamed = domain::projects::rename(f->path, "Song");
    REQUIRE(renamed);
    CHECK(fs::is_directory(renamed.value()));
    CHECK_FALSE(fs::exists(f->path));

    const auto copy = duplicate(renamed.value());
    REQUIRE(copy);
    CHECK(copy.value().filename() == "Song COPY.sixteen");
    const auto copy2 = duplicate(renamed.value());
    REQUIRE(copy2);
    CHECK(copy2.value().filename() == "Song COPY 2.sixteen");
    CHECK(find(projects, "Song COPY")->scenesWithContent == 2);
    CHECK(services::store::openBundle(copy.value()).ok());

    REQUIRE(domain::projects::remove(copy2.value(), dir / "trash"));
    CHECK_FALSE(fs::exists(copy2.value()));
    CHECK_FALSE(fs::is_empty(dir / "trash"));
    CHECK(list(projects).size() == 3);
}

TEST_CASE("projects: modification time texts")
{
    const std::int64_t now = 1'800'000'000;
    CHECK(modifiedText(now - 60, now).rfind("Today ", 0) == 0);
    CHECK(modifiedText(now - 24 * 3600, now).rfind("Yesterday ", 0) == 0);
    const auto old = modifiedText(now - 30 * 24 * 3600, now);
    CHECK(old.size() == 11); // "18 Nov 2026"
}


TEST_CASE("projects: the stock files of a USB stick are its .prj and its .tpkg packages")
{
    const auto root = std::filesystem::temp_directory_path() / ("freesp16-stockfiles-" + std::to_string(base::os::processId()));
    std::filesystem::remove_all(root);
    const auto disk = root / "PIONEER DJ SAMPLER";
    std::filesystem::create_directories(disk / "Projects" / "Old");
    std::filesystem::create_directories(disk / "System");
    const std::vector<std::byte> none;
    for (const auto& p : {disk / "Projects" / "A.prj", disk / "Projects" / "Old" / "B.prj", disk / "Projects" / ".C.prj",
                          disk / "System" / "data.rsm", disk / "Projects" / "Set.tpkg", disk / "Projects" / "._Set.tpkg",
                          disk / "Projects" / "notes.txt"})
        REQUIRE(base::os::writeFileSynced(p.string(), none));
    const auto files = domain::projects::stockFiles(root);
    std::vector<std::string> names;
    for (const auto& f : files)
        names.push_back(f.name + (f.package ? " (package)" : ""));
    CHECK(names == std::vector<std::string> {"A", "B", "Set (package)"});
    std::filesystem::remove_all(root);
}
