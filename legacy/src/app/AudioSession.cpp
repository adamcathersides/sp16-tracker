#include "app/AudioSession.h"

#include <algorithm>
#include <thread>

namespace app
{
// The engine behind every device of the session: prepared once per sample rate, so a device switch at the same rate
// leaves its state (transport, voices) alone.
class AudioSession::Processor final : public engine::AudioProcessor
{
public:
    explicit Processor(engine::AudioProcessor& inner) : inner_(inner) {}
    void prepare(double sampleRate, int maxDeviceFrames) override
    {
        if (sampleRate == rate_)
            return;
        inner_.prepare(sampleRate, maxDeviceFrames);
        rate_ = sampleRate;
    }
    void process(const engine::AudioIO& io) noexcept override { inner_.process(io); }

private:
    engine::AudioProcessor& inner_;
    double rate_ = 0.0;
};

AudioSession::AudioSession(platform::Platform& machine, engine::AudioProcessor& processor, Log log)
    : machine_(machine), processor_(std::make_unique<Processor>(processor)), log_(std::move(log))
{
}

AudioSession::~AudioSession() { stop(); }

void AudioSession::log(const std::string& line) const
{
    if (log_)
        log_(line);
}

int AudioSession::find(std::string_view key, std::string_view path) const noexcept
{
    int found = -1;
    for (std::size_t i = 0; i < interfaces_.size(); ++i)
        if (interfaces_[i].key() == key)
        {
            if (! path.empty() && interfaces_[i].path == path)
                return static_cast<int>(i); // the same port as last time breaks a tie between identical ones
            if (found < 0)
                found = static_cast<int>(i);
        }
    return found;
}

bool AudioSession::start(std::string_view key, std::string_view path, bool hybrid)
{
    interfaces_ = machine_.audioInterfaces();
    for (const auto& i : interfaces_)
        log("AUDIO interface " + i.name + " (" + i.usbid + ") " + i.pcm() + " in=" + std::to_string(i.inputs)
            + " out=" + std::to_string(i.outputs) + (i.rate44k ? "" : " no 44.1 kHz") + " at " + i.path);
    select(key, path, hybrid);
    return device_ != nullptr;
}

bool AudioSession::select(std::string_view key, std::string_view path, bool hybrid)
{
    platform::AudioRequest request;
    request.hybrid = hybrid;
    platform::AudioInterface iface;
    std::string refused;
    if (! key.empty())
    {
        if (const int i = find(key, path); i < 0)
            refused = "not connected";
        else if (! hybrid && ! interfaces_[static_cast<std::size_t>(i)].rate44k)
            refused = "no 44.1 kHz"; // USB alone runs the engine at its rate; HYBRID converts
        else
        {
            iface = interfaces_[static_cast<std::size_t>(i)];
            request.usbPcm = iface.pcm();
            request.usbName = iface.name;
        }
    }
    if (device_ != nullptr && ! device_->lost() && iface == current_ && (request.usb() || ! usb())
        && (! request.usb() || hybrid == hybrid_))
        return refused.empty(); // already running
    std::string why;
    const bool ok = startRequest(request, iface, &why) && (! request.usb() || usb());
    if (! refused.empty())
        log("AUDIO select " + std::string(key) + " refused: " + refused + " (INTERNAL)");
    return ok && refused.empty();
}

bool AudioSession::startRequest(const platform::AudioRequest& request, const platform::AudioInterface& iface,
                                std::string* why)
{
    if (device_ != nullptr)
    {
        retire(std::move(device_));
        current_ = {};
        hybrid_ = false;
    }
    diag_.clear();
    auto devices = machine_.audioDevicesFor(request);
    for (std::size_t n = 0; n < devices.size(); ++n)
    {
        auto& d = devices[n];
        std::string info;
        const std::string id(d->id());
        if (d->start(config_, *processor_, info))
        {
            // USB alone: the platform puts the interface first; HYBRID: the internal device with the bridge open.
            const bool isUsb = request.usb() && (request.hybrid ? ! d->bridgeLost() : n == 0);
            log("AUDIO ok " + info + (isUsb ? " [USB " + iface.name + "]" : ""));
            const auto st = d->stats();
            diag_.push_back("audio device=" + id + " ok rate=" + std::to_string(st.sampleRate) + " period="
                            + std::to_string(st.periodFrames) + " realtime=" + (st.realtime ? "yes" : "pending/no")
                            + (isUsb ? " usb=" + iface.name : std::string()));
            diag_.push_back("audio info " + info);
            info_ = info;
            device_ = std::move(d);
            current_ = isUsb ? iface : platform::AudioInterface {};
            hybrid_ = isUsb && request.hybrid;
            ++switches_;
            return true;
        }
        log("AUDIO " + id + " unavailable: " + info);
        diag_.push_back("audio device=" + id + " FAILED " + info);
        if (why != nullptr && why->empty())
            *why = info;
    }
    log("AUDIO FAILED no audio device started");
    diag_.push_back("audio FAILED no audio device started");
    return false;
}

void AudioSession::retire(std::unique_ptr<platform::AudioDevice> device)
{
    if (device == nullptr)
        return;
    if (! device->lost())
    {
        device->stop(); // joins: its thread leaves at the end of the period
        return;
    }
    // Its thread has left run() already; closing a vanished USB device's PCMs may wait in the kernel: on a thread of
    // its own, the object alive until it is done.
    std::thread([d = std::move(device)]() mutable { d->stop(); }).detach();
}

void AudioSession::stop()
{
    retire(std::move(device_));
    current_ = {};
    hybrid_ = false;
}

void AudioSession::forget(const platform::AudioInterface& gone, double nowMs)
{
    interfaces_.erase(std::remove(interfaces_.begin(), interfaces_.end(), gone), interfaces_.end());
    gone_ = gone;
    goneUntil_ = nowMs + 5000.0;
    nextPoll_ = nowMs; // look again at once
}

std::vector<AudioEvent> AudioSession::poll(double nowMs)
{
    std::vector<AudioEvent> events;
    if (device_ != nullptr && hybrid() && device_->bridgeLost())
    {
        // HYBRID: the internal audio plays on untouched; the dead interface's handles close at the next switch.
        const auto gone = current_;
        log("AUDIO LOST " + gone.name + " (HYBRID): the internal audio plays on");
        current_ = {};
        hybrid_ = false;
        events.push_back({AudioEvent::Kind::Lost, gone, {}});
        forget(gone, nowMs);
    }
    if (device_ != nullptr && device_->lost())
    {
        const auto gone = current_;
        log("AUDIO LOST " + (gone.name.empty() ? std::string(device_->id()) : gone.name) + ": switching to INTERNAL");
        startRequest({}, {}, nullptr);
        events.push_back({AudioEvent::Kind::Lost, gone, {}});
        forget(gone, nowMs);
    }
    if (nowMs < nextPoll_)
        return events;
    nextPoll_ = nowMs + pollMs_;
    auto now = machine_.audioInterfaces();
    if (! gone_.id.empty())
    {
        const auto it = std::find(now.begin(), now.end(), gone_);
        if (it == now.end() || nowMs >= goneUntil_)
            gone_ = {};
        else
            now.erase(it); // still listed right after the loss: not "connected" again yet
    }
    for (const auto& i : now)
        if (std::find(interfaces_.begin(), interfaces_.end(), i) == interfaces_.end())
        {
            log("AUDIO interface connected " + i.name + " (" + i.usbid + ") " + i.pcm() + " in=" + std::to_string(i.inputs)
                + " out=" + std::to_string(i.outputs) + (i.rate44k ? "" : " no 44.1 kHz"));
            events.push_back({AudioEvent::Kind::Connected, i, {}});
        }
    for (const auto& i : interfaces_)
        if (std::find(now.begin(), now.end(), i) == now.end())
        {
            log("AUDIO interface disconnected " + i.name + " (" + i.usbid + ")");
            if (usb() && current_ == i)
            {
                // Gone from the listing before the device noticed (a dead hub): do not wait for it. HYBRID keeps
                // the internal audio running (the bridge reads silence until it reports the error).
                if (hybrid_)
                {
                    current_ = {};
                    hybrid_ = false;
                }
                else
                    startRequest({}, {}, nullptr);
                events.push_back({AudioEvent::Kind::Lost, i, {}});
                gone_ = {};
            }
            else
                events.push_back({AudioEvent::Kind::Disconnected, i, {}});
        }
    interfaces_ = std::move(now);
    return events;
}

std::string AudioSession::describe() const
{
    if (device_ == nullptr)
        return "none";
    if (usb())
        return current_.name + " \xC2\xB7 " + std::to_string(current_.inputs) + " IN / " + std::to_string(current_.outputs)
             + " OUT" + (hybrid_ ? " + INTERNAL" : "");
    return "INTERNAL (" + std::string(device_->id()) + ")";
}
} // namespace app
