#include "domain/PluginState.h"

#include "base/Limits.h"
#include "edit/Command.h"
#include "edit/CommandBus.h"
#include "model/Project.h"

#include <memory>

namespace domain::plugins
{
namespace
{
class RecordState final : public edit::Command
{
public:
    RecordState(int scene, int track, std::string id)
        : Command(edit::CommandKind::Other), scene_(scene), track_(track), id_(std::move(id))
    {
    }
    std::string_view label() const override { return "PLUG-IN STATE"; }
    void apply(model::Project& p) override
    {
        p.scenes[static_cast<std::size_t>(scene_)].tracks[static_cast<std::size_t>(track_)].plugin.state = id_;
    }
    std::unique_ptr<edit::Command> inverse(const model::Project&) const override { return nullptr; } // no undo step
    void collectChanges(edit::ChangeSet& c) const override
    {
        c.add(edit::StructuralChange {edit::Structure::Track,
                                      base::Scope::ofTrack(base::SceneIndex {scene_}, base::TrackIndex {track_}),
                                      {}});
    }
    std::size_t sizeBytes() const override { return sizeof(*this) + id_.capacity(); }

private:
    int scene_, track_;
    std::string id_;
};
} // namespace

bool recordPluginState(edit::CommandBus& bus, int scene, int track, const std::string& stateId)
{
    if (scene < 0 || scene >= base::kScenes || track < 0 || track >= base::kTracks)
        return false;
    if (bus.project().scenes[static_cast<std::size_t>(scene)].tracks[static_cast<std::size_t>(track)].plugin.state ==
        stateId)
        return false;
    bus.execute(std::make_unique<RecordState>(scene, track, stateId));
    bus.markModified({}); // dirty without an undo step (the chunk itself came with the change)
    return true;
}
} // namespace domain::plugins
