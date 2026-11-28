// The UTILITY settings' values in the application (plan §12.2): the keys the UTILITY screens edit that are not model
// parameters (gui::screens::utility::findSetting — machine preferences, ports, channel maps, the touch strip's user
// ranges), as a ParamSource the GUI's ModelParamSource falls back to. Values start at the table's defaults; changed ones
// are kept in a small text file (one "key scope value" per line) written when they change. Message thread only.
//
// Which of these the engine and the drivers follow is wired as the subsystems that own them land (MIDI ports with
// midi/, the output map with audio/); until then they are remembered and shown, not applied.
#pragma once

#include "gui/core/ScreenHost.h"

#include <cstdint>
#include <filesystem>
#include <map>
#include <string>
#include <utility>

namespace app
{
class SettingsValues final : public gui::ParamSource
{
public:
    // `file` empty: values live for the process only.
    explicit SettingsValues(std::filesystem::path file = {});

    const gui::ColumnSpec* spec(std::string_view key) const override;
    float get(std::string_view key, std::uint16_t scope) const override;
    void set(std::string_view key, std::uint16_t scope, float value) override;
    bool lockOf(std::string_view, std::uint16_t, int, float&) const override { return false; }
    void setLock(std::string_view, std::uint16_t, int, float) override {}

    // Writes the changed values when there are unsaved ones; false on a write error.
    bool save();
    std::size_t size() const noexcept { return values_.size(); }

private:
    void load();
    std::filesystem::path file_;
    std::map<std::pair<std::string, std::uint16_t>, float, std::less<>> values_;
    bool unsaved_ = false;
};
} // namespace app
