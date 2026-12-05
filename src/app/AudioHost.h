// The app's audio devices (plan §8): the master device and the external interface, as deck::audioio::AudioIo runs
// them, with the app's policy on top. The engine never sees a device: it is the AudioIo's client (app/EngineHost) and
// gets its logical channels; audio/Patches.h decides which device channel plays or feeds which.
//
//   master      open(): the device the platform's request names (the unit's codecs, a computer's card); its patch by
//               its channels' names, or the desktop's order, plus the desktop's analog filter pairs (setLoopPairs).
//               A device off the engine's rate gets the converter in front (AudioIo).
//   interface   UTILITY › AUDIO DEVICE › AUDIO INTERFACE (the preference "audio.interface"): one secondary device,
//               always cleared at start (an interface opened at boot often came up silent; the user chooses it
//               again). Its patch: the outputs' mirror, the direct outputs the tracks' USB OUT uses on their channels,
//               and the external inputs the project uses — the THRU tracks', the sampler's SOURCE (setExtraInputs)
//               and AUDIO IN SOURCE ("sync.audioSource"); re-patched when that changes. While it plays a direct
//               output the engine sees it; else those tracks play on their OUT ASSIGN. choices(): every device the system lists but the master (USB and system cards).
//   frame()     every UI frame: the choice, the used inputs, the manager's poll at most every 100 ms (and on every
//               system change); its events (connected, running, disconnected, open failed) go to the notice callback.
//
// Message thread, except the client's process() (the master's period thread).
#pragma once

#include "audio/Patches.h"
#include "deck/audioio/AudioIo.h"
#include "deck/hal/Audio.h"

#include <cstdint>
#include <functional>
#include <memory>
#include <optional>
#include <string>
#include <vector>

namespace edit
{
class CommandBus;
}
namespace model
{
struct Project;
}

namespace app
{
class SettingsValues;

class AudioHost
{
public:
    using Notice = std::function<void(const std::string&)>;
    using DeviceStatus = deck::audioio::DeviceStatus;
    using DeviceState = deck::audioio::DeviceState;
    static constexpr double kPollMs = 100.0;

    AudioHost(hal::AudioSystem& system, SettingsValues& settings, deck::audioio::DeviceManager::Clock clock = {});
    ~AudioHost(); // stops the master; the interface closes

    // ---- the master ----
    base::Result<void> open(const hal::AudioRequest& request);
    base::Result<void> start(deck::audioio::Client& client);
    void stop();
    hal::AudioDevice* masterDevice() noexcept { return io_.master(); }
    bool converting() const noexcept { return io_.converting(); }
    // The desktop's analog filter loop (UTILITY AFS SEND / AFS RETURN, 1-based pairs, 0 = OFF): re-patches the master
    // when it changes. A device whose channels have names (the unit's codecs) keeps its own loop.
    void setLoopPairs(int sendPair, int returnPair);

    // The master as UTILITY › AUDIO DEVICE shows it.
    struct Master
    {
        std::string id, name;
        hal::AudioFormat format {};
        bool analogLoop = false; // the unit's filter send / return
    };
    const Master& master() const noexcept { return master_; }

    // ---- the external interface ----
    void setProject(const edit::CommandBus* bus) noexcept { bus_ = bus; }
    void setNotice(Notice n) { notice_ = std::move(n); }
    // External inputs routed besides the project's (bit k = external input k + 1: the sampler's SOURCE).
    void setExtraInputs(std::uint64_t mask) noexcept { extra_ = mask; }
    void frame(double nowMs);

    struct Choice
    {
        std::string label, key;
        bool connected = true;
    };
    // AUDIO INTERFACE's options after INTERNAL (the view's `interfaces`).
    std::vector<Choice> choices();
    std::string chosen() const; // the preference ("" = INTERNAL)
    // The chosen interface's name as the user knows it: the device's while it is listed, else the one saved with the
    // choice ("" = INTERNAL).
    std::string chosenName() const;
    // Option a of AUDIO INTERFACE: 0 = INTERNAL, then choices() in order. False: no such option.
    bool select(int option);
    // The chosen interface's status (nullopt: INTERNAL, or not known to the manager yet).
    std::optional<DeviceStatus> status() const;
    // USB ROUTING of the chosen, running interface: "MAIN 1/2 · OUT 3-4 3/4 · IN 1-2" ("" = none running).
    std::string routingText() const;

    // The external inputs (bit k = external input k + 1) the project's THRU tracks use.
    static std::uint64_t usedInputsOf(const model::Project& p) noexcept;
    // The direct outputs (bit k = direct output k + 1) the project's tracks use for USB OUT, in any scene.
    static std::uint8_t usedDirectOf(const model::Project& p) noexcept;

    deck::audioio::AudioIo& io() noexcept { return io_; }

private:
    void applyMasterPatch();

    hal::AudioSystem& system_;
    SettingsValues& settings_;
    deck::audioio::AudioIo io_;
    const edit::CommandBus* bus_ = nullptr;
    Master master_;
    audio::MasterOptions loop_ {};
    Notice notice_;
    std::uint64_t extra_ = 0;
    std::uint64_t used_ = 0;     // the external inputs last routed (the project's | extra_ | the input tap's)
    std::uint8_t usedDirect_ = 0; // the direct outputs last routed (the tracks' USB OUT)
    std::string wanted_ = "\x01"; // what the manager was told (never a real id at first)
    double lastPollMs_ = -1e18;
    std::uint64_t lastChange_ = ~std::uint64_t {0};
    std::vector<hal::AudioDeviceInfo> listed_;
    double listedMs_ = -1e18;
};
} // namespace app
