#include "plugin/clap/ParamsState.h"

#include <charconv>
#include <cmath>
#include <cstdint>
#include <cstring>
#include <system_error>

namespace plugin::clap
{
namespace
{
constexpr int kDecimals = 17; // PR #16: juce::JSON::toString(values, true, 17)

// juce::String's reduceLengthOfFloatString: trailing zeros of the fraction dropped (one kept after the point), the
// exponent's sign '+' and leading zeros dropped, a zero exponent dropped.
std::string reduceFloat(const std::string& s)
{
    const std::size_t end = s.size();
    std::size_t trimStart = end, trimEnd = end, expStart = end, expEnd = end;
    char current = '\0';
    for (std::size_t c = end - 1; c > 0; --c)
    {
        current = s[c];
        if (current == '0' && c + 1 == trimStart)
            --trimStart;
        else if (current == '.')
        {
            if (trimStart == c + 1 && trimStart != end && s[trimStart] == '0')
                ++trimStart;
            break;
        }
        else if (current == 'e' || current == 'E')
        {
            std::size_t next = c + 1;
            if (next != end)
            {
                if (s[next] == '-')
                    ++next;
                expStart = next;
                if (next != end && s[next] == '+')
                    ++next;
                expEnd = next;
            }
            while (next != end && s[next++] == '0')
                expEnd = next;
            if (expEnd == end)
                expStart = c;
            trimStart = c;
            trimEnd = trimStart;
        }
    }
    if ((trimStart != trimEnd && current == '.') || expStart != expEnd)
    {
        if (trimStart == trimEnd)
            return s.substr(0, expStart) + s.substr(expEnd);
        if (expStart == expEnd)
            return s.substr(0, trimStart) + s.substr(trimEnd);
        if (trimEnd == expStart)
            return s.substr(0, trimStart) + s.substr(expEnd);
        return s.substr(0, trimStart) + s.substr(trimEnd, expStart - trimEnd) + s.substr(expEnd);
    }
    return s;
}

std::string formatted(double v, std::chars_format format, int decimals)
{
    char buf[64];
    const auto r = std::to_chars(buf, buf + sizeof buf, v, format, decimals);
    return r.ec == std::errc() ? std::string(buf, r.ptr) : std::string("0.0");
}

// juce's serialiseDouble(v, 17) as JSON::writeToStream calls it for a double.
std::string jsonNumber(double v)
{
    const double a = std::fabs(v);
    if (a >= 1.0e6 || a <= 1.0e-5)
        return reduceFloat(formatted(v, std::chars_format::scientific, kDecimals));
    if (static_cast<double>(static_cast<int>(v)) == v)
        return formatted(v, std::chars_format::fixed, 1);
    return reduceFloat(formatted(v, std::chars_format::fixed, kDecimals));
}

struct Reader
{
    std::string_view s;
    std::size_t at = 0;
    void space() noexcept
    {
        while (at < s.size() && (s[at] == ' ' || s[at] == '\t' || s[at] == '\n' || s[at] == '\r'))
            ++at;
    }
    bool take(char c) noexcept
    {
        space();
        if (at >= s.size() || s[at] != c)
            return false;
        ++at;
        return true;
    }
    // A JSON number; `integer`: it had neither a fraction nor an exponent (PR #16's isInt / isInt64).
    bool number(double& v, bool& integer) noexcept
    {
        space();
        const std::size_t from = at;
        if (at < s.size() && s[at] == '-')
            ++at;
        const std::size_t digits = at;
        while (at < s.size() && s[at] >= '0' && s[at] <= '9')
            ++at;
        if (at == digits)
            return false;
        integer = true;
        while (at < s.size() && (s[at] == '.' || s[at] == 'e' || s[at] == 'E' || s[at] == '+' || s[at] == '-' ||
                                 (s[at] >= '0' && s[at] <= '9')))
        {
            integer = integer && s[at] != '.' && s[at] != 'e' && s[at] != 'E';
            ++at;
        }
        const auto r = std::from_chars(s.data() + from, s.data() + at, v);
        return r.ec == std::errc() && r.ptr == s.data() + at && std::isfinite(v);
    }
};
} // namespace

std::string encodeParamsState(std::span<const ParamValue> values)
{
    std::string out(kParamsStatePrefix);
    out += '[';
    bool first = true;
    for (const auto& p : values)
    {
        if (! std::isfinite(p.value))
            continue;
        if (! first)
            out += ", ";
        first = false;
        out += '[';
        out += std::to_string(p.id);
        out += ", ";
        out += jsonNumber(p.value);
        out += ']';
    }
    out += ']';
    return out;
}

bool isParamsState(std::span<const std::byte> bytes) noexcept
{
    return bytes.size() >= kParamsStatePrefix.size() &&
           std::memcmp(bytes.data(), kParamsStatePrefix.data(), kParamsStatePrefix.size()) == 0;
}

bool decodeParamsState(std::string_view text, std::vector<ParamValue>& out)
{
    out.clear();
    if (text.substr(0, kParamsStatePrefix.size()) != kParamsStatePrefix)
        return false;
    Reader r = {text.substr(kParamsStatePrefix.size())};
    const auto fail = [&out]
    {
        out.clear();
        return false;
    };
    if (! r.take('['))
        return fail();
    if (! r.take(']'))
        for (;;)
        {
            double id = 0.0, value = 0.0;
            bool idInteger = false, valueInteger = false;
            if (! r.take('[') || ! r.number(id, idInteger) || ! r.take(',') || ! r.number(value, valueInteger) ||
                ! r.take(']'))
                return fail();
            if (! idInteger || id < 0.0 || id > static_cast<double>(UINT32_MAX))
                return fail();
            out.push_back({static_cast<clap_id>(id), value});
            if (r.take(']'))
                break;
            if (! r.take(','))
                return fail();
        }
    r.space();
    return r.at == r.s.size() ? true : fail();
}
} // namespace plugin::clap
