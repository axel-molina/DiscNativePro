#include "SectionAnalyzer.h"
#include <kiss_fft.h>
#include <kiss_fftr.h>

#include <array>
#include <limits>
#include <cmath>
#include <vector>
#include <algorithm>

// Analizador de estructura (intro/verso/estribillo/drop/outro) estilo "segmentos
// de Automix": features espectrales por beat + novedad por ventanas + refinado
// de fronteras a compás. Antes solo miraba cambios bruscos de RMS con umbral 1.4
// y en muchísimas pistas no encontraba NI UN corte (todo quedaba como un Groove).

namespace
{
    constexpr int kBands = 6;
    constexpr double kMinSectionBars = 8.0;

    struct BeatFeatures
    {
        double band[kBands] {};
        double rms { 0.0 };
    };

    double distFeatures (const double* a, const double* b)
    {
        double d = 0.0;
        for (int k = 0; k < kBands; ++k)
        {
            const double denom = a[k] + b[k] + 1e-9;
            d += std::abs (a[k] - b[k]) / denom;
        }
        return d / (double) kBands;
    }
}

std::vector<TrackSection> SectionAnalyzer::analyze(juce::AudioFormatReader* reader, double bpm,
                                                 double firstBeatOffset,
                                                 const std::function<bool()>& shouldCancel)
{
    if (reader == nullptr || !std::isfinite (reader->sampleRate) || reader->sampleRate <= 0.0
        || reader->lengthInSamples <= 0 || reader->numChannels == 0
        || !std::isfinite (bpm) || bpm < 40.0 || bpm > 250.0
        || !std::isfinite (firstBeatOffset) || firstBeatOffset < 0.0)
        return {};

    const double sr = reader->sampleRate;
    const double duration = (double) reader->lengthInSamples / sr;
    const double interval = 60.0 / bpm;
    if (firstBeatOffset >= duration) return {};

    const int beatCount = (int) std::ceil ((duration - firstBeatOffset) / interval);
    if (beatCount < 16) return {};

    auto cancelled = [&shouldCancel] { return shouldCancel && shouldCancel(); };

    const int channels = (int) std::min (2u, reader->numChannels);
    int n = 1;
    while (n < (int) (interval * 0.8 * sr) && n < 16384) n <<= 1;

    kiss_fftr_cfg cfg = kiss_fftr_alloc (n, 0, nullptr, nullptr);
    if (cfg == nullptr) return {};
    std::vector<kiss_fft_scalar> window ((size_t) n);
    for (int i = 0; i < n; ++i)
        window[(size_t) i] = (kiss_fft_scalar) (0.5 - 0.5 * std::cos (2.0 * 3.14159265358979323846 * i / (double) (n - 1)));

    std::vector<kiss_fft_cpx> spec ((size_t) n / 2 + 1);
    std::vector<kiss_fft_scalar> buf ((size_t) n);
    juce::AudioBuffer<float> audio (channels, n);

    const double nyq = sr * 0.5;
    double edgesHz[kBands + 1] = { 0.0, 120.0, 400.0, 1500.0, 4000.0, 8000.0, nyq };
    for (int k = 1; k < kBands; ++k) edgesHz[k] = juce::jmin (edgesHz[k], nyq);
    for (int k = 1; k <= kBands; ++k) edgesHz[k] = juce::jmax (edgesHz[k], edgesHz[k - 1]);
    std::vector<BeatFeatures> feats ((size_t) beatCount);

    for (int beat = 0; beat < beatCount; ++beat)
    {
        if (cancelled()) { kiss_fftr_free (cfg); return {}; }
        const double seconds = firstBeatOffset + (double) beat * interval;
        const auto start = (juce::int64) std::llround (seconds * sr);
        const int samples = (int) std::min<juce::int64> ((juce::int64) n, reader->lengthInSamples - start);
        if (samples <= 0) continue;
        audio.clear();
        if (! reader->read (&audio, 0, samples, start, true, channels > 1))
        { kiss_fftr_free (cfg); return {}; }

        double rms = 0.0;
        for (int ch = 0; ch < channels; ++ch)
        {
            const float* data = audio.getReadPointer (ch);
            for (int i = 0; i < samples; ++i)
            {
                const double v = data[i];
                if (! std::isfinite (v)) { kiss_fftr_free (cfg); return {}; }
                rms += v * v;
            }
        }
        feats[(size_t) beat].rms = std::sqrt (rms / (double) (samples * channels));

        std::fill (buf.begin(), buf.end(), 0.0f);
        for (int ch = 0; ch < channels; ++ch)
        {
            const float* data = audio.getReadPointer (ch);
            for (int i = 0; i < samples; ++i)
                buf[(size_t) i] += (kiss_fft_scalar) (data[i] * window[(size_t) i]);
        }
        kiss_fftr (cfg, buf.data(), spec.data());

        for (int k = 0; k < kBands; ++k)
        {
            const int b0 = (int) std::ceil (edgesHz[k] * n / sr);
            const int b1 = std::min (n / 2, (int) std::ceil (edgesHz[k + 1] * n / sr));
            double e = 0.0;
            for (int b = b0; b <= b1; ++b)
            {
                const double re = spec[(size_t) b].r, im = spec[(size_t) b].i;
                e += re * re + im * im;
            }
            feats[(size_t) beat].band[k] = std::log1p (e);
        }
    }
    kiss_fftr_free (cfg);
    if (cancelled()) return {};

    // --- barras (4/4) ---
    const int bars = beatCount / 4;
    if (bars < 8) return {};
    std::vector<std::array<double, kBands>> barFeat ((size_t) bars);
    std::vector<double> barRms ((size_t) bars, 0.0);
    double overallBand[kBands] {};
    double overallRms = 0.0;
    for (int b = 0; b < bars; ++b)
    {
        for (int k = 0; k < kBands; ++k)
        {
            double s = 0.0;
            for (int beat = b * 4; beat < b * 4 + 4; ++beat) s += feats[(size_t) beat].band[k];
            barFeat[(size_t) b][(size_t) k] = s / 4.0;
            overallBand[k] += barFeat[(size_t) b][(size_t) k];
        }
        double r = 0.0;
        for (int beat = b * 4; beat < b * 4 + 4; ++beat) r += feats[(size_t) beat].rms;
        barRms[(size_t) b] = r / 4.0;
        overallRms += barRms[(size_t) b];
    }
    for (int k = 0; k < kBands; ++k) overallBand[k] /= (double) bars;
    overallRms /= (double) bars;

    // --- novedad por frontera de barra: ventanas de 4 compases a cada lado ---
    const int win = 4;
    std::vector<double> novelty ((size_t) bars + 1, 0.0);
    for (int b = win; b <= bars - win; ++b)
    {
        double left[kBands] {}, right[kBands] {};
        for (int j = 0; j < win; ++j)
            for (int k = 0; k < kBands; ++k)
            {
                left[k] += barFeat[(size_t) (b - win + j)][(size_t) k];
                right[k] += barFeat[(size_t) (b + j)][(size_t) k];
            }
        for (int k = 0; k < kBands; ++k) { left[k] /= win; right[k] /= win; }
        double d = distFeatures (left, right);
        // extra: cambio de RMS
        double el = 0.0, er = 0.0;
        for (int j = 0; j < win; ++j) { el += barRms[(size_t) (b - win + j)]; er += barRms[(size_t) (b + j)]; }
        el /= win; er /= win;
        d += 0.35 * std::abs (el - er) / (el + er + 1e-9);
        novelty[(size_t) b] = d;
    }

    // picos de novedad
    struct Cand { int bar; double score; };
    std::vector<Cand> cands;
    for (int b = win; b <= bars - win; ++b)
    {
        const double s = novelty[(size_t) b];
        if (s <= novelty[(size_t) (b - 1)] || s < novelty[(size_t) (b + 1)]) continue;
        cands.push_back ({ b, s });
    }
    std::sort (cands.begin(), cands.end(), [](const Cand& a, const Cand& b)
    {
        if (a.score > b.score) return true;
        if (a.score < b.score) return false;
        return a.bar < b.bar;
    });

    std::vector<int> boundaries { 0, bars };
    for (const auto& c : cands)
    {
        if (boundaries.size() >= 18) break;
        bool farEnough = true;
        for (int b : boundaries)
            if (std::abs (b - c.bar) < (int) kMinSectionBars) { farEnough = false; break; }
        if (farEnough) boundaries.push_back (c.bar);
    }
    std::sort (boundaries.begin(), boundaries.end());

    // --- clasificación ---
    std::vector<TrackSection> sections;
    for (size_t i = 1; i < boundaries.size(); ++i)
    {
        const int b0 = boundaries[i - 1], b1 = boundaries[i];
        double rms = 0.0, band[kBands] {};
        for (int b = b0; b < b1; ++b)
        {
            rms += barRms[(size_t) b];
            for (int k = 0; k < kBands; ++k) band[k] += barFeat[(size_t) b][(size_t) k];
        }
        const int nb = std::max (1, b1 - b0);
        rms /= nb;
        for (int k = 0; k < kBands; ++k) band[k] /= nb;

        SectionType type = SectionType::Groove;
        const bool first = (i == 1), last = (i + 1 == boundaries.size());
        const double rmsRel = rms / (overallRms + 1e-9);
        double bandSum = 0.0;
        for (int k = 0; k < kBands; ++k) bandSum += band[k];
        const double voiceShare = (band[2] + band[3]) / (bandSum + 1e-9);   // 400-4000 Hz

        if (first) type = SectionType::Intro;
        else if (last) type = SectionType::Outro;
        else if (rmsRel > 1.05 && voiceShare > 0.36) type = SectionType::Chorus;
        else if (rmsRel > 1.05) type = SectionType::Drop;
        else if (rmsRel < 0.92) type = SectionType::Verse;
        else type = SectionType::Groove;

        const double start = b0 == 0 ? 0.0 : firstBeatOffset + (double) b0 * 4.0 * interval;
        const double finish = (i + 1 == boundaries.size()) ? duration
                                                           : firstBeatOffset + (double) b1 * 4.0 * interval;
        sections.push_back ({ start, finish, type, 0 });
    }
    for (auto& s : sections)
        s.bars = (int) std::lround ((s.endSec - s.startSec) * bpm / 240.0);
    return cancelled() ? std::vector<TrackSection>{} : sections;
}