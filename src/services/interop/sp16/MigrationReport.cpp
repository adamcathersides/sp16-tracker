#include "services/interop/sp16/MigrationReport.h"

#include <cstdio>

namespace services::interop::sp16
{
std::string_view toString(Severity s) noexcept
{
    switch (s)
    {
        case Severity::Info: return "info";
        case Severity::Approx: return "approx";
        case Severity::Lost: return "lost";
    }
    return "info";
}

std::string_view toString(Evidence e) noexcept
{
    switch (e)
    {
        case Evidence::Firmware: return "firmware";
        case Evidence::Observed: return "observed";
        case Evidence::Documented: return "documented";
        case Evidence::Assumed: return "assumed";
    }
    return "documented";
}

int MigrationReport::count(Severity s) const noexcept
{
    int n = 0;
    for (const auto& i : items_)
        n += i.severity == s ? 1 : 0;
    return n;
}

namespace
{
std::string thousands(int n)
{
    auto s = std::to_string(n < 0 ? -n : n);
    for (int k = static_cast<int>(s.size()) - 3; k > 0; k -= 3)
        s.insert(static_cast<std::size_t>(k), ",");
    return n < 0 ? "-" + s : s;
}

std::string plural(int n, const char* one, const char* many) { return thousands(n) + " " + (n == 1 ? one : many); }

void jsonString(std::string& out, std::string_view s)
{
    out += '"';
    for (const char c : s)
    {
        const auto u = static_cast<unsigned char>(c);
        if (c == '"' || c == '\\')
        {
            out += '\\';
            out += c;
        }
        else if (c == '\n')
            out += "\\n";
        else if (c == '\t')
            out += "\\t";
        else if (u < 0x20)
        {
            char e[8];
            std::snprintf(e, sizeof e, "\\u%04x", u);
            out += e;
        }
        else
            out += c;
    }
    out += '"';
}
} // namespace

std::string MigrationReport::headline() const
{
    const auto& c = counts;
    std::string s = "Imported " + plural(c.scenes, "scene", "scenes") + ", " + plural(c.tracks, "track", "tracks");
    if (c.midiTracks + c.as1Tracks > 0)
        s += " (" + thousands(c.midiTracks) + " MIDI, " + thousands(c.as1Tracks) + " AS-1)";
    s += ", " + plural(c.notes, "note", "notes") + ", " + plural(c.locks, "lock", "locks");
    if (c.samples > 0)
        s += ", " + plural(c.samples, "sample", "samples") +
             (c.samplesMissing > 0 ? " (" + thousands(c.samplesMissing) + " missing)" : std::string());
    const int approx = count(Severity::Approx), lost = count(Severity::Lost);
    if (approx + lost + c.droppedLocks == 0)
        return s + ".";
    s += ";";
    std::string sep = " ";
    if (approx > 0)
    {
        s += sep + plural(approx, "value", "values") + " approximated";
        sep = ", ";
    }
    if (lost > 0)
    {
        s += sep + plural(lost, "value", "values") + " lost";
        sep = ", ";
    }
    if (c.droppedLocks > 0)
        s += sep + plural(c.droppedLocks, "lock", "locks") + " dropped";
    return s + ".";
}

std::string MigrationReport::toText() const
{
    std::string out = headline() + "\n";
    for (const auto& i : items_)
    {
        out += std::string(toString(i.severity)) + "  " + i.path + ": " + i.stockValue;
        if (! i.mappedValue.empty())
            out += " → " + i.mappedValue;
        out += " (" + i.rule + "; " + std::string(toString(i.evidence)) + ")\n";
    }
    return out;
}

std::string MigrationReport::toJson() const
{
    const auto& c = counts;
    std::string out = "{\n  \"headline\": ";
    jsonString(out, headline());
    char buf[512];
    std::snprintf(buf, sizeof buf,
                  ",\n  \"counts\": {\"scenes\": %d, \"tracks\": %d, \"sampleTracks\": %d, \"midiTracks\": %d, "
                  "\"as1Tracks\": %d, \"thruTracks\": %d, \"patterns\": %d, \"notes\": %d, \"locks\": %d, "
                  "\"droppedLocks\": %d, \"samples\": %d, \"samplesMissing\": %d},\n  \"items\": [",
                  c.scenes, c.tracks, c.sampleTracks, c.midiTracks, c.as1Tracks, c.thruTracks, c.patterns, c.notes,
                  c.locks, c.droppedLocks, c.samples, c.samplesMissing);
    out += buf;
    bool first = true;
    for (const auto& i : items_)
    {
        out += first ? "\n    {\"severity\": " : ",\n    {\"severity\": ";
        first = false;
        jsonString(out, toString(i.severity));
        out += ", \"path\": ";
        jsonString(out, i.path);
        out += ", \"stock\": ";
        jsonString(out, i.stockValue);
        out += ", \"mapped\": ";
        jsonString(out, i.mappedValue);
        out += ", \"rule\": ";
        jsonString(out, i.rule);
        out += ", \"evidence\": ";
        jsonString(out, toString(i.evidence));
        out += "}";
    }
    out += first ? "]\n}\n" : "\n  ]\n}\n";
    return out;
}

std::string scenePath(int scene0) { return "Scene " + std::to_string(scene0 + 1); }
std::string trackPath(int scene0, int track0)
{
    return scenePath(scene0) + " › Track " + std::to_string(track0 + 1);
}
} // namespace services::interop::sp16
