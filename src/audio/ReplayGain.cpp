#include "ReplayGain.h"

#include <cmath>
#include <vector>

namespace
{
    // Filtro biquad directo tipo transposed direct form II.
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

    // K-weighting BS.1770 (coeficientes de 48 kHz; a 44.1 kHz el error es
    // despreciable para ReplayGain).
    struct KWeight
    {
        Biquad shelf { 1.53512485958697, -2.69169618940638, 1.19839281085285,
                       -1.69065929318241, 0.73248077421585 };
        Biquad hp { 1.0, -2.0, 1.0, -1.99004745483398, 0.99007225036621 };

        double process (double x) { return hp.process (shelf.process (x)); }
    };

    constexpr double kTargetLufs = -18.0;
    constexpr double kAbsGateLufs = -70.0;
    constexpr double kRelGateLu = -10.0;
}

ReplayGain::Result ReplayGain::analyze (juce::AudioFormatReader& reader)
{
    Result r;
    const double fs = reader.sampleRate;
    const juce::int64 total = reader.lengthInSamples;
    if (fs < 8000.0 || total <= 0)
        return r;

    const int numCh = juce::jmin (2, (int) reader.numChannels);
    if (numCh <= 0)
        return r;

    const juce::int64 hop = (juce::int64) std::llround (fs * 0.1); // 100 ms
    if (hop <= 0)
        return r;

    juce::AudioBuffer<float> buf (numCh, (int) hop);
    KWeight kw[2];
    std::vector<double> window; // ultimos 4 bloques de 100 ms = 400 ms
    window.reserve (4);
    std::vector<double> energies; // un bloque cada 100 ms
    energies.reserve ((size_t) (total / hop) + 1);

    for (juce::int64 pos = 0; pos < total; )
    {
        const int frames = (int) juce::jmin<juce::int64> (hop, total - pos);
        if (frames < (int) hop)
            break; // el ultimo trozo incompleto no forma bloque
        buf.clear();
        reader.read (&buf, 0, frames, pos, true, true);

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
            double E = 0.0;
            for (double v : window) E += v;
            energies.push_back (E);
            window.erase (window.begin());
        }
        pos += frames;
    }

    if (energies.empty())
        return r;

    auto loudness = [](double E) { return E > 0.0 ? -0.691 + 10.0 * std::log10 (E) : -1000.0; };

    std::vector<double> absGated;
    absGated.reserve (energies.size());
    for (double E : energies)
        if (loudness (E) > kAbsGateLufs)
            absGated.push_back (E);
    if (absGated.empty())
        return r;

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
    if (count == 0)
        return r;

    const double integrated = loudness (sum / (double) count);
    r.integratedLufs = integrated;
    r.gainDb = juce::jlimit (-15.0, 15.0, kTargetLufs - integrated);
    r.valid = true;
    return r;
}