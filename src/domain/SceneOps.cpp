#include "domain/SceneOps.h"

#include "edit/ChangeSet.h"
#include "edit/Commands.h"

#include <optional>
#include <utility>

namespace domain::scenes
{
namespace
{
using model::Project;
using model::Scene;
using model::Track;

std::size_t at(int i) noexcept { return static_cast<std::size_t>(i); }
bool sceneOk(int s) noexcept { return s >= 0 && s < core::kScenes; }
bool patternOk(int p) noexcept { return p >= 0 && p < core::kPatterns; }
bool trackOk(int t) noexcept { return t >= 0 && t < core::kTracks; }
core::SceneIndex sceneIx(int s) noexcept { return core::SceneIndex {s}; }

class SetTrackName final : public edit::Command
{
public:
    SetTrackName(int scene, int track, std::string name)
        : Command(edit::CommandKind::Other), scene_(scene), track_(track), name_(std::move(name))
    {
    }
    std::string_view label() const override { return "TRACK NAME"; }
    void apply(Project& p) override { p.scenes[at(scene_)].tracks[at(track_)].name = name_; }
    std::unique_ptr<edit::Command> inverse(const Project& before) const override
    {
        return std::make_unique<SetTrackName>(scene_, track_, before.scenes[at(scene_)].tracks[at(track_)].name);
    }
    void collectChanges(edit::ChangeSet& c) const override
    {
        c.add(edit::StructuralChange {edit::Structure::Name,
                                      core::Scope::ofTrack(sceneIx(scene_), core::TrackIndex {track_}), {}});
    }
    std::size_t sizeBytes() const override { return sizeof(*this) + name_.capacity(); }

private:
    int scene_, track_;
    std::string name_;
};

class SetXfadeGroup final : public edit::Command
{
public:
    SetXfadeGroup(int scene, int pattern, int track, bool b)
        : Command(edit::CommandKind::Other), scene_(scene), pattern_(pattern), track_(track), b_(b)
    {
    }
    std::string_view label() const override { return "XFADER GROUP"; }
    void apply(Project& p) override { p.scenes[at(scene_)].patterns[at(pattern_)].xfadeB[at(track_)] = b_; }
    std::unique_ptr<edit::Command> inverse(const Project&) const override
    {
        return std::make_unique<SetXfadeGroup>(scene_, pattern_, track_, ! b_);
    }
    void collectChanges(edit::ChangeSet& c) const override // the pattern's masks live in the scene image
    {
        c.add(edit::StructuralChange {edit::Structure::Pattern, core::Scope::ofScene(sceneIx(scene_)),
                                      core::PatternIndex {pattern_}});
    }
    std::size_t sizeBytes() const override { return sizeof(*this); }

private:
    int scene_, pattern_, track_;
    bool b_;
};

// Selecting a pattern of a scene with a SCENE BPM sets the tempo to it (manual addendum 1.6, 2.3 SCENE BPM).
class SetCurrent final : public edit::Command
{
public:
    SetCurrent(int scene, int pattern, std::optional<double> tempo) noexcept
        : Command(edit::CommandKind::Other), scene_(scene), pattern_(pattern), tempo_(tempo)
    {
    }
    std::string_view label() const override { return "SELECT"; }
    void apply(Project& p) override
    {
        p.settings.currentScene = scene_;
        p.settings.currentPattern = pattern_;
        p.settings.tempo = tempo_.value_or(p.settings.tempo);
    }
    std::unique_ptr<edit::Command> inverse(const Project&) const override { return nullptr; }
    void collectChanges(edit::ChangeSet& c) const override
    {
        if (tempo_)
            c.add(edit::ParamChange {params::ParamId::ProjectTempo, core::Scope::project()});
    }
    std::size_t sizeBytes() const override { return sizeof(*this); }

private:
    int scene_, pattern_;
    std::optional<double> tempo_;
};
} // namespace

Scene defaultScene(int scene)
{
    Scene s;
    s.colour = scene % model::kPaletteColours;
    for (int t = 0; t < core::kTracks; ++t)
        s.tracks[at(t)].colour = t % model::kPaletteColours;
    return s;
}

Track defaultTrack(int track)
{
    Track t;
    t.colour = track % model::kPaletteColours;
    return t;
}

std::string normalizeTrackName(std::string_view s)
{
    while (! s.empty() && s.front() == ' ')
        s.remove_prefix(1);
    while (! s.empty() && s.back() == ' ')
        s.remove_suffix(1);
    std::size_t end = 0;
    int chars = 0;
    while (end < s.size() && chars < kMaxTrackName) // whole code points: a lead byte and its continuation bytes
    {
        ++end;
        while (end < s.size() && (static_cast<unsigned char>(s[end]) & 0xC0u) == 0x80u) // lint-ok: UTF-8 bits
            ++end;
        ++chars;
    }
    s = s.substr(0, end);
    while (! s.empty() && s.back() == ' ') // the cut may end on a space
        s.remove_suffix(1);
    return std::string(s);
}

std::unique_ptr<edit::Command> renameTrack(const Project& p, int scene, int track, std::string_view name)
{
    if (! sceneOk(scene) || ! trackOk(track))
        return nullptr;
    auto n = normalizeTrackName(name);
    if (p.scenes[at(scene)].tracks[at(track)].name == n)
        return nullptr;
    return std::make_unique<SetTrackName>(scene, track, std::move(n));
}

std::unique_ptr<edit::Command> setXfadeGroup(const Project& p, int scene, int pattern, int track, bool groupB)
{
    if (! sceneOk(scene) || ! patternOk(pattern) || ! trackOk(track))
        return nullptr;
    if (p.scenes[at(scene)].patterns[at(pattern)].xfadeB[at(track)] == groupB)
        return nullptr;
    return std::make_unique<SetXfadeGroup>(scene, pattern, track, groupB);
}

std::unique_ptr<edit::Command> setCurrent(const Project& p, int scene, int pattern)
{
    if (! sceneOk(scene) || ! patternOk(pattern) ||
        (p.settings.currentScene == scene && p.settings.currentPattern == pattern))
        return nullptr;
    return std::make_unique<SetCurrent>(scene, pattern, p.scenes[at(scene)].bpm);
}
} // namespace domain::scenes
