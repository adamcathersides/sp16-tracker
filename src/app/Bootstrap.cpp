#include "app/Bootstrap.h"

#include "app/DevConsole.h"
#include "app/Document.h"
#include "app/Loop.h"
#include "app/Settings.h"
#include "app/TestTone.h"
#include "base/Log.h"
#include "base/os/Cpu.h"
#include "base/os/Os.h"
#include "base/os/Signals.h"
#include "base/os/Thread.h"
#include "base/os/Time.h"
#include "base/simd/F32x4.h"

#include <charconv>
#include <cstdio>
#include <string>

namespace app
{
namespace
{
std::string get(const hal::PlatformSettings& s, const std::string& key, std::string fallback = {})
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

base::LogLevel levelFrom(const std::string& name)
{
    if (name == "debug")
        return base::LogLevel::Debug;
    if (name == "warn")
        return base::LogLevel::Warn;
    if (name == "error")
        return base::LogLevel::Error;
    return base::LogLevel::Info;
}

void listAudio(hal::Platform& platform)
{
    for (const auto& d : platform.audio().list())
    {
        std::printf("%-32s %s\n", d.id.c_str(), d.name.c_str());
        for (const auto& l : d.layouts)
            std::printf("    %8.0f Hz  in %2d  out %2d\n", l.rate, l.inputChannels, l.outputChannels);
    }
}

std::string describeMidi(hal::Platform& platform)
{
    std::string out;
    for (const auto& p : platform.midi().list())
        out += p.id + "  " + p.name + (p.input ? "  in" : "") + (p.output ? "  out" : "") + "\n";
    return out.empty() ? std::string("no MIDI ports\n") : out;
}

const char* defaultAudioDevice(const hal::Platform& platform)
{
    return platform.id() == "headless" ? "null" : "default";
}
} // namespace

int run(hal::PlatformSettings settings)
{
    if (settings.contains("help"))
    {
        std::fputs(usage(), stdout);
        return 0;
    }
    if (const auto config = get(settings, "config"); ! config.empty())
        if (auto r = mergeConfigFile(config, settings); ! r)
        {
            std::fprintf(stderr, "freesp16: %s: %s\n", r.error().message.c_str(), config.c_str());
            return 2;
        }

    // Before any thread exists: termination signals become a pollable handle for the UI loop.
    base::os::TerminationRequests termination;
    auto& log = base::Log::instance();
    log.setLevel(levelFrom(get(settings, "log_level", "info")));
    static const char* crashContext = "start-up";
    base::os::installCrashReporter(2, &crashContext);

    auto created = hal::createPlatform(settings);
    if (! created)
    {
        APP_LOG_ERROR("app", "%s (%s)", created.error().message.c_str(), created.error().detail.c_str());
        return 1;
    }
    auto& platform = *created.value();
    const auto paths = platform.storage().paths();
    if (! paths.logs.empty() && settings.contains("log_file"))
        log.openFile(get(settings, "log_file") == "1" ? paths.logs + "/freesp16.log" : get(settings, "log_file"));

    APP_LOG_INFO("app", "freesp16 2 on %s: %s", base::os::osName(), platform.describe().c_str());
    APP_LOG_INFO("app", "cpu: %s, %d cores, simd %s", base::os::cpuModel().c_str(), base::os::coreCount(),
                 base::simd::backendName());

    if (settings.contains("list_audio"))
    {
        listAudio(platform);
        return 0;
    }
    if (settings.contains("list_midi"))
    {
        std::fputs(describeMidi(platform).c_str(), stdout);
        return 0;
    }

    // System tuning, then every thread is spawned with the fitted map.
    auto& map = platform.threadMap();
    map = platform.tuning().threadMap();
    const auto tuning = platform.tuning().apply(map);
    for (std::string_view text = tuning.text; ! text.empty();)
    {
        const auto nl = text.find('\n');
        const auto line = text.substr(0, nl);
        APP_LOG_INFO("tuning", "%.*s", static_cast<int>(line.size()), line.data());
        text = nl == std::string_view::npos ? std::string_view {} : text.substr(nl + 1);
    }
    APP_LOG_DEBUG("tuning", "thread map: %s", map.describe().c_str());

    // Audio.
    hal::AudioRequest request;
    request.id = get(settings, "audio_device", defaultAudioDevice(platform));
    request.rate = getNumber(settings, "audio_rate", 44100.0);
    request.periodFrames = static_cast<int>(getNumber(settings, "audio_period", 256));
    request.periods = static_cast<int>(getNumber(settings, "audio_periods", 3));
    // Inputs (a microphone) only when asked for.
    request.inputChannels = static_cast<int>(getNumber(settings, "audio_inputs", 0));
    request.outputChannels = static_cast<int>(getNumber(settings, "audio_outputs", -1));
    TestTone tone(getNumber(settings, "test_tone", 0.0));
    std::unique_ptr<hal::AudioDevice> audio;
    if (auto opened = platform.audio().open(request))
    {
        audio = std::move(opened.value());
        const auto& f = audio->format();
        if (auto started = audio->start(tone))
            APP_LOG_INFO("audio", "%s: %.0f Hz, %d frames x %d, in %d out %d", audio->info().name.c_str(), f.rate,
                         f.periodFrames, f.periods, f.inputChannels, f.outputChannels);
        else
        {
            APP_LOG_ERROR("audio", "%s: %s (%s)", request.id.c_str(), started.error().message.c_str(),
                          started.error().detail.c_str());
            audio.reset();
        }
    }
    else
        APP_LOG_ERROR("audio", "%s: %s (%s) — running without sound", request.id.c_str(),
                      opened.error().message.c_str(), opened.error().detail.c_str());

    if (auto* panel = platform.panel())
        if (auto r = panel->start(nullptr); ! r)
            APP_LOG_WARN("input", "panel: %s", r.error().message.c_str());

    // The document: the last project (resume), autosave, the save at shutdown.
    std::unique_ptr<Document> document;
    if (get(settings, "document", "1") != "0" && ! paths.data.empty())
    {
        Document::Config dc;
        dc.dataDir = paths.data;
        dc.resume = get(settings, "resume", "1") != "0";
        dc.autosave = get(settings, "autosave", "1") != "0";
        dc.autosaveIdleMs = getNumber(settings, "autosave_interval", 60.0) * 1000.0;
        dc.threads = &map;
        document = std::make_unique<Document>(std::move(dc));
        const auto nowMs = static_cast<double>(base::os::monotonicNs()) / 1e6;
        for (const auto& line : document->start(nowMs))
            APP_LOG_INFO("doc", "%s", line.c_str());
    }

    crashContext = "running";
    LoopOptions loopOptions;
    loopOptions.runSeconds = getNumber(settings, "run_seconds", 0.0);
    loopOptions.backend = get(settings, "render") == "gles2" ? hal::RenderBackend::Gles2 : hal::RenderBackend::Soft;
    Loop loop(platform, loopOptions, &termination);

    DevConsole console;
    console.add("quit", "quit the program", [&](std::string_view) {
        loop.quit();
        return std::string("bye\n");
    });
    console.add("audio", "the audio device and its counters", [&](std::string_view) {
        if (! audio)
            return std::string("no audio device\n");
        const auto s = audio->stats();
        char text[256];
        std::snprintf(text, sizeof text, "%s: %.0f Hz, %d x %d, periods %llu, xruns %llu, load %.1f %%%s\n",
                      audio->info().id.c_str(), audio->format().rate, audio->format().periodFrames,
                      audio->format().periods, static_cast<unsigned long long>(s.periods),
                      static_cast<unsigned long long>(s.xruns), static_cast<double>(s.load) * 100.0, audio->lost() ? " (lost)" : "");
        return std::string(text);
    });
    console.add("devices", "list the audio devices", [&](std::string_view) {
        std::string out;
        for (const auto& d : platform.audio().list())
            out += d.id + "  " + d.name + "\n";
        return out;
    });
    console.add("midi", "list the MIDI ports", [&](std::string_view) { return describeMidi(platform); });
    console.add("doc", "the open project", [&](std::string_view) {
        return document ? document->describe() : std::string("no document\n");
    });
    console.add("save", "save the project", [&](std::string_view) {
        if (! document)
            return std::string("no document\n");
        const auto r = document->save();
        return r ? "saved " + document->bundle().string() + "\n" : r.error().message + "\n";
    });
    console.add("threads", "the thread map in use", [&](std::string_view) { return map.describe() + "\n"; });
    console.add("log", "log <debug|info|warn|error>: set the log level", [&](std::string_view level) {
        log.setLevel(levelFrom(std::string(level)));
        return std::string("ok\n");
    });
    const bool consoleOn = get(settings, "console") == "1";
    if (consoleOn)
        if (auto r = console.start(map); ! r)
            APP_LOG_WARN("console", "%s", r.error().message.c_str());
    loop.setFrameHook(
        [&]
        {
            if (consoleOn)
                console.poll();
            if (document)
                document->frame(static_cast<double>(base::os::monotonicNs()) / 1e6, false);
        });

    const auto result = loop.run();
    console.stop();
    crashContext = "shut-down";
    if (document)
        document->shutdown(); // quit, window closed or a termination signal: unsaved changes are autosaved

    if (auto* panel = platform.panel())
        panel->stop();
    if (audio)
    {
        const auto s = audio->stats();
        audio->stop();
        APP_LOG_INFO("audio", "stopped after %llu periods, %llu xruns", static_cast<unsigned long long>(s.periods),
                     static_cast<unsigned long long>(s.xruns));
    }
    APP_LOG_INFO("app", "quit (%s) after %llu frames",
                 result.signal != 0 ? "signal" : (result.windowClosed ? "window closed" : "done"),
                 static_cast<unsigned long long>(result.frames));
    platform.tuning().restore();
    log.drainRealtime();
    log.sync();
    return 0;
}
} // namespace app
