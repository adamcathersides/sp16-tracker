// PROJECT / OPEN / DELETE (PRJ-001…061): the screens' ProjectSource over app::Document (the open document: open,
// save, save as, create) and domain::projects (the projects folder: list, rename, duplicate, delete into the trash).
// No stock SP-16 project files (.prj / .tpkg / .scn): the fork neither imports nor exports them (DESIGN-v2 §2).
// SAVE TO USB saves the bundle into <stick>/freesp16-projects (the open file from then on), and OPEN lists the
// bundles there with the stick's badge. SAVE and SAVE AS write in the background (Document::
// saveInBackground: their completion runs from a later frame); the other jobs finish at once, inside the call. OPEN and
// CREATE NEW are refused while the sampling session
// holds the project (AppContext::projectChangeBlocked: a live take not saved or unloaded, a take still recording).
// Without a document (tests, a tool) the "project" view is not registered and the screens show their unavailable
// state.
#include "app/Document.h"
#include "app/SampleHost.h"
#include "app/UiRouter.h"
#include "app/views/frame/FrameParts.h"
#include "deck/hal/Platform.h"
#include "deck/os/File.h"
#include "domain/Projects.h"
#include "gui/screens/project/ProjectSource.h"
#include "model/Project.h"
#include "services/library/Locations.h"

#include <algorithm>
#include <chrono>
#include <memory>
#include <optional>
#include <system_error>

namespace app::frame
{
namespace
{
namespace fs = std::filesystem;
namespace pj = domain::projects;
using gui::screens::ProjectEntry;
using gui::screens::ProjectSort;
using gui::screens::SaveTarget;

constexpr const char* kUsbProjectsFolder = "freesp16-projects"; // SAVE TO USB, at the stick's root

std::int64_t nowSeconds()
{
    return std::chrono::duration_cast<std::chrono::seconds>(std::chrono::system_clock::now().time_since_epoch()).count();
}

class DocumentProjects final : public gui::screens::ProjectSource
{
public:
    DocumentProjects(Document& doc, SampleHost* samples, AppContext& context)
        : doc_(doc), samples_(samples), context_(context)
    {
    }

    std::vector<ProjectEntry> list(ProjectSort sort) override
    {
        std::vector<ProjectEntry> out;
        const auto now = nowSeconds();
        for (auto& info : pj::list(doc_.projectsDir()))
        {
            ProjectEntry e;
            e.name = info.name;
            e.modified = pj::modifiedText(info.modifiedSeconds, now);
            e.modifiedKey = info.modifiedSeconds;
            e.scenes = info.scenesWithContent;
            e.path = info.path.string();
            out.push_back(std::move(e));
        }
        for (auto& usb : onUsb(now)) // SAVE TO USB's bundles: they open (and save) where they are
            out.push_back(std::move(usb));
        if (sort == ProjectSort::Modified)
            std::stable_sort(out.begin(), out.end(),
                             [](const auto& a, const auto& b) { return a.modifiedKey > b.modifiedKey; });
        if (sort == ProjectSort::Name)
            std::stable_sort(out.begin(), out.end(), [](const auto& a, const auto& b) { return a.name < b.name; });
        return out; // pj::list: newest first
    }
    const std::string& currentName() const override { return doc_.name(); }
    bool dirty() const override { return doc_.bus().dirty(); }
    bool hasFile() const override { return ! doc_.bundle().empty(); }
    bool exists(std::string_view name) override
    {
        std::error_code ec;
        return fs::exists(pj::bundleFor(doc_.projectsDir(), name), ec);
    }
    bool existsAt(SaveTarget target, std::string_view name) override
    {
        if (target != SaveTarget::SaveTo)
            return exists(name);
        const auto usb = usbTarget();
        std::error_code ec;
        return usb && fs::exists(pj::bundleFor(usb->folder, name), ec);
    }
    std::vector<std::string> usbTargets(std::string& why) override
    {
        const auto targets = usbVolumes();
        std::vector<std::string> out;
        for (const auto& t : targets)
            out.push_back(t.badge);
        if (out.empty())
            why = projectsOnUsb() ? "Projects are already saved on this USB stick. Insert another stick to save a copy."
                                  : "No USB stick: insert one to save to it";
        if (usbChoice_ >= static_cast<int>(out.size()))
            usbChoice_ = 0;
        return out;
    }
    void chooseUsbTarget(int index) override { usbChoice_ = std::max(0, index); }
    std::string validateName(std::string_view utf8) const override
    {
        const auto why = pj::validateName(utf8);
        return why ? std::string(*why) : std::string();
    }

    void create(const std::string& name, std::function<void(bool, std::string)> done) override
    {
        if (auto why = validateName(name); ! why.empty())
            return done(false, why);
        if (exists(name))
            return done(false, "A project named " + name + " already exists");
        if (auto why = blocked(); ! why.empty())
            return done(false, why);
        const auto r = doc_.create(pj::bundleFor(doc_.projectsDir(), name));
        ++revision_;
        done(r.ok(), r ? std::string() : r.error().message);
    }

    void open(const ProjectEntry& entry, std::function<void(float)> progress,
              std::function<void(bool, std::string, std::vector<std::string>)> done) override
    {
        if (auto why = blocked(); ! why.empty())
            return done(false, why, {});
        const fs::path path = entry.path.empty() ? pj::bundleFor(doc_.projectsDir(), entry.name) : fs::path(entry.path);
        std::error_code ec;
        if (! fs::is_directory(path, ec))
            return done(false, "Project not found: " + entry.name, {});
        if (progress)
            progress(0.0f);
        const auto r = doc_.open(path);
        if (progress)
            progress(1.0f);
        ++revision_;
        if (! r)
            return done(false, r.error().message, {});
        done(true, {}, missingSamples());
    }

    // In the background (Document::saveInBackground): the SAVING popup stays up and the UI keeps running until the
    // bundle is written; `done` runs from a later frame.
    void save(SaveTarget target, const std::string& name, std::function<void(float)> progress,
              std::function<void(bool, std::string)> done) override
    {
        fs::path bundle; // empty: the current file
        if (target != SaveTarget::Save || ! hasFile())
        {
            if (auto why = validateName(name); ! why.empty())
                return done(false, why);
            fs::path folder = doc_.projectsDir();
            if (target == SaveTarget::SaveTo) // SAVE TO USB (PRJ-060): the bundle on the stick becomes the open file
            {
                const auto usb = usbTarget();
                if (! usb)
                {
                    std::string why;
                    (void) usbTargets(why);
                    return done(false, why);
                }
                if (usb->readOnly)
                    return done(false, "The USB stick is read-only");
                folder = usb->folder;
            }
            bundle = pj::bundleFor(folder, name); // an existing one: the screen asked to replace
        }
        if (progress)
            progress(0.0f);
        doc_.saveInBackground(bundle,
                              [this, progress = std::move(progress), done = std::move(done)](base::Result<void> r)
                              {
                                  if (progress)
                                      progress(1.0f);
                                  ++revision_;
                                  done(r.ok(), r ? std::string() : r.error().message);
                              });
    }

    bool remove(const ProjectEntry& entry, std::string& error) override
    {
        const fs::path path = pathOf(entry);
        if (! doc_.bundle().empty() && path == doc_.bundle())
            return fail(error, "The open project cannot be deleted");
        const auto r = pj::remove(path, doc_.systemDir() / "trash");
        ++revision_;
        return r ? true : fail(error, r.error().message);
    }
    bool rename(const ProjectEntry& entry, const std::string& name, std::string& error) override
    {
        const fs::path path = pathOf(entry);
        const auto r = pj::rename(path, name);
        if (! r)
            return fail(error, r.error().message);
        if (! doc_.bundle().empty() && path == doc_.bundle())
            doc_.moved(r.value());
        ++revision_;
        return true;
    }
    bool duplicate(const ProjectEntry& entry, std::string& error) override
    {
        const auto r = pj::duplicate(pathOf(entry));
        ++revision_;
        return r ? true : fail(error, r.error().message);
    }
    std::uint32_t revision() const override { return revision_; }

private:
    // SAVE TO USB's places: <stick>/freesp16-projects on each removable volume (beside the boot menu's freesp16-data;
    // not PIONEER DJ SAMPLER/Projects, where the stock firmware keeps its .prj files). A volume the projects folder is
    // on is left out (the boot menu's stick: SAVE already writes there), and a volume mounted twice counts once.
    struct UsbProjects
    {
        fs::path folder;
        std::string badge;
        bool readOnly = false;
    };
    static std::optional<std::uint64_t> deviceOf(const fs::path& p)
    {
        auto id = base::os::volumeId(p.string());
        return id ? std::optional<std::uint64_t>(id.value()) : std::nullopt;
    }
    std::vector<hal::Volume> removableVolumes() const
    {
        std::vector<hal::Volume> out;
        if (context_.platform == nullptr)
            return out;
        for (auto& v : context_.platform->storage().volumes())
            if (v.removable && ! v.mountPoint.empty())
                out.push_back(std::move(v));
        return out;
    }
    bool projectsOnUsb() const
    {
        const auto projects = deviceOf(doc_.projectsDir().parent_path());
        for (const auto& v : removableVolumes())
            if (projects && deviceOf(v.mountPoint) == projects)
                return true;
        return false;
    }
    std::vector<UsbProjects> usbVolumes() const
    {
        std::vector<UsbProjects> out;
        std::vector<std::uint64_t> seen;
        if (const auto projects = deviceOf(doc_.projectsDir().parent_path()))
            seen.push_back(*projects);
        for (const auto& v : removableVolumes())
        {
            if (const auto dev = deviceOf(v.mountPoint))
            {
                if (std::find(seen.begin(), seen.end(), *dev) != seen.end())
                    continue;
                seen.push_back(*dev);
            }
            out.push_back({fs::path(v.mountPoint) / kUsbProjectsFolder, v.label.empty() ? "USB" : v.label, v.readOnly});
        }
        return out;
    }
    std::optional<UsbProjects> usbTarget() const // the one chosen (chooseUsbTarget), else the first
    {
        const auto all = usbVolumes();
        if (all.empty())
            return std::nullopt;
        return all[static_cast<std::size_t>(usbChoice_) < all.size() ? static_cast<std::size_t>(usbChoice_) : 0];
    }
    // The bundles SAVE TO USB wrote, with their volume's badge.
    std::vector<ProjectEntry> onUsb(std::int64_t now) const
    {
        std::vector<ProjectEntry> out;
        for (const auto& usb : usbVolumes())
            for (auto& info : pj::list(usb.folder))
            {
                ProjectEntry e;
                e.name = info.name;
                e.modified = pj::modifiedText(info.modifiedSeconds, now);
                e.modifiedKey = info.modifiedSeconds;
                e.scenes = info.scenesWithContent;
                e.path = info.path.string();
                e.external = true;
                e.location = usb.badge;
                out.push_back(std::move(e));
            }
        return out;
    }

    fs::path pathOf(const ProjectEntry& e) const
    {
        return e.path.empty() ? pj::bundleFor(doc_.projectsDir(), e.name) : fs::path(e.path);
    }
    static bool fail(std::string& error, std::string why)
    {
        error = std::move(why);
        return false;
    }
    // PRJ-040/041: the pool entries whose file is not where the project says (their tracks stay silent).
    std::vector<std::string> missingSamples() const
    {
        services::library::SampleRoots roots;
        if (samples_ != nullptr)
            roots = samples_->tracks().roots();
        roots.bundle = doc_.bundle();
        std::vector<std::string> missing;
        for (const auto& ref : doc_.bus().project().samples)
        {
            const auto file = services::library::resolveSamplePath(ref.path, roots);
            std::error_code ec;
            if (! file || ! fs::is_regular_file(*file, ec))
                missing.push_back(ref.name.empty() ? ref.path : ref.name);
        }
        return missing;
    }

    // Why the open project may not be replaced now ("" = it may; AppContext::projectChangeBlocked).
    std::string blocked() const
    {
        return context_.projectChangeBlocked ? context_.projectChangeBlocked() : std::string();
    }
    Document& doc_;
    SampleHost* samples_;
    AppContext& context_;
    std::uint32_t revision_ = 1;
    int usbChoice_ = 0; // SAVE TO USB: which of usbVolumes()
};

struct ProjectState
{
    std::unique_ptr<DocumentProjects> source;
    gui::screens::ProjectView view;
};
} // namespace

void registerProjectViews(UiRouter& router, AppContext& context)
{
    if (context.document == nullptr)
        return;
    auto state = std::make_shared<ProjectState>();
    state->source = std::make_unique<DocumentProjects>(*context.document, context.samples, context);
    state->view.source = state->source.get();
    router.addView("project", [state] { return static_cast<const void*>(&state->view); });
}
} // namespace app::frame
