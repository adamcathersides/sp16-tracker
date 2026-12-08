#include "app/ModelParamSource.h"

#include "domain/TrackerEdits.h"
#include "edit/CommandBus.h"
#include "edit/Commands.h"
#include "gui/core/Columns.h"
#include "model/Project.h"
#include "params/Params.h"

#include <memory>

namespace app
{
namespace
{
core::Scope scopeOf(const params::ParamSpec& p, std::uint16_t gui) noexcept
{
    const core::SceneIndex scene {(gui >> 4) & (core::kScenes - 1)};
    switch (p.scope)
    {
    case params::ParamScope::Project:
        return core::Scope::project();
    case params::ParamScope::Scene:
        return core::Scope::ofScene(scene);
    case params::ParamScope::Track:
        break;
    }
    return core::Scope::ofTrack(scene, core::TrackIndex {gui & (core::kTracks - 1)});
}
} // namespace

const gui::ColumnSpec* ModelParamSource::spec(std::string_view key) const
{
    if (const auto* c = gui::columns::find(key))
        return c;
    return fallback_ != nullptr ? fallback_->spec(key) : nullptr;
}

float ModelParamSource::get(std::string_view key, std::uint16_t scope) const
{
    const auto* p = params::find(key);
    if (p == nullptr)
        return fallback_ != nullptr ? fallback_->get(key, scope) : 0.0f;
    if (p->scope == params::ParamScope::Track && domain::isSoundParam(p->id) && instrument() != kTrackSound)
    {
        const auto v = domain::instrumentParam(bus_.project(), instrument(), p->id);
        return static_cast<float>(v ? *v : p->defaultValue);
    }
    if (p->scope == params::ParamScope::Track && domain::isLfoParam(p->id) && menuInstrument() >= 0)
    {
        const auto v = domain::instrumentParam(bus_.project(), menuInstrument(), p->id);
        return static_cast<float>(v ? *v : p->defaultValue);
    }
    const auto v = params::get(bus_.project(), p->id, scopeOf(*p, scope));
    return static_cast<float>(v ? *v : p->defaultValue);
}

void ModelParamSource::set(std::string_view key, std::uint16_t scope, float value)
{
    const auto* p = params::find(key);
    if (p == nullptr)
    {
        if (fallback_ != nullptr)
            fallback_->set(key, scope, value);
        return;
    }
    if (p->scope == params::ParamScope::Track && domain::isSoundParam(p->id) && instrument() != kTrackSound)
    {
        domain::setInstrumentParam(bus_, instrument(), p->id, p->clamp(static_cast<double>(value)));
        return;
    }
    if (p->scope == params::ParamScope::Track && domain::isLfoParam(p->id) && menuInstrument() >= 0)
    {
        domain::setInstrumentParam(bus_, menuInstrument(), p->id, p->clamp(static_cast<double>(value)));
        return;
    }
    const auto s = scopeOf(*p, scope);
    const auto now = params::get(bus_.project(), p->id, s);
    const double v = p->clamp(static_cast<double>(value));
    if (now && *now == v)
        return; // no command for no change (an encoder at its end stop)
    bus_.execute(std::make_unique<edit::SetParam>(p->id, s, v));
}

bool ModelParamSource::lockOf(std::string_view key, std::uint16_t scope, int step, float& value) const
{
    const auto* p = params::find(key);
    if (p == nullptr)
        return fallback_ != nullptr && fallback_->lockOf(key, scope, step, value);
    if (! p->lockSlot || pattern_ == nullptr || step < 1 || step > core::kStepsPerPattern)
        return false;
    const auto s = scopeOf(*p, scope);
    if (! s.isTrack())
        return false;
    const auto& pat = bus_.project()
                          .scenes[static_cast<std::size_t>(s.scene.value())]
                          .patterns[static_cast<std::size_t>(*pattern_ & (core::kPatterns - 1))];
    const auto* l = pat.lock(step - 1, s.track.value(), *p->lockSlot);
    if (l == nullptr)
        return false;
    value = static_cast<float>(l->value);
    return true;
}

void ModelParamSource::setLock(std::string_view key, std::uint16_t scope, int step, float value)
{
    const auto* p = params::find(key);
    if (p == nullptr)
    {
        if (fallback_ != nullptr)
            fallback_->setLock(key, scope, step, value);
        return;
    }
    if (! p->lockSlot || pattern_ == nullptr || step < 1 || step > core::kStepsPerPattern)
        return;
    const auto s = scopeOf(*p, scope);
    if (! s.isTrack())
        return;
    edit::StepAt at {s.scene, core::PatternIndex {*pattern_ & (core::kPatterns - 1)}, s.track, step - 1};
    edit::SetStepLock::Lock lock;
    lock.value = p->clamp(static_cast<double>(value));
    bus_.execute(std::make_unique<edit::SetStepLock>(at, *p->lockSlot, lock));
}
} // namespace app
