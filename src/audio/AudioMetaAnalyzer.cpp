#include "AudioMetaAnalyzer.h"

#include <cmath>
#include <vector>

namespace
{
    // Biquad en forma directa II transpuesta.
    struct Biquad
    {
        double b0 = 1.0, b1 = 0.0, b2 = 0.0, a1 = 0.0, a2 = 0.0;
        double z1 = 0.0, z2 = 0.0;
        double process (double x)
        {
            const double y = b0 * x + z1;
            z1 = b1 * x - a1 * y + z2;
            z2 = b2 * x - a2 * y;
            return y;
        }
    };

    Biquad makeShelf (double fs)
    {
        // Etapa 1 BS.1770: high-shelf +4 dB @ 1681.97 Hz, Q = 0.7071752
        const double f0 = 1681.974450955533;
        const double G = 3.999843853973347;
        const double Q = 0.7071752369554196;
        const double K = std::tan (juce::MathConstants<double>::pi * f0 / fs);
        const double Vh = std::pow (10.0, G / 20.0);
        const double Vb = std::pow (Vh, 0.4996667741545416);
        const double a0 = 1.0 + K / Q + K * K;
        Biquad b;
        b.b0 = (Vh + Vb * K / Q + K * K) / a0;
        b.b1 = 2.0 * (K * K - Vh) / a0;
        b.b2 = (Vh - Vb * K / Q + K * K) / a0;
        b.a1 = 2.0 * (K * K - 1.0) / a0;
        b.a2 = (1.0 - K / Q + K * K) / a0;
        return b;
    }

    Biquad makeHighPass (double fs)
    {
        // Etapa 2 BS.1770: high-pass @ 38.13547088 Hz, Q = 0.5003270
        const double f0 = 38.13547087602444;
        const double Q = 0.5003270373238773;
        const double K = std::tan (juce::MathConstants<double>::pi * f0 / fs);
        const double a0 = 1.0 + K / Q + K * K;
        Biquad b;
        b.b0 = 1.0 / a0;
        b.b1 = -2.0 / a0;
        b.b2 = 1.0 / a0;
        b.a1 = 2.0 * (K * K - 1.0) / a0;
        b.a2 = (1.0 - K / Q + K * K) / a0;
        return b;
    }

    struct KWeight
    {
        Biquad shelf, hp;
        void init (double fs) { shelf = makeShelf (fs); hp = makeHighPass (fs); }
        double process (double x) { return hp.process (shelf.process (x)); }
    };

    constexpr float kSilenceThreshold = 0.001f; // -60 dB (mismo valor que Mixxx)
    constexpr double kTargetLufs = -18.0;
    constexpr double kAbsGateLufs = -70.0;
    constexpr double kRelGateLu = -10.0;
}

AudioMeta::Result AudioMeta::analyze (juce::AudioFormatReader& reader)
{
    Result r;
    const double fs = reader.sampleRate;
    const juce::int64 total = reader.lengthInSamples;
    if (fs < 8000.0 || total <= 0)
        return r;

    const int numCh = juce::jmin (2, (int) reader.numChannels);
    if (numCh <= 0)
        return r;

    const juce::int64 hop = (juce::int64) std::llround (fs * 0.1); // bloques de 100 ms
    if (hop <= 0)
        return r;

    juce::AudioBuffer<float> buf (numCh, (int) hop);
    KWeight kw[2];
    kw[0].init (fs);
    kw[1].init (fs);

    std::vector<double> window; // ultimos 4 bloques = 400 ms
    window.reserve (4);
    std::vector<double> energies;
    energies.reserve ((size_t) (total / hop) + 1);

    juce::int64 firstFrame = -1;
    juce::int64 lastFrame = -1;

    for (juce::int64 pos = 0; pos < total; )
    {
        const int frames = (int) juce::jmin<juce::int64> (hop, total - pos);
        buf.clear();
        reader.read (&buf, 0, frames, pos, true, true);

        // --- silencio: cualquier canal por encima de -60 dB ---
        for (int i = 0; i < frames; ++i)
        {
            bool loud = false;
            for (int ch = 0; ch < numCh; ++ch)
            {
                if (std::abs (buf.getReadPointer (ch)[i]) >= kSilenceThreshold)
                {
                    loud = true;
                    break;
                }
            }
            if (loud)
            {
                if (firstFrame < 0) firstFrame = pos + i;
                lastFrame = pos + i + 1;
            }
        }

        // --- sonoridad K-ponderada: solo bloques completos de 100 ms ---
        if (frames == (int) hop)
        {
            double e = 0.0;
            for (int ch = 0; ch < numCh; ++ch)
            {
                const float* p = buf.getReadPointer (ch);
                double s = 0.0;
                for (int i = 0; i < frames; ++i)
                {
                    const double y = kw[ch].process ((double) p[i]);
                    s += y * y;
                }
                e += s / (double) frames;
            }
            window.push_back (e);
            if (window.size() == 4)
            {
                const double E = window[0] + window[1] + window[2] + window[3];
                energies.push_back (E);
                window.erase (window.begin());
            }
        }
        pos += frames;
    }

    if (firstFrame >= 0)
    {
        r.silenceStart = (double) firstFrame / fs;
        r.silenceEnd = (double) lastFrame / fs;
        r.silenceValid = true;
    }
    else
    {
        // pista entera en silencio: 0..duracion (como Mixxx)
        r.silenceStart = 0.0;
        r.silenceEnd = (double) total / fs;
        r.silenceValid = false;
    }

    if (! energies.empty())
    {
        auto loudness = [] (double E) { return E > 0.0 ? -0.691 + 10.0 * std::log10 (E) : -1000.0; };
        std::vector<double> absGated;
        absGated.reserve (energies.size());
        for (double E : energies)
            if (loudness (E) > kAbsGateLufs)
                absGated.push_back (E);

        if (! absGated.empty())
        {
            double sumAbs = 0.0;
            for (double E : absGated) sumAbs += E;
            const double relThreshold = loudness (sumAbs / (double) absGated.size()) + kRelGateLu;
            double sum = 0.0;
            int count = 0;
            for (double E : absGated)
            {
                if (loudness (E) > relThreshold)
                {
                    sum += E;
                    ++count;
                }
            }
            if (count > 0)
            {
                r.integratedLufs = loudness (sum / (double) count);
                r.gainDb = juce::jlimit (-15.0, 15.0, kTargetLufs - r.integratedLufs);
                r.gainValid = true;
            }
        }
    }
    return r;
}