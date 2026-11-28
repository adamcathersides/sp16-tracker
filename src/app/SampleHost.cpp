#include "app/SampleHost.h"

#include "app/EngineHost.h"
#include "base/Limits.h"
#include "base/Log.h"

namespace app
{
namespace lib = services::library;

SampleHost::SampleHost(const base::threads::ThreadMap& threads, std::filesystem::path library,
                       std::function<std::filesystem::path()> bundle)
    : library_(std::move(library)), bundle_(std::move(bundle))
{
    workers_ = std::make_unique<lib::Workers>(threads);
    pool_ = std::make_unique<lib::SamplePool>(*workers_);
    lib::SampleRoots roots;
    roots.library = library_;
    tracks_ = std::make_unique<lib::TrackSamples>(*pool_, roots);
    pool_->onReplaced = [t = tracks_.get()](const dsp::SampleBuffer* o, const dsp::SampleBuffer* n)
    { t->replace(o, n); };
}

SampleHost::~SampleHost()
{
    detach();
    tracks_.reset(); // the slots' references back to the pool, then the pool frees what nobody holds
    pool_.reset();
    workers_.reset();
}

void SampleHost::attach(EngineHost& engine)
{
    engine_ = &engine;
    tracks_->onInstalled = [this](base::SceneIndex s, base::TrackIndex t, const dsp::SampleBuffer* buffer)
    {
        if (engine_ != nullptr && ! engine_->bridge().installSample(s.value(), t.value(), buffer))
            APP_LOG_WARN("samples", "scene %d track %d: the engine's queue is full, the sample waits for a re-sync",
                         s.value() + 1, t.value() + 1);
    };
    engine.sync().setSampleHook(
        [this](const model::Project& p, int scene, int track)
        {
            auto roots = tracks_->roots();
            roots.bundle = bundle_ ? bundle_() : std::filesystem::path {};
            tracks_->setRoots(std::move(roots));
            tracks_->sync(p, base::SceneIndex(scene), base::TrackIndex(track), base::kEngineRate,
                          [](base::SceneIndex s, base::TrackIndex t, base::Result<lib::SampleHandle> r,
                             const lib::LoadInfo&)
                          {
                              if (! r)
                                  APP_LOG_WARN("samples", "scene %d track %d: %s", s.value() + 1, t.value() + 1,
                                               r.error().message.c_str());
                          });
        });
}

void SampleHost::detach()
{
    if (engine_ != nullptr)
        engine_->sync().setSampleHook({});
    if (tracks_)
        tracks_->onInstalled = {};
    engine_ = nullptr;
}

void SampleHost::frame()
{
    workers_->pump();
    pool_->collect();
}
} // namespace app
