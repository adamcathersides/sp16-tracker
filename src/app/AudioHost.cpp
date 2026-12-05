#include "app/AudioHost.h"

#include "app/SettingsValues.h"
#include "core/Limits.h"
#include "deck/base/Log.h"
#include "edit/CommandBus.h"
#include "engine/Topology.h"
#include "model/Project.h"

#include <algorithm>
#include <cmath>

namespace app
{
namespace
{
constexpr std::string_view kInterfacePref = "audio.interface";
constexpr std::string_view kInterfaceNamePref = "audio.interfaceName"; // shown while it is not connected

bool offerable(const hal::AudioDeviceInfo& d, const std::string& masterId)
{
    if (d.id == masterId)
        return false;
    switch (d.kind)
    {
    case hal::AudioDeviceKind::Usb:
    case hal::AudioDeviceKind::System: return d.present;
    case hal::AudioDeviceKind::Internal:
    case hal::AudioDeviceKind::Virtual: // null, offline: software, never an interface
    case hal::AudioDeviceKind::File: return false;
    }
    return false;
}

deck::audioio::AudioIo::Options ioOptions(deck::audioio::DeviceManager::Clock clock)
{
    deck::audioio::AudioIo::Options o;
    o.clientRate = core::kEngineRate;
    o.inputs = audio::kInputs;
    o.outputs = audio::kOutputs;
    o.clock = std::move(clock);
    return o;
}
} // namespace

AudioHost::AudioHost(hal::AudioSystem& system, SettingsValues& settings, deck::audioio::DeviceManager::Clock clock)
    : system_(system), settings_(settings), io_(system, ioOptions(std::move(clock)))
{
    // The interface's patch: the outputs' mirror, the external inputs in use.
    io_.devices().setPatch([this](const hal::AudioDeviceInfo&, const hal::AudioFormat& f)
                           { return audio::interfacePatch(f, used_, usedDirect_); });
    // The app always starts on INTERNAL: an interface opened at boot often came up silent (and PLAY did not start).
    // The user chooses it again in UTILITY › AUDIO DEVICE › AUDIO INTERFACE once the app runs.
    if (const auto saved = chosen(); ! saved.empty())
    {
        DECK_LOG_INFO("audio", "interface: starting on INTERNAL (was %s; choose it again in AUDIO INTERFACE)",
                     saved.c_str());
        settings_.setText(kInterfacePref, {});
    }
}

AudioHost::~AudioHost() { io_.stop(); }

base::Result<void> AudioHost::open(const hal::AudioRequest& request)
{
    if (auto r = io_.openMaster(request); ! r)
        return r;
    auto* d = io_.master();
    master_ = {d->info().id, d->info().name, d->format(), d->analogLoop() != nullptr};
    if (io_.converting())
        DECK_LOG_INFO("audio", "the device runs at %.0f Hz: fixed-ratio converter to the %.0f Hz engine",
                      d->format().rate, core::kEngineRate);
    applyMasterPatch();
    return {};
}

base::Result<void> AudioHost::start(deck::audioio::Client& client) { return io_.start(client); }

void AudioHost::stop() { io_.stop(); }

void AudioHost::applyMasterPatch()
{
    if (const auto* d = io_.master())
        io_.setMasterPatch(audio::masterPatch(d->inputs(), d->outputs(), loop_));
}

void AudioHost::setLoopPairs(int sendPair, int returnPair)
{
    const audio::MasterOptions o {std::max(sendPair, 0), std::max(returnPair, 0)};
    if (o.loopSendPair == loop_.loopSendPair && o.loopReturnPair == loop_.loopReturnPair)
        return;
    loop_ = o;
    applyMasterPatch();
}

std::string AudioHost::chosen() const { return settings_.text(kInterfacePref); }

std::string AudioHost::chosenName() const
{
    const auto key = chosen();
    if (key.empty())
        return {};
    for (const auto& d : listed_)
        if (d.id == key)
            return d.name.empty() ? d.id : d.name;
    auto name = settings_.text(kInterfaceNamePref);
    return name.empty() ? key : name;
}

std::vector<AudioHost::Choice> AudioHost::choices()
{
    std::vector<Choice> out;
    const auto saved = chosen();
    bool savedListed = saved.empty();
    for (const auto& d : listed_)
    {
        if (! offerable(d, master_.id))
            continue;
        out.push_back({d.name.empty() ? d.id : d.name, d.id, true});
        savedListed = savedListed || d.id == saved;
    }
    if (! savedListed)
    {
        // Its name as it was when chosen, else the key.
        auto name = settings_.text(kInterfaceNamePref);
        out.push_back({(name.empty() ? saved : name) + " (NOT CONNECTED)", saved, false});
    }
    return out;
}

bool AudioHost::select(int option)
{
    if (option == 0)
    {
        settings_.setText(kInterfacePref, {});
        return true;
    }
    const auto c = choices();
    if (option < 0 || option > static_cast<int>(c.size()))
        return false;
    const auto& choice = c[static_cast<std::size_t>(option - 1)];
    if (choice.connected)
        settings_.setText(kInterfaceNamePref, choice.label);
    settings_.setText(kInterfacePref, choice.key);
    return true;
}

std::optional<AudioHost::DeviceStatus> AudioHost::status() const
{
    const auto key = chosen();
    if (key.empty())
        return std::nullopt;
    for (auto& st : io_.devices().status())
        if (st.id == key)
            return st;
    return std::nullopt;
}

std::string AudioHost::routingText() const
{
    const auto st = status();
    if (! st || st->state != DeviceState::Running)
        return {};
    hal::AudioFormat f;
    f.inputChannels = st->inputs;
    f.outputChannels = st->outputs;
    const auto patch = audio::interfacePatch(f, used_, usedDirect_);
    static constexpr std::string_view kPortNames[] = {"MAIN", "OUT 3-4", "OUT 5-6", "OUT 7-8", "PHONES", "FILTER"};
    static_assert(std::size(kPortNames) == engine::kPorts);
    std::string out;
    const auto add = [&](std::string part) { out += (out.empty() ? "" : " \xC2\xB7 ") + part; };
    std::string direct;
    for (int c = 0; c < st->outputs && c < deck::audioio::kMaxLogical; ++c)
    {
        const int l = patch.outputs[static_cast<std::size_t>(c)].logicalOutput;
        if (l >= engine::kDirectFirst) // the tracks' USB OUT channels, listed together
            direct += (direct.empty() ? "TRACKS " : ", ") + std::to_string(c + 1);
        else if (l >= 0 && l % 2 == 0 && c + 1 < st->outputs &&
                 patch.outputs[static_cast<std::size_t>(c + 1)].logicalOutput == l + 1) // a port's pair
            add(std::string(kPortNames[static_cast<std::size_t>(l / 2)]) + " " + std::to_string(c + 1) + "/" +
                std::to_string(c + 2));
    }
    if (! direct.empty())
        add(direct);
    // The external inputs the project uses, as ranges ("IN 1-2, 5").
    std::string in;
    for (int u = 0; u < model::input::kMaxExtInputs; ++u)
    {
        if ((used_ >> u & 1u) == 0 || (u > 0 && (used_ >> (u - 1) & 1u) != 0))
            continue;
        int last = u;
        while (last + 1 < model::input::kMaxExtInputs && (used_ >> (last + 1) & 1u) != 0)
            ++last;
        in += (in.empty() ? "IN " : ", ") + std::to_string(u + 1) + (last > u ? "-" + std::to_string(last + 1) : "");
    }
    if (! in.empty())
        add(in);
    return out.empty() ? std::string("NONE") : out;
}

std::uint64_t AudioHost::usedInputsOf(const model::Project& p) noexcept
{
    std::uint64_t mask = 0;
    for (const auto& scene : p.scenes)
        for (const auto& t : scene.tracks)
            if (t.type == model::TrackType::Thru)
                mask |= audio::externalInputsOf(t.inputSource);
    return mask;
}

std::uint8_t AudioHost::usedDirectOf(const model::Project& p) noexcept
{
    unsigned mask = 0;
    for (const auto& scene : p.scenes)
        for (const auto& t : scene.tracks)
            mask |= audio::directOutputsOf(static_cast<int>(t.directOut));
    return static_cast<std::uint8_t>(mask);
}

void AudioHost::frame(double nowMs)
{
    const auto change = system_.changeCount();
    if (change != lastChange_ || nowMs - listedMs_ >= deck::audioio::DeviceManager::kReconcileNs / 1e6)
    {
        listed_ = system_.list();
        listedMs_ = nowMs;
    }
    if (const auto key = chosen(); key != wanted_)
    {
        wanted_ = key;
        io_.devices().setWanted(key.empty() ? std::vector<std::string> {} : std::vector<std::string> {key});
        DECK_LOG_INFO("audio", "interface: %s", key.empty() ? "INTERNAL" : key.c_str());
    }
    // The THRU tracks', the sampler's SOURCE (extra_) and AUDIO IN SOURCE (the input tap: AUDIO INPUT BPM, AUDIO IN).
    const auto tapSource = static_cast<int>(std::lround(settings_.get("sync.audioSource", 0)));
    const auto used = (bus_ != nullptr ? usedInputsOf(bus_->project()) : 0) | extra_ | audio::externalInputsOf(tapSource);
    const auto usedDirect = bus_ != nullptr ? usedDirectOf(bus_->project()) : std::uint8_t {0};
    if (used != used_ || usedDirect != usedDirect_)
    {
        used_ = used;
        usedDirect_ = usedDirect;
        io_.devices().repatch();
    }
    if (change == lastChange_ && nowMs - lastPollMs_ < kPollMs)
        return;
    lastChange_ = change;
    lastPollMs_ = nowMs;
    io_.devices().poll();
    using Kind = deck::audioio::DeviceEvent::Kind;
    for (const auto& e : io_.devices().takeEvents())
    {
        std::string text;
        switch (e.kind)
        {
        case Kind::Connected: text = "Connected: " + e.device; break;
        case Kind::Disconnected: text = "Disconnected: " + e.device; break;
        case Kind::Running: text = "Running: " + e.device; break;
        case Kind::OpenFailed: text = "Could not open " + e.device + ": " + e.message; break;
        case Kind::Restarting: text = "Reopening " + e.device + ": " + e.message; break;
        }
        if (e.kind == Kind::Running && ! e.message.empty())
            DECK_LOG_INFO("audio", "%s (%s)", text.c_str(), e.message.c_str());
        else
            DECK_LOG_INFO("audio", "%s", text.c_str());
        // Only the chosen interface concerns the user (the others are merely listed); a reopen ends in Running.
        if (notice_ && e.device == wanted_ && e.kind != Kind::Restarting)
            notice_(text);
    }
}
} // namespace app
