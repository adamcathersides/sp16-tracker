#include "edit/Commands.h"

#include <algorithm>

namespace edit
{
namespace
{
std::size_t index(int v) noexcept { return static_cast<std::size_t>(v); }

} // namespace

// ---- SetParam
std::unique_ptr<SetParam> SetParam::raw(params::ParamId id, core::Scope scope, double modelValue, Coalesce coalesce)
{
    auto cmd = std::make_unique<SetParam>(id, scope, modelValue, coalesce);
    cmd->raw_ = true;
    return cmd;
}

void SetParam::apply(model::Project& project)
{
    if (raw_)
        params::setRaw(project, id_, scope_, value_);
    else
        params::set(project, id_, scope_, value_);
}

std::unique_ptr<Command> SetParam::inverse(const model::Project& before) const
{
    const auto old = params::getRaw(before, id_, scope_);
    if (! old)
        return nullptr; // the scope does not fit: apply() changes nothing
    return raw(id_, scope_, *old, coalesce_);
}

bool SetParam::absorbs(const Command& newer) const
{
    if (newer.kind() != CommandKind::SetParam || coalesce_ == Coalesce::No)
        return false;
    const auto& o = static_cast<const SetParam&>(newer);
    return o.coalesce_ == Coalesce::Yes && o.id_ == id_ && o.scope_ == scope_;
}

// ---- exchange slots
ExchangeSlot<model::Scene> sceneSlot(core::SceneIndex scene) noexcept
{
    return {[](model::Project& p, const StructuralChange& w) noexcept -> model::Scene&
            { return p.scenes[index(w.scope.scene.value())]; },
            {Structure::Scene, core::Scope::ofScene(scene), {}}};
}

ExchangeSlot<model::Track> trackSlot(core::SceneIndex scene, core::TrackIndex track) noexcept
{
    return {[](model::Project& p, const StructuralChange& w) noexcept -> model::Track&
            { return p.scenes[index(w.scope.scene.value())].tracks[index(w.scope.track.value())]; },
            {Structure::Track, core::Scope::ofTrack(scene, track), {}}};
}

ExchangeSlot<model::Pattern> patternSlot(core::SceneIndex scene, core::PatternIndex pattern) noexcept
{
    return {[](model::Project& p, const StructuralChange& w) noexcept -> model::Pattern&
            { return p.scenes[index(w.scope.scene.value())].patterns[index(w.pattern.value())]; },
            {Structure::Pattern, core::Scope::ofScene(scene), pattern}};
}

// ---- CommandGroup
void CommandGroup::add(std::unique_ptr<Command> child)
{
    if (child)
        children_.push_back(std::move(child));
}

bool CommandGroup::addOrMerge(std::unique_ptr<Command> child)
{
    if (! child)
        return false;
    if (! children_.empty() && children_.back()->absorbs(*child))
        return true;
    children_.push_back(std::move(child));
    return false;
}

void CommandGroup::reverse() noexcept { std::reverse(children_.begin(), children_.end()); }

void CommandGroup::apply(model::Project& project)
{
    for (auto& child : children_)
        child->apply(project);
}

std::unique_ptr<Command> CommandGroup::inverse(const model::Project& before) const
{
    auto inv = std::make_unique<CommandGroup>(label_);
    inv->children_.reserve(children_.size());
    for (auto it = children_.rbegin(); it != children_.rend(); ++it)
        inv->add((*it)->inverse(before));
    if (inv->empty())
        return nullptr;
    return inv;
}

void CommandGroup::collectChanges(ChangeSet& changes) const
{
    for (const auto& child : children_)
        child->collectChanges(changes);
}

std::size_t CommandGroup::sizeBytes() const
{
    std::size_t bytes = sizeof(*this) + heapBytes(label_) + children_.capacity() * sizeof(children_[0]);
    for (const auto& child : children_)
        bytes += child->sizeBytes();
    return bytes;
}

std::unique_ptr<CommandGroup> CommandGroup::applyWithInverse(model::Project& project)
{
    std::vector<std::unique_ptr<Command>> inverses;
    inverses.reserve(children_.size());
    for (auto& child : children_)
        if (auto inv = applyAndInvert(*child, project))
            inverses.push_back(std::move(inv));
    if (inverses.empty())
        return nullptr;
    auto group = std::make_unique<CommandGroup>(label_);
    group->children_.reserve(inverses.size());
    for (auto it = inverses.rbegin(); it != inverses.rend(); ++it)
        group->children_.push_back(std::move(*it));
    return group;
}

void collectExchanged(const Command& cmd, ChangeSet& out)
{
    if (cmd.kind() == CommandKind::Group)
    {
        for (const auto& child : static_cast<const CommandGroup&>(cmd).children())
            collectExchanged(*child, out);
        return;
    }
    if (cmd.kind() == CommandKind::Exchange)
        cmd.collectChanges(out); // an Exchange's change is its slot
}

std::unique_ptr<Command> applyAndInvert(Command& cmd, model::Project& project)
{
    if (cmd.kind() == CommandKind::Group)
        return static_cast<CommandGroup&>(cmd).applyWithInverse(project);
    auto inv = cmd.inverse(project);
    cmd.apply(project);
    return inv;
}
} // namespace edit
