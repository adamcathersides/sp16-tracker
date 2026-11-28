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
} // namespace app
