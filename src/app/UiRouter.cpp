#include "app/UiRouter.h"

#include "gui/core/UiState.h"

#include <algorithm>

namespace app
{
const gui::UiState* AppContext::state() const
{
    return host != nullptr ? &host->state() : nullptr;
}

void UiRouter::addCommand(std::string_view idOrPrefix, Command c)
{
    if (! idOrPrefix.empty() && idOrPrefix.back() == '.')
    {
        prefixes_.emplace_back(std::string(idOrPrefix), std::move(c));
        std::stable_sort(prefixes_.begin(), prefixes_.end(),
                         [](const auto& a, const auto& b) { return a.first.size() > b.first.size(); });
    }
    else
        exact_[std::string(idOrPrefix)] = std::move(c);
}

void UiRouter::addView(std::string_view name, View v)
{
    views_[std::string(name)] = std::move(v);
}

bool UiRouter::command(const gui::UiCommand& c) const
{
    if (const auto it = exact_.find(c.id); it != exact_.end())
        return it->second(c);
    for (const auto& [prefix, fn] : prefixes_)
        if (c.id.substr(0, prefix.size()) == prefix)
            return fn(c);
    return false;
}

bool UiRouter::hasCommand(std::string_view id) const
{
    if (exact_.contains(id))
        return true;
    return std::any_of(prefixes_.begin(), prefixes_.end(),
                       [&](const auto& p) { return id.substr(0, p.first.size()) == p.first; });
}

const void* UiRouter::view(std::string_view name) const
{
    const auto it = views_.find(name);
    return it != views_.end() && it->second ? it->second() : nullptr;
}

void UiRouter::frame(double nowMs) const
{
    for (const auto& f : frames_)
        f(nowMs);
}

gui::ParamSource* UiRouter::Layers::owner(std::string_view key) const
{
    for (auto* l : layers)
        if (l->spec(key) != nullptr)
            return l;
    return fallback;
}

const gui::ColumnSpec* UiRouter::Layers::spec(std::string_view key) const
{
    auto* o = owner(key);
    return o != nullptr ? o->spec(key) : nullptr;
}

float UiRouter::Layers::get(std::string_view key, std::uint16_t scope) const
{
    auto* o = owner(key);
    return o != nullptr ? o->get(key, scope) : 0.0f;
}

void UiRouter::Layers::set(std::string_view key, std::uint16_t scope, float value)
{
    if (auto* o = owner(key))
        o->set(key, scope, value);
}

bool UiRouter::Layers::lockOf(std::string_view key, std::uint16_t scope, int step, float& value) const
{
    auto* o = owner(key);
    return o != nullptr && o->lockOf(key, scope, step, value);
}

void UiRouter::Layers::setLock(std::string_view key, std::uint16_t scope, int step, float value)
{
    if (auto* o = owner(key))
        o->setLock(key, scope, step, value);
}

bool UiRouter::Layers::columnDisabled(std::string_view key, std::uint16_t scope) const
{
    auto* o = owner(key);
    return o != nullptr && o->columnDisabled(key, scope);
}
} // namespace app
