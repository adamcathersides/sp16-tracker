// The PRESETS of a plug-in slot (freesp16 PR #16; plan §10.2): what the PRESETS list offers and what its choices do,
// for any slot that holds a live CLAP plug-in — a PLUGIN track's instrument (PluginHost::presetSlot) or an FX slot's
// plug-in (the slot's owner implements PresetSlot).
//
//   entries  the plug-in's user presets (A→Z; plugin/clap/UserPresets under <shared>/Presets/Plugins: one library for
//            every project, track and FX slot, and for every app on the stick), then its bundled presets
//            (preset-discovery, loadable through preset-load), or INIT (parameter defaults) when it has parameters
//            but no bundled preset. The list shows SAVE PRESET… before them (gui/screens/plugin/PluginPresets.h).
//   save     the live state with every host edit still queued in it (Instance::saveSettledState) as a user preset;
//            false = the name exists (case ignored): the caller asks REPLACE PRESET and saves again with replace.
//   load     a user preset, a bundled one or INIT, tried first on a fresh inactive instance of the plug-in: a preset
//            that fails leaves the sound as it was, and no edit still queued for the old instance can land after it.
//            The slot's owner then puts that instance in place of the live one and makes the project name the new
//            state and the preset (a bundled one's reference; "" for a user preset and INIT) as one undo step, the
//            state from before recorded first so undo brings it back (PresetSlot::commit).
//
// PresetSource is what the PRESETS popup (gui/screens/plugin/PluginPresets.h) talks to: over the library and a function
// that names the slot the popup is for at the moment it lists (the selected track's instrument; an FX slot's
// plug-in); a list binds the save or load that follows to that slot and plug-in.
//
// Message thread. Saving and loading block it for file I/O, a fresh instance and at most Instance::kSettleWaitMs.
#pragma once

#include "gui/screens/plugin/PluginPresets.h"
#include "plugin/clap/Instance.h"
#include "plugin/clap/Presets.h"
#include "plugin/clap/UserPresets.h"

#include "base/Result.h"

#include <cstdint>
#include <functional>
#include <memory>
#include <string>
#include <string_view>
#include <vector>

namespace app
{
// One plug-in slot the presets act on.
class PresetSlot
{
public:
    virtual ~PresetSlot() = default;
    // The live instance (null: nothing runs there).
    virtual plugin::clap::Instance* instance() = 0;
    // The bundled preset the project says the slot's state came from (clap::presetRef form; "" = none).
    virtual std::string presetRef() const = 0;
    // A preset was tried on `fresh` (the same plug-in, inited, not active), whose state is now `after`; `before` is
    // the live state with its queued edits. Record `before` (no undo step), put `fresh` in place of the live
    // instance, and make the project name `after` and `ref` as one undo step labelled `label` (a literal).
    virtual base::Result<void> commit(std::vector<std::byte> before, std::unique_ptr<plugin::clap::Instance> fresh,
                                      std::vector<std::byte> after, std::string ref, std::string_view label) = 0;
};

class PluginPresets
{
public:
    struct Entry
    {
        enum class Kind : std::uint8_t { User, Factory, Init };
        Kind kind = Kind::User;
        std::string name;                 // as listed
        std::string ref;                  // Factory: clap::presetRef (what the project records); else ""
        plugin::clap::PresetEntry preset; // Factory: what preset-load gets
    };
    static constexpr std::string_view kInitName = "INIT (parameter defaults)";

    explicit PluginPresets(std::string userRoot) : users_(std::move(userRoot)) {}
    const plugin::clap::UserPresets& users() const noexcept { return users_; }

    std::vector<Entry> entries(PresetSlot& slot) const;
    static std::string nameError(std::string_view name) { return plugin::clap::UserPresets::nameError(name); }
    base::Result<bool> save(PresetSlot& slot, const std::string& name, bool replace) const;
    base::Result<void> load(PresetSlot& slot, const Entry& entry) const;

private:
    plugin::clap::UserPresets users_;
};

class PresetSource final : public gui::screens::PluginPresetSource
{
public:
    using SlotFn = std::function<std::unique_ptr<PresetSlot>()>; // the slot to list now (null: none)
    PresetSource(const PluginPresets& library, SlotFn slot) : library_(library), slot_(std::move(slot)) {}

    bool list(std::vector<gui::screens::PluginPresetItem>& out, std::uint64_t& token) override;
    std::string validateName(std::string_view utf8) const override { return PluginPresets::nameError(utf8); }
    Saved save(std::uint64_t token, const std::string& name, bool replace, std::string& message) override;
    bool load(std::uint64_t token, std::size_t index, std::string& message) override;

private:
    PresetSlot* bound(std::uint64_t token, std::string& message); // the listed slot, if it still holds the plug-in

    const PluginPresets& library_;
    SlotFn slot_;
    std::uint64_t token_ = 0;
    std::unique_ptr<PresetSlot> bound_; // what the last list was made for
    std::string pluginId_;
    std::vector<PluginPresets::Entry> entries_;
};
} // namespace app
