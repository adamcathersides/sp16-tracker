#include "domain/EngineSync.h"

#include "engine/bridge/EngineBridge.h"
#include "engine/scene/SceneImage.h"
#include "model/Project.h"
#include "params/Params.h"

#include <array>
#include <memory>

namespace domain
{
namespace
{
using edit::Structure;
using engine::bridge::InstallKind;

} // namespace

EngineSync::EngineSync(engine::bridge::EngineBridge& bridge, const engine::fxbank::FxSlotBank& fx) noexcept
    : bridge_(bridge), fx_(fx)
{
}

void EngineSync::sendParam(const model::Project& project, const edit::ParamChange& c)
{
    const auto& spec = params::spec(c.id);
    if (spec.has(params::kLockOnly))
        return; // a value that exists only as a step lock: the pattern carries it
    const auto v = params::get(project, c.id, c.scope);
    if (! v)
        return; // a scope that does not fit the parameter
    if (bridge_.setParam(c.id, c.scope, static_cast<float>(*v)))
        ++stats_.params;
    else
        ++stats_.failed;
}

void EngineSync::sendAllParams(const model::Project& project)
{
    for (const auto& spec : params::catalogue())
    {
        if (spec.has(params::kLockOnly))
            continue;
        switch (spec.scope)
        {
        case params::ParamScope::Project:
            sendParam(project, {spec.id, core::Scope::project()});
            break;
        case params::ParamScope::Scene:
            for (int s = 0; s < core::kScenes; ++s)
                sendParam(project, {spec.id, core::Scope::ofScene(core::SceneIndex {s})});
            break;
        case params::ParamScope::Track:
            break; // the SceneImages carry the tracks' values
        }
    }
}

void EngineSync::installScene(const model::Project& project, int scene)
{
    auto image = engine::scene::buildSceneImage(project, scene, fx_, quirkMask_);
    if (! image)
        return;
    bridge_.prefetchFxScene(image->fx); // D7: the instances the scene's slots need, ahead of the image
    if (bridge_.install(InstallKind::Scene, scene, 0, std::move(image)))
        ++stats_.scenes;
    else
        ++stats_.failed;
}

void EngineSync::installProject(const model::Project& project)
{
    sendAllParams(project);
    for (int s = 0; s < core::kScenes; ++s)
    {
        installScene(project, s);
    }
    if (sampleHook_)
        for (int s = 0; s < core::kScenes; ++s)
            for (int t = 0; t < core::kTracks; ++t)
            {
                sampleHook_(project, s, t);
                ++stats_.samples;
            }
}

void EngineSync::apply(const edit::ChangeSet& changes, const model::Project& project)
{
    for (const auto& c : changes.structural())
        if (c.kind == Structure::Project)
        {
            installProject(project); // covers everything else in the set
            return;
        }
    for (const auto& c : changes.params())
        sendParam(project, c);
    // Structural changes: each scene image once per set, however many changes name it.
    std::uint16_t scenes = 0, samplesAll = 0;
    std::array<std::uint16_t, core::kScenes> sampleTracks {};
    static_assert(core::kTracks <= 8 * sizeof(std::uint16_t) && core::kScenes <= 8 * sizeof(std::uint16_t));
    for (const auto& c : changes.structural())
    {
        const int s = c.scope.scene.valid() ? c.scope.scene.value() : -1;
        const auto sceneBit = static_cast<std::uint16_t>(s >= 0 ? 1u << s : 0u);
        switch (c.kind)
        {
        case Structure::Project:
            break;
        case Structure::Scene:
            if (s >= 0)
            {
                scenes |= sceneBit;
                samplesAll |= sceneBit;
            }
            break;
        case Structure::Track:
            scenes |= sceneBit;
            if (s >= 0 && c.scope.track.valid())
                sampleTracks[static_cast<std::size_t>(s)] |= static_cast<std::uint16_t>(1u << c.scope.track.value());
            break;
        case Structure::Effect:
        case Structure::LfoTarget:
            scenes |= sceneBit;
            break;
        case Structure::Pattern:
            scenes |= sceneBit; // length and masks live in the image
            break;
        case Structure::Cells:
        case Structure::Locks:
        case Structure::Motion:
        case Structure::Arrangement:
            break; // the old step sequencer's data: nothing in the engine plays it
        case Structure::Sample:
            if (s < 0)
                samplesAll = static_cast<std::uint16_t>((1u << core::kScenes) - 1); // the pool: every track that uses a sample
            else if (c.scope.track.valid())
                sampleTracks[static_cast<std::size_t>(s)] |= static_cast<std::uint16_t>(1u << c.scope.track.value());
            else
                samplesAll |= sceneBit;
            break;
        case Structure::Name:
        case Structure::Ribbon:
        case Structure::MidiSettings:
        case Structure::MidiLearn:
            break;
        }
    }
    for (int s = 0; s < core::kScenes; ++s)
    {
        if (scenes & (1u << s))
            installScene(project, s);
        if (! sampleHook_)
            continue;
        for (int t = 0; t < core::kTracks; ++t)
            if ((samplesAll & (1u << s)) || (sampleTracks[static_cast<std::size_t>(s)] & (1u << t)))
            {
                sampleHook_(project, s, t);
                ++stats_.samples;
            }
    }
}
} // namespace domain
