#include "app/SettingsValues.h"

#include "base/Log.h"
#include "gui/screens/utility/SettingsColumns.h"

#include <charconv>
#include <cmath>
#include <fstream>
#include <sstream>

namespace app
{
namespace utility = gui::screens::utility;

SettingsValues::SettingsValues(std::filesystem::path file) : file_(std::move(file))
{
    load();
}

const gui::ColumnSpec* SettingsValues::spec(std::string_view key) const
{
    const auto* s = utility::findSetting(key);
    return s != nullptr ? &s->column : nullptr;
}

float SettingsValues::get(std::string_view key, std::uint16_t scope) const
{
    const auto* s = utility::findSetting(key);
    if (s == nullptr)
        return 0;
    if (const auto it = values_.find(std::pair<std::string, std::uint16_t> {std::string(key), scope}); it != values_.end())
        return it->second;
    return s->defaultAt(scope);
}

void SettingsValues::set(std::string_view key, std::uint16_t scope, float value)
{
    const auto* s = utility::findSetting(key);
    if (s == nullptr)
        return;
    const float v = s->column.clamp(value);
    if (get(key, scope) == v)
        return;
    values_[{std::string(key), scope}] = v;
    unsaved_ = true;
    save();
}

void SettingsValues::load()
{
    if (file_.empty())
        return;
    std::ifstream in(file_);
    std::string line;
    int skipped = 0;
    while (std::getline(in, line))
    {
        std::istringstream fields(line);
        std::string key;
        unsigned scope = 0;
        float value = 0;
        if (! (fields >> key >> scope >> value) || ! std::isfinite(value) || utility::findSetting(key) == nullptr ||
            scope > 0xffffu)
        {
            skipped += line.empty() ? 0 : 1;
            continue;
        }
        const auto* s = utility::findSetting(key);
        values_[{key, static_cast<std::uint16_t>(scope)}] = s->column.clamp(value);
    }
    if (skipped > 0)
        APP_LOG_WARN("settings", "%s: %d unknown or malformed lines ignored", file_.string().c_str(), skipped);
}

bool SettingsValues::save()
{
    if (file_.empty() || ! unsaved_)
        return true;
    std::error_code ec;
    std::filesystem::create_directories(file_.parent_path(), ec);
    const auto tmp = file_.string() + ".tmp";
    {
        std::ofstream out(tmp, std::ios::trunc);
        for (const auto& [k, v] : values_)
            out << k.first << ' ' << k.second << ' ' << v << '\n';
        if (! out.flush())
        {
            APP_LOG_WARN("settings", "%s: not writable", tmp.c_str());
            return false;
        }
    }
    std::filesystem::rename(tmp, file_, ec);
    if (ec)
    {
        APP_LOG_WARN("settings", "%s: %s", file_.string().c_str(), ec.message().c_str());
        return false;
    }
    unsaved_ = false;
    return true;
}
} // namespace app
