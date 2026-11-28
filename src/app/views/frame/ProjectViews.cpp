// PROJECT / OPEN / DELETE (PRJ-001…061): the screens' ProjectSource over app::Document (the open document: open,
// save, save as, create) and domain::projects (the projects folder: list, rename, duplicate, delete into the trash).
// Every job finishes at once (the bundles open and save synchronously on the message thread); the screens handle
// completions that run inside the call. Without a document (tests, a tool) the "project" view is not registered and
// the screens show their unavailable state.
#include "app/Document.h"
#include "app/SampleHost.h"
#include "app/UiRouter.h"
#include "app/views/frame/FrameParts.h"
#include "domain/Packages.h"
#include "domain/Projects.h"
#include "gui/screens/project/ProjectSource.h"
#include "model/Project.h"
#include "services/library/Locations.h"

#include <algorithm>
#include <chrono>
#include <memory>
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

std::int64_t nowSeconds()
{
    return std::chrono::duration_cast<std::chrono::seconds>(std::chrono::system_clock::now().time_since_epoch()).count();
}

class DocumentProjects final : public gui::screens::ProjectSource
{
public:
    DocumentProjects(Document& doc, SampleHost* samples) : doc_(doc), samples_(samples) {}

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
        const auto r = doc_.create(pj::bundleFor(doc_.projectsDir(), name));
        ++revision_;
        done(r.ok(), r ? std::string() : r.error().message);
    }

    void open(const ProjectEntry& entry, std::function<void(float)> progress,
              std::function<void(bool, std::string, std::vector<std::string>)> done) override
    {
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

    void save(SaveTarget target, const std::string& name, std::function<void(float)> progress,
              std::function<void(bool, std::string)> done) override
    {
        if (target == SaveTarget::SaveTo)
            return done(false, "No external location is available");
        base::Result<void> r;
        if (target == SaveTarget::Save && hasFile())
            r = doc_.save();
        else
        {
            if (auto why = validateName(name); ! why.empty())
                return done(false, why);
            if (progress)
                progress(0.0f);
            r = doc_.saveAs(pj::bundleFor(doc_.projectsDir(), name)); // an existing one: the screen asked to replace
        }
        if (progress)
            progress(1.0f);
        ++revision_;
        done(r.ok(), r ? std::string() : r.error().message);
    }

    void savePackage(const std::string& name, std::function<void(bool, std::string)> done) override
    {
        services::library::SampleRoots roots;
        if (samples_ != nullptr)
            roots = samples_->tracks().roots();
        roots.bundle = doc_.bundle();
        const auto r = domain::packages::savePackage(
            doc_.bus().project(), name, doc_.projectsDir(),
            [&roots](const model::SampleRef& ref) { return services::library::resolveSamplePath(ref.path, roots); });
        if (! r)
            return done(false, r.error().message);
        std::string text = "Saved " + r.value().file.filename().string();
        if (r.value().missing > 0)
            text += " (" + std::to_string(r.value().missing) + " missing sample" + (r.value().missing > 1 ? "s" : "") +
                    " left out)";
        done(true, text);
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

    Document& doc_;
    SampleHost* samples_;
    std::uint32_t revision_ = 1;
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
    state->source = std::make_unique<DocumentProjects>(*context.document, context.samples);
    state->view.source = state->source.get();
    router.addView("project", [state] { return static_cast<const void*>(&state->view); });
}
} // namespace app::frame
