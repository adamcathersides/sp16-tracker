// The ANALOG FILTER SLOT's values (v1 core/params/catalogue/afs.cpp; AFS-001…012): the v2 parameter catalogue has no
// afs.* rows yet, so the GUI declares the columns it shows here (labels, ranges, v1's display formats). The app's
// ParamSource serves these keys (project scope, scope 0) from the analog-filter settings; ParamSource::spec of an
// afs.* key should return afsColumn(key). Defaults are v1's.
#pragma once

#include "gui/core/ColumnSpec.h"
#include "gui/core/ScreenHost.h"

#include <span>
#include <string_view>

namespace gui::screens
{
struct AfsParam
{
    std::string_view key;
    ColumnSpec column;
    float defaultValue;
    std::span<const std::string_view> labels; // enum / bool rows
};
std::span<const AfsParam> afsParams() noexcept;
const AfsParam* afsParam(std::string_view key) noexcept;
inline const ColumnSpec* afsColumn(std::string_view key) noexcept
{
    const auto* p = afsParam(key);
    return p != nullptr ? &p->column : nullptr;
}
// An afs.* value (project scope 0); the default when the host does not serve the key.
inline float afsValue(ScreenHost* host, std::string_view key) noexcept
{
    if (host != nullptr && host->values().spec(key) != nullptr)
        return host->values().get(key, 0);
    const auto* p = afsParam(key);
    return p != nullptr ? p->defaultValue : 0.0f;
}
} // namespace gui::screens
