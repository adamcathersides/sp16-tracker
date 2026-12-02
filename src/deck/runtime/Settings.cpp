// A program's settings (see Settings.h).
#include "deck/runtime/Settings.h"

#include "deck/os/File.h"
#include "deck/os/Process.h"

#include <charconv>
#include <filesystem>

namespace deck::runtime
{
namespace
{
std::string_view trim(std::string_view s) noexcept
{
    while (! s.empty() && (s.front() == ' ' || s.front() == '\t'))
        s.remove_prefix(1);
    while (! s.empty() && (s.back() == ' ' || s.back() == '\t' || s.back() == '\r'))
        s.remove_suffix(1);
    return s;
}

void lowerCase(std::string& s) noexcept
{
    for (char& c : s)
        if (c >= 'A' && c <= 'Z')
            c = static_cast<char>(c - 'A' + 'a');
}
} // namespace

base::Result<hal::PlatformSettings> parseCommandLine(std::span<const char* const> args)
{
    hal::PlatformSettings s;
    for (const char* a : args)
    {
        std::string_view arg(a);
        if (arg == "--help" || arg == "-h")
        {
            s["help"] = "1";
            continue;
        }
        if (arg.starts_with("--"))
            arg.remove_prefix(2);
        const auto eq = arg.find('=');
        if (eq == std::string_view::npos || eq == 0)
        {
            if (! arg.empty() && a[0] == '-')
            {
                s[std::string(arg)] = "1"; // --flag
                continue;
            }
            return base::Result<hal::PlatformSettings>::failure("Bad argument", std::string(a));
        }
        s[std::string(arg.substr(0, eq))] = std::string(arg.substr(eq + 1));
    }
    return s;
}

void mergeConfigText(std::string_view text, hal::PlatformSettings& out)
{
    while (! text.empty())
    {
        const auto nl = text.find('\n');
        auto line = text.substr(0, nl);
        text = nl == std::string_view::npos ? std::string_view {} : text.substr(nl + 1);
        if (const auto hash = line.find('#'); hash != std::string_view::npos)
            line = line.substr(0, hash);
        const auto eq = line.find('=');
        if (eq == std::string_view::npos)
            continue;
        std::string key(trim(line.substr(0, eq)));
        if (key.empty())
            continue;
        lowerCase(key);
        out.emplace(std::move(key), std::string(trim(line.substr(eq + 1))));
    }
}

base::Result<void> mergeConfigFile(const std::string& path, hal::PlatformSettings& settings, Missing missing)
{
    std::error_code ec;
    if (missing == Missing::Ignore && ! std::filesystem::exists(path, ec))
        return {};
    auto text = base::os::readFile(path, 1 << 20);
    if (! text)
        return text.error();
    const auto& bytes = text.value();
    mergeConfigText(std::string_view(reinterpret_cast<const char*>(bytes.data()), bytes.size()), settings);
    return {};
}

std::string environmentPrefix(std::string_view appId)
{
    std::string out;
    for (const char c : appId)
    {
        const bool alnum = (c >= 'a' && c <= 'z') || (c >= 'A' && c <= 'Z') || (c >= '0' && c <= '9');
        out += c >= 'a' && c <= 'z' ? static_cast<char>(c - 'a' + 'A') : alnum ? c : '_';
    }
    return out + '_';
}

void mergeEnvironment(std::span<const std::pair<std::string, std::string>> vars, std::string_view prefix,
                      hal::PlatformSettings& out)
{
    for (const auto& [name, value] : vars)
    {
        if (name.size() <= prefix.size() || ! name.starts_with(prefix))
            continue;
        std::string key = name.substr(prefix.size());
        lowerCase(key);
        out.emplace(std::move(key), value);
    }
}

std::string appEnvironmentPrefix(std::string_view appId)
{
    const auto menuId = base::os::environment("BOOTMENU_APP_ID");
    return environmentPrefix(menuId && ! menuId->empty() ? std::string_view(*menuId) : appId);
}

std::string mergeAppEnvironment(std::string_view appId, hal::PlatformSettings& out)
{
    auto prefix = appEnvironmentPrefix(appId);
    mergeEnvironment(base::os::environmentWithPrefix(prefix), prefix, out);
    return prefix;
}

std::string get(const hal::PlatformSettings& s, const std::string& key, std::string fallback)
{
    const auto it = s.find(key);
    return it == s.end() ? std::move(fallback) : it->second;
}

double getNumber(const hal::PlatformSettings& s, const std::string& key, double fallback)
{
    const auto it = s.find(key);
    if (it == s.end())
        return fallback;
    double v = fallback;
    const auto* b = it->second.data();
    const auto r = std::from_chars(b, b + it->second.size(), v);
    return r.ec == std::errc {} ? v : fallback;
}
} // namespace deck::runtime
