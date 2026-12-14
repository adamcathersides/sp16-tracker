// PROJECT / OPEN / DELETE through the router's "project" view over a real app::Document: create, save, save as,
// list, open, rename (the open project follows), duplicate, delete (not the open one), name validation.
#include "app/Document.h"
#include "app/UiRouter.h"
#include "app/views/Areas.h"

#include "edit/Commands.h"
#include "gui/screens/project/ProjectSource.h"
#include "model/Project.h"

#include "deck/hal/Platform.h"
#include "deck/os/File.h"
#include "deck/os/Paths.h"
#include "deck/os/Process.h"

#include <catch_amalgamated.hpp>

#include <algorithm>
#include <filesystem>
#include <fstream>
#include <span>

#include <sys/stat.h>

namespace fs = std::filesystem;

namespace
{
// The headless platform with one removable volume (a USB stick) mounted at `stick`.
class StickPlatform final : public hal::Platform
{
public:
    StickPlatform(std::unique_ptr<hal::Platform> base, std::vector<fs::path> sticks, bool readOnly)
        : base_(std::move(base)), storage_(base_->storage(), std::move(sticks), readOnly)
    {
    }
    std::string_view id() const noexcept override { return base_->id(); }
    std::string describe() const override { return base_->describe(); }
    hal::Capabilities caps() const noexcept override { return base_->caps(); }
    const hal::BoardProfile& board() const noexcept override { return base_->board(); }
    hal::Clock& clock() noexcept override { return base_->clock(); }
    hal::AudioSystem& audio() noexcept override { return base_->audio(); }
    hal::MidiSystem& midi() noexcept override { return base_->midi(); }
    hal::Storage& storage() noexcept override { return storage_; }
    hal::Power& power() noexcept override { return base_->power(); }
    hal::Sensors& sensors() noexcept override { return base_->sensors(); }
    hal::SystemTuning& tuning() noexcept override { return base_->tuning(); }
    base::threads::ThreadMap& threadMap() noexcept override { return base_->threadMap(); }

private:
    class Storage final : public hal::Storage
    {
    public:
        Storage(hal::Storage& base, std::vector<fs::path> sticks, bool readOnly)
            : base_(base), sticks_(std::move(sticks)), readOnly_(readOnly)
        {
        }
        hal::StoragePaths paths() const override { return base_.paths(); }
        std::vector<hal::Volume> volumes() override
        {
            std::vector<hal::Volume> out;
            for (std::size_t i = 0; i < sticks_.size(); ++i)
            {
                hal::Volume v;
                v.id = "sd" + std::string(1, static_cast<char>('a' + i)) + "1";
                v.label = "STICK " + std::to_string(i + 1);
                v.mountPoint = sticks_[i].string();
                v.fileSystem = "vfat";
                v.removable = true;
                v.readOnly = readOnly_;
                out.push_back(std::move(v));
            }
            return out;
        }

    private:
        hal::Storage& base_;
        std::vector<fs::path> sticks_;
        bool readOnly_;
    };
    std::unique_ptr<hal::Platform> base_;
    Storage storage_;
};

fs::path scratch(const std::string& name)
{
    const auto dir = fs::path(APP_ARTIFACT_DIR) / "app" / ("frame-project-" + name);
    fs::remove_all(dir);
    fs::create_directories(dir);
    return dir;
}
} // namespace

TEST_CASE("Frame area: PROJECT source over the document")
{
    const auto dir = scratch("lifecycle");
    app::Document::Config dc;
    dc.dataDir = dir;
    dc.autosave = false;
    app::Document doc(dc);
    (void) doc.start(0);
    app::AppContext context;
    context.bus = &doc.bus();
    context.document = &doc;
    app::UiRouter router;
    app::registerFrameArea(router, context);
    const auto* view = static_cast<const gui::screens::ProjectView*>(router.view("project"));
    REQUIRE(view != nullptr);
    REQUIRE(view->source != nullptr);
    auto& src = *view->source;

    CHECK(src.currentName() == "Untitled");
    CHECK_FALSE(src.hasFile());
    CHECK_FALSE(src.validateName("a:b").empty());
    CHECK(src.validateName("Groove").empty());

    bool ok = false;
    std::string error;
    src.create("Groove", [&](bool k, std::string e) { ok = k, error = std::move(e); });
    REQUIRE(ok);
    CHECK(src.currentName() == "Groove");
    CHECK(src.hasFile());
    CHECK(src.exists("Groove"));
    src.create("Groove", [&](bool k, std::string) { ok = k; });
    CHECK_FALSE(ok); // exists

    doc.bus().execute(std::make_unique<edit::SetParam>(params::ParamId::ProjectTempo, core::Scope::project(), 99.0));
    CHECK(src.dirty());
    ok = false;
    src.save(gui::screens::SaveTarget::Save, "", {}, [&](bool k, std::string) { ok = k; });
    CHECK(doc.saving()); // written in the background: a frame finishes it
    doc.waitForSave();
    REQUIRE(ok);
    CHECK_FALSE(src.dirty());
    float shown = -1;
    ok = false;
    src.save(gui::screens::SaveTarget::SaveAs, "Groove_2", [&](float f) { shown = f; }, [&](bool k, std::string) { ok = k; });
    doc.waitForSave();
    REQUIRE(ok);
    CHECK(shown == 1.0f);
    CHECK(src.currentName() == "Groove_2");
    src.save(gui::screens::SaveTarget::SaveTo, "x", {}, [&](bool k, std::string) { ok = k; });
    CHECK_FALSE(ok);

    const auto rev = src.revision();
    auto rows = src.list(gui::screens::ProjectSort::Name);
    REQUIRE(rows.size() == 2);
    CHECK(rows[0].name == "Groove");
    CHECK(rows[1].name == "Groove_2");

    CHECK_FALSE(src.remove(rows[1], error)); // the open one
    REQUIRE(src.duplicate(rows[0], error));
    REQUIRE(src.rename(rows[1], "Final", error)); // the open project follows the rename
    CHECK(src.currentName() == "Final");
    CHECK(src.revision() != rev);
    rows = src.list(gui::screens::ProjectSort::Name);
    REQUIRE(rows.size() == 3);

    bool opened = false;
    std::vector<std::string> missing;
    src.open(rows[0], {}, [&](bool k, std::string, std::vector<std::string> m) { opened = k, missing = std::move(m); });
    REQUIRE(opened);
    CHECK(src.currentName() == rows[0].name);
    CHECK(doc.bus().project().settings.tempo == 99.0);
    CHECK(missing.empty());
    const auto copy = std::find_if(rows.begin(), rows.end(), [](const auto& e) { return e.name == "Groove COPY"; });
    REQUIRE(copy != rows.end());
    REQUIRE(src.remove(*copy, error));
    CHECK(src.list(gui::screens::ProjectSort::Modified).size() == 2);

    // No stock SP-16 files (DESIGN-v2 §2): a .prj / .tpkg next to the bundles is not offered.
    for (const char* f : {"BASIC.PRJ", "Live Set.tpkg"})
        std::ofstream(doc.projectsDir() / f) << "vltrgzip";
    CHECK(src.list(gui::screens::ProjectSort::Modified).size() == 2);
}

namespace
{
// Two sticks on two devices other than the projects': two tmpfs mounts (each its own st_dev).
std::vector<fs::path> otherDevices(const fs::path& projects)
{
    std::vector<fs::path> out;
    struct stat p {};
    if (::stat(projects.c_str(), &p) != 0)
        return out;
    std::vector<dev_t> seen {p.st_dev};
    for (const auto& root : {fs::path(base::os::tempDirectory()), fs::path("/dev/shm")})
    {
        struct stat st {};
        if (::stat(root.c_str(), &st) != 0 || std::find(seen.begin(), seen.end(), st.st_dev) != seen.end())
            continue;
        seen.push_back(st.st_dev);
        const auto dir = root / ("freesp16-stick-" + std::to_string(base::os::processId()));
        fs::remove_all(dir);
        fs::create_directories(dir);
        out.push_back(dir);
    }
    return out;
}

struct UsbRig
{
    fs::path dir;
    std::unique_ptr<StickPlatform> platform;
    std::unique_ptr<app::Document> doc;
    app::AppContext context;
    app::UiRouter router;
    gui::screens::ProjectSource* src = nullptr;
    UsbRig(const std::string& name, std::vector<fs::path> sticks, bool readOnly = false) : dir(scratch(name))
    {
        auto created = hal::createPlatform({"freesp16", "freesp16"}, {{"data_root", (dir / "root").string()}});
        REQUIRE(created.ok());
        platform = std::make_unique<StickPlatform>(std::move(created.value()), std::move(sticks), readOnly);
        app::Document::Config dc;
        dc.dataDir = dir / "data";
        dc.autosave = false;
        doc = std::make_unique<app::Document>(dc);
        (void) doc->start(0);
        fs::create_directories(doc->projectsDir());
        context.bus = &doc->bus();
        context.document = doc.get();
        context.platform = platform.get();
        app::registerFrameArea(router, context);
        src = static_cast<const gui::screens::ProjectView*>(router.view("project"))->source;
    }
    bool save(const std::string& name, std::string& error)
    {
        bool ok = false;
        src->save(gui::screens::SaveTarget::SaveTo, name, {}, [&](bool k, std::string e) { ok = k, error = e; });
        doc->waitForSave();
        return ok;
    }
};
} // namespace

TEST_CASE("Frame area: SAVE TO USB saves on the stick chosen, which OPEN lists with its badge")
{
    const auto projects = scratch("save-to-usb-devices");
    auto sticks = otherDevices(projects);
    if (sticks.size() < 2)
        SKIP("needs two file systems other than the build folder's (tmpfs /tmp and /dev/shm)");
    UsbRig rig("save-to-usb", sticks);
    std::string why;
    const auto places = rig.src->usbTargets(why);
    REQUIRE(places.size() == 2);
    CHECK(places[1] == "STICK 2");
    rig.src->chooseUsbTarget(1);
    std::string error;
    REQUIRE(rig.save("Live Set", error));
    const auto bundle = sticks[1] / "freesp16-projects" / "Live Set.sixteen";
    CHECK(fs::is_regular_file(bundle / "manifest.cbor"));
    CHECK_FALSE(fs::exists(sticks[0] / "freesp16-projects"));
    CHECK(rig.doc->bundle() == bundle); // the open file: SAVE writes there from now on
    CHECK(rig.src->existsAt(gui::screens::SaveTarget::SaveTo, "Live Set"));
    CHECK_FALSE(rig.src->existsAt(gui::screens::SaveTarget::SaveAs, "Live Set")); // not in the projects folder
    const auto rows = rig.src->list(gui::screens::ProjectSort::Name);
    const auto row = std::find_if(rows.begin(), rows.end(), [](const auto& e) { return e.name == "Live Set"; });
    REQUIRE(row != rows.end());
    CHECK(row->external);
    CHECK(row->location == "STICK 2");
    CHECK(fs::path(row->path) == bundle);
    for (const auto& s : sticks)
        fs::remove_all(s);
}

TEST_CASE("Frame area: SAVE TO USB refuses a read-only stick, and the stick the projects are on")
{
    std::string error;
    SECTION("read-only")
    {
        auto sticks = otherDevices(scratch("save-to-usb-ro-devices"));
        if (sticks.empty())
            SKIP("needs a file system other than the build folder's");
        sticks.resize(1);
        UsbRig rig("save-to-usb-ro", sticks, true);
        CHECK_FALSE(rig.save("Live Set", error));
        CHECK(error == "The USB stick is read-only");
        CHECK_FALSE(fs::exists(sticks[0] / "freesp16-projects"));
        fs::remove_all(sticks[0]);
    }
    SECTION("the projects' own stick (the boot menu's): SAVE already writes there")
    {
        const auto dir = scratch("save-to-usb-same");
        UsbRig rig("save-to-usb-same", {dir}); // the same file system as the data folder
        std::string why;
        CHECK(rig.src->usbTargets(why).empty());
        CHECK(why == "Projects are already saved on this USB stick. Insert another stick to save a copy.");
        CHECK_FALSE(rig.save("Live Set", error));
        CHECK(error == why);
    }
    SECTION("no stick")
    {
        UsbRig rig("save-to-usb-none", {});
        CHECK_FALSE(rig.save("Live Set", error));
        CHECK(error == "No USB stick: insert one to save to it");
    }
}
