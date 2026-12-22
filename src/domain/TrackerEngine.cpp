#include "domain/TrackerEngine.h"

#include "domain/SliceEdits.h"
#include "dsp/SampleBuffer.h"
#include "engine/bridge/EngineBridge.h"
#include "engine/seq/TrackerPlayer.h"

#include <algorithm>

namespace domain::trk
{
std::unique_ptr<engine::seq::PhraseImage> phraseImage(const model::Phrase& ph)
{
    auto img = std::make_unique<engine::seq::PhraseImage>();
    img->lines = std::clamp(ph.lines, 1, engine::seq::PhraseImage::kMaxLines);
    img->lpb = std::clamp(ph.lpb, 1, 16); // lint-ok: the phrase LPB range
    img->loop = ph.loop;
    img->baseNote = ph.baseNote;
    img->columns = std::clamp(ph.columns, 1, engine::seq::PhraseImage::kColumns);
    for (int l = 0; l < img->lines && l < static_cast<int>(ph.rows.size()); ++l)
        for (int c = 0; c < img->columns; ++c) // columns past `columns` are kept in the model but do not play
        {
            const auto& row = ph.rows[static_cast<std::size_t>(l)];
            img->note[static_cast<std::size_t>(c)][static_cast<std::size_t>(l)] = row.noteAt(c);
            img->velocity[static_cast<std::size_t>(c)][static_cast<std::size_t>(l)] = row.velocityAt(c);
        }
    return img;
}

const model::Phrase* enginePhrase(const model::Project& p, int i, int scene) noexcept
{
    if (i < 0 || i >= static_cast<int>(p.instruments.size()) || scene < 0 || scene > model::kPhrasesPerInstrument)
        return nullptr;
    const auto& inst = p.instruments[static_cast<std::size_t>(i)];
    if (! inst.used()) // a sample, plug-in (0.10.0) or MIDI slot (0.10.0: its notes go out) plays its phrases
        return nullptr;
    const int k = scene == 0 ? inst.phrase : scene - 1;
    return k >= 0 && k < static_cast<int>(inst.phrases.size()) ? &inst.phrases[static_cast<std::size_t>(k)] : nullptr;
}

engine::voice::PoolSettings poolSettingsOf(const model::Project& p, int i,
                                           std::span<const ::fx::EffectDescriptor* const> insertTypes)
{
    const bool has = i >= 0 && i < static_cast<int>(p.instruments.size());
    return engine::seq::poolSettings(has ? p.instruments[static_cast<std::size_t>(i)] : model::TrackerInstrument {},
                                     nullptr, insertTypes);
}

void addSlices(engine::voice::PoolSettings& s, const model::SliceSettings& slices, std::int64_t frames)
{
    s.slices = domain::slice::buildTable(slices, frames);
}

bool installPool(engine::bridge::EngineBridge& bridge, const model::Project& p, const PoolBuffer& sample,
                 std::span<const ::fx::EffectDescriptor* const> insertTypes, const std::function<void()>& wait)
{
    namespace eb = engine::bridge;
    // `send` again after `wait` while the queue is full (a few times: a stopped block takes up to 512 messages).
    const auto retry = [&](const auto& send) {
        for (int k = 0; k < 64; ++k) // lint-ok: attempts, not a count
        {
            if (send())
                return true;
            if (! wait)
                return false;
            wait();
        }
        return false;
    };
    bool ok = true;
    const int n = std::min(static_cast<int>(p.instruments.size()), model::kTrackerInstruments);
    for (int i = 0; i < n; ++i)
    {
        const auto& inst = p.instruments[static_cast<std::size_t>(i)];
        if (! inst.used())
            continue; // the fresh engine's defaults
        for (int scene = 0; scene <= model::kPhrasesPerInstrument; ++scene)
            if (const auto* ph = enginePhrase(p, i, scene))
                ok &= retry([&] { return bridge.install(eb::InstallKind::Phrase, scene, i, phraseImage(*ph)); });
        const dsp::SampleBuffer* buffer = sample && ! inst.sample().empty() ? sample(i) : nullptr;
        auto settings = poolSettingsOf(p, i, insertTypes);
        if (buffer != nullptr)
            addSlices(settings, inst.slices, buffer->frames);
        ok &= retry([&] {
            return bridge.install(eb::InstallKind::PoolSettings, 0, i, std::make_unique<engine::voice::PoolSettings>(settings));
        });
        if (buffer != nullptr)
            ok &= retry([&] { return bridge.installPoolSample(i, buffer); });
    }
    return ok;
}
} // namespace domain::trk
