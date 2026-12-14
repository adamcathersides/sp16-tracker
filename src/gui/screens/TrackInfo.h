// Shared reads of the screens (v1 ui/screens/home/TrackInfo.h): parameter values of one track through the host's
// ParamSource (never the model or the engine directly), the pad colour and the track's mode. Header-only, message
// thread, no allocation.
#pragma once

#include "gui/core/ScreenHost.h"
#include "gui/core/UiState.h"

#include <cmath>
#include <string_view>

namespace gui::screens
{
// The value of `key` for track t (1–16) in the current scene, or `fallback` when the key is unknown.
inline float trackParam(ScreenHost& host, std::string_view key, int track, float fallback = 0) noexcept
{
    if (host.values().spec(key) == nullptr)
        return fallback;
    return host.values().get(key, host.state().trackScope(track));
}

inline bool trackFlag(ScreenHost& host, std::string_view key, int track, bool fallback = false) noexcept
{
    return trackParam(host, key, track, fallback ? 1.0f : 0.0f) >= 0.5f;
}

inline void setTrackParam(ScreenHost& host, std::string_view key, int track, float v) noexcept
{
    if (const auto* spec = host.values().spec(key))
        host.values().set(key, host.state().trackScope(track), spec->clamp(v));
}

// The enum label of `key` for track t ("" when unknown), written into buf.
inline std::string_view trackLabel(ScreenHost& host, std::string_view key, int track, char* buf, int size) noexcept
{
    return host.values().label(key, host.state().trackScope(track), buf, size);
}

// Pad colour 1–16 of track t (track.colour = palette index 0–15, UI-228 / TRK-031; the model's default for track t
// is its own index, so HOME and MIXER show the default palette).
inline int padColour(ScreenHost& host, int track) noexcept
{
    if (host.values().spec("track.colour") == nullptr)
        return track;
    const int v = static_cast<int>(std::lround(trackParam(host, "track.colour", track)));
    return (v & (core::kTracks - 1)) + 1;
}

// Track mode in v1's order (Sample 0, Midi 1, Thru 2, Instrument 3, Plugin 4) from the catalogue's track.type (SAMPLE,
// THRU, MIDI, AS-1, PLUGIN). Fork: the tracker's tracks are mixer channels (no TRACK TYPE to choose any more), so this
// is SAMPLE unless an old project says otherwise.
inline int trackMode(ScreenHost& host, int track) noexcept
{
    if (host.values().spec("track.type") == nullptr)
        return 0;
    static constexpr int kFromType[] = {0, 2, 1, 3, 4};
    const int t = static_cast<int>(std::lround(trackParam(host, "track.type", track)));
    return t > 0 && t < 5 ? kFromType[t] : 0;
}
} // namespace gui::screens
