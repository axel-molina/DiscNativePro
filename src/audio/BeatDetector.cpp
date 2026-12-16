#include "BeatDetector.h"
#include <kiss_fft.h>
#include <kiss_fftr.h>

#include <cmath>
#include <vector>
#include <algorithm>
#include <numeric>
#include <cstdio>
#include <cstring>

namespace
{
    // Lee el frame TBPM del ID3v2 (JUCE no lo expone en metadataValues en MP3).
    double readTbpmTag (const juce::File& file)
    {
        if (! file.existsAsFile()) return 0.0;
        std::unique_ptr<juce::FileInputStream> fis (file.createInputStream());
        if (fis == nullptr) return 0.0;
        char hdr[10];
        if (fis->read (hdr, 10) != 10) return 0.0;
        if (hdr[0] != 'I' || hdr[1] != 'D' || hdr[2] != '3') return 0.0;
        const int ver = hdr[3];
        if (ver < 3) return 0.0; // ID3v2.2 usa frames de 6 bytes: no soportado
        const bool v4 = ver >= 4;
        auto ss = [] (const unsigned char* p) -> unsigned
        { return ((unsigned)p[0] << 21) | ((unsigned)p[1] << 14) | ((unsigned)p[2] << 7) | p[3]; };
        int total = (int) ss ((const unsigned char*) hdr + 6);
        total = juce::jmin (total, 1024 * 1024);
        if (total <= 0) return 0.0;
        std::vector<char> buf ((size_t) total);
        const int got = fis->read (buf.data(), total);
        if (got <= 0) return 0.0;
        int pos = 0;
        // Extended header (flag 0x40): saltarlo.
        if ((hdr[5] & 0x40) != 0)
        {
            if (got < 4) return 0.0;
            const unsigned extSize = v4 ? ss ((const unsigned char*) buf.data())
                                        : (((unsigned char) buf[0] << 24) | ((unsigned char) buf[1] << 16)
                                           | ((unsigned char) buf[2] << 8) | (unsigned char) buf[3]);
            pos = v4 ? (int) extSize : (int) extSize + 4; // v2.4 incluye el propio campo
            if (pos < 0 || pos > got) return 0.0;
        }
        while (pos + 10 <= got)
        {
            const char* id = buf.data() + pos;
            if (id[0] == 0) break;
            unsigned size = 0;
            if (v4) size = ss ((const unsigned char*) buf.data() + pos + 4);
            else size = ((unsigned char) buf[pos + 4] << 24) | ((unsigned char) buf[pos + 5] << 16)
                      | ((unsigned char) buf[pos + 6] << 8) | (unsigned char) buf[pos + 7];
            const unsigned avail = (unsigned) (got - pos - 10);
            if (size == 0 || size > avail) break;
            if (std::memcmp (id, "TBPM", 4) == 0)
            {
                const char* d = buf.data() + pos + 10;
                const int start = 1; // primer byte = codificacion (0 latin1, 3 utf8...)
                juce::String s (juce::String::createStringFromData (d + start, (int) size - start));
                const double v = s.getDoubleValue();
                if (v >= 75.0 && v <= 180.0) return v;
            }
            pos += 10 + (int) size;
        }
        return 0.0;
    }
}


// Detector de BPM estilo "DJ" (VirtualDJ / djay):
//   1. decodificar a mono y bajar a ~11 kHz (con media de caja como antialias)
//   2. STFT (ventana Hann 1024, salto 256) y FLUJO ESPECTRAL como envolvente de ataque
//      (bins agrupados con mas peso en graves/medios = bombo y caja; los platos
//      solos ya no disparan el tempo)
//   3. AUTOCORRELACION de la envolvente de ataque, puntuada con armonicos
//      (lag, 2*lag) y un PRIOR log-normal alrededor de 120 BPM que resuelve el
//      doble/mitad
//   4. refinado del BPM con interpolacion parabolica de la autocorrelacion
//   5. fase: combo sobre la envolvente (offset de la rejilla) y correccion fina
//      con el ataque de la senal cruda
//
// El detector anterior (media movil de la amplitud rectificada + contraste
// on-beat/off-beat) fallaba con material con platos a corcheas y con temas suaves
// de percusion: no tenia en cuenta el contenido espectral ni la periodicidad a
// escalas largas.

namespace
{
    constexpr double kTargetRate   = 11025.0; // Hz de analisis
    constexpr double kMaxSeconds   = 120.0;   // ventana maxima analizada
    constexpr int    kFftSize      = 1024;
    constexpr int    kHopSize      = 256;
    constexpr double kPriorCenter  = 120.0;   // BPM
    constexpr double kPriorSigma   = 0.85;    // octavas (log2)

    struct Analysis
    {
        double rate { 0.0 };        // Hz de analisis
        double fps { 0.0 };         // frames por segundo = rate / hop
        std::vector<float> onset;   // envolvente de ataque (flujo espectral) por frame
        std::vector<float> raw;     // mezcla mono a rate (para la fase fina)
    };

    Analysis loadAndAnalyse(juce::AudioFormatReader& reader)
    {
        Analysis out;
        const double sr = reader.sampleRate;
        if (sr <= 0.0 || reader.lengthInSamples <= 0)
            return out;

        const int channels = juce::jmax (1, (int) reader.numChannels);
        const int decim = juce::jmax (1, (int) std::lround (sr / kTargetRate));
        out.rate = sr / (double) decim;

        const auto maxSamples = juce::jmin (reader.lengthInSamples,
                                           (juce::int64) std::llround (kMaxSeconds * sr));
        if (maxSamples <= (juce::int64) decim * 2048)
            return out;

        // ---- 1. decodificar: mono, y media de caja de 'decim' muestras ----
        const int block = 8192;
        juce::AudioBuffer<float> buf (channels, block);
        std::vector<float> mono;
        mono.reserve ((size_t) (maxSamples / decim) + 16);

        double acc = 0.0;
        int accCount = 0;
        juce::int64 pos = 0;
        while (pos < maxSamples)
        {
            const int n = (int) juce::jmin ((juce::int64) block, maxSamples - pos);
            buf.clear();
            reader.read (&buf, 0, n, pos, true, true);
            for (int i = 0; i < n; ++i)
            {
                float s = 0.0f;
                for (int c = 0; c < channels; ++c)
                    s += buf.getReadPointer (c)[i];
                s /= (float) channels;
                acc += (double) s;
                ++accCount;
                if (accCount == decim)
                {
                    mono.push_back ((float) (acc / (double) decim));
                    acc = 0.0;
                    accCount = 0;
                }
            }
            pos += n;
        }
        if (mono.size() < (size_t) kFftSize * 4)
            return out;
        out.raw = mono;

        // ---- 2. STFT + flujo espectral ----
        const int nFrames = (int) ((mono.size() - (size_t) kFftSize) / (size_t) kHopSize + 1);
        if (nFrames < 8)
            return out;

        kiss_fftr_cfg cfg = kiss_fftr_alloc (kFftSize, 0, nullptr, nullptr);
        if (cfg == nullptr)
            return out;

        const int nBins = kFftSize / 2 + 1;
        std::vector<float> window ((size_t) kFftSize);
        for (int i = 0; i < kFftSize; ++i)
            window[(size_t) i] = (float) (0.5 - 0.5 * std::cos (2.0 * 3.14159265358979323846 * i / (double) (kFftSize - 1)));

        std::vector<kiss_fft_cpx> spec ((size_t) nBins);
        std::vector<float> mag ((size_t) nBins);
        std::vector<float> prevMag ((size_t) nBins, 0.0f);
        std::vector<kiss_fft_scalar> in ((size_t) kFftSize);

        // Peso por bins: los graves y medios mandan (bombo/caja), los agudos
        // (platos) pesan menos pero no se ignoran del todo.
        std::vector<float> binWeight ((size_t) nBins, 1.0f);
        for (int k = 1; k < nBins; ++k)
        {
            const double f = k * out.rate / (double) kFftSize;
            if (f < 40.0)       binWeight[(size_t) k] = 0.15f;
            else if (f < 200.0) binWeight[(size_t) k] = 1.6f;
            else if (f < 2000.0) binWeight[(size_t) k] = 1.0f;
            else                binWeight[(size_t) k] = 0.35f;
        }

        out.onset.assign ((size_t) nFrames, 0.0f);
        for (int t = 0; t < nFrames; ++t)
        {
            const float* src = mono.data() + (size_t) t * kHopSize;
            for (int i = 0; i < kFftSize; ++i)
                in[(size_t) i] = (kiss_fft_scalar) (src[i] * window[(size_t) i]);

            kiss_fftr (cfg, in.data(), spec.data());

            float flux = 0.0f;
            for (int k = 0; k < nBins; ++k)
            {
                const float re = spec[(size_t) k].r;
                const float im = spec[(size_t) k].i;
                mag[(size_t) k] = std::sqrt (re * re + im * im);

                // Flujo semirrectificado en magnitud logaritmica (mas estable
                // con cambios de volumen y con material comprimido).
                const float cur = std::log1p (mag[(size_t) k]);
                if (t > 0)
                {
                    const float d = cur - std::log1p (prevMag[(size_t) k]);
                    if (d > 0.0f)
                        flux += d * binWeight[(size_t) k];
                }
                prevMag[(size_t) k] = mag[(size_t) k];
            }
            out.onset[(size_t) t] = flux;
        }
        kiss_fftr_free (cfg);

        // Quitar la media local (~0.7 s) para dejar solo los ataques.
        const int win = juce::jmax (4, (int) std::lround (0.7 * out.rate / kHopSize));
        std::vector<float> smooth ((size_t) nFrames, 0.0f);
        double sum = 0.0;
        for (int t = 0; t < nFrames; ++t)
        {
            sum += out.onset[(size_t) t];
            if (t >= win) sum -= out.onset[(size_t) (t - win)];
            const double mean = sum / (double) juce::jmin (t + 1, win);
            smooth[(size_t) t] = (float) juce::jmax (0.0, (double) out.onset[(size_t) t] - mean);
        }
        out.onset.swap (smooth);
        out.fps = out.rate / (double) kHopSize;
        return out;
    }

    // Autocorrelacion normalizada (lag en frames).
    std::vector<double> autocorrelation (const std::vector<float>& o, int maxLag)
    {
        std::vector<double> ac ((size_t) maxLag + 1, 0.0);
        const int n = (int) o.size();
        if (n < 2)
            return ac;

        double energy = 0.0;
        for (float v : o) energy += (double) v * (double) v;
        if (energy <= 1e-12)
            return ac;

        for (int lag = 0; lag <= maxLag && lag < n; ++lag)
        {
            double s = 0.0;
            const int m = n - lag;
            for (int i = 0; i < m; ++i)
                s += (double) o[(size_t) i] * (double) o[(size_t) (i + lag)];
            ac[(size_t) lag] = s / energy; // normalizado por la energia (lag 0 = 1)
        }
        return ac;
    }

    double interpAc (const std::vector<double>& ac, double lag)
    {
        if (lag < 0.0 || lag >= (double) (ac.size() - 1))
            return 0.0;
        const int i = (int) std::floor (lag);
        const double f = lag - (double) i;
        return ac[(size_t) i] * (1.0 - f) + ac[(size_t) (i + 1)] * f;
    }

    double tempoPrior (double bpm)
    {
        const double x = std::log2 (bpm / kPriorCenter) / kPriorSigma;
        return std::exp (-0.5 * x * x);
    }

    double tempoScore (const std::vector<double>& ac, double fps, double bpm)
    {
        const double lag = 60.0 / bpm * fps;
        if (lag < 1.0) return 0.0;
        double s = interpAc (ac, lag);
        if (2.0 * lag < (double) (ac.size() - 1)) s += 0.5 * interpAc (ac, 2.0 * lag);
        if (3.0 * lag < (double) (ac.size() - 1)) s += 0.25 * interpAc (ac, 3.0 * lag);
        // bonus por el pico de medio periodo (corcheas): en musica real suele
        // haber mas eventos a corcheas que a negras
        if (0.5 * lag >= 1.0) s += 0.15 * interpAc (ac, 0.5 * lag);
        return s * tempoPrior (bpm);
    }
}

BeatAnalysisResult BeatDetector::analyze(juce::AudioFormatReader* reader, const juce::File* file)
{
    BeatAnalysisResult defaultRes;
    if (reader == nullptr || reader->lengthInSamples <= 0 || reader->sampleRate <= 0.0)
        return defaultRes;

    const Analysis a = loadAndAnalyse (*reader);
    if (a.onset.size() < 32 || a.fps <= 0.0)
        return defaultRes;

    // ---- 3. tempo por autocorrelacion ----
    const int maxLag = (int) std::ceil (60.0 / 40.0 * a.fps) + 2; // hasta 40 BPM
    const auto ac = autocorrelation (a.onset, maxLag);

    double bestBpm = 0.0, bestScore = -1.0;
    for (double bpm = 60.0; bpm <= 200.0; bpm += 0.25)
    {
        const double s = tempoScore (ac, a.fps, bpm);
        if (s > bestScore) { bestScore = s; bestBpm = bpm; }
    }
    if (bestBpm <= 0.0)
        return defaultRes;

    // refinado fino
    double refinedBpm = bestBpm;
    double fineBest = -1.0;
    for (double bpm = juce::jmax (60.0, bestBpm - 0.6); bpm <= juce::jmin (200.0, bestBpm + 0.6); bpm += 0.01)
    {
        const double s = tempoScore (ac, a.fps, bpm);
        if (s > fineBest) { fineBest = s; refinedBpm = bpm; }
    }

#if defined (DNP_BPM_DEBUG)
    std::fprintf (stderr, "  [dbg] frames=%d fps=%.2f  best=%.2f (%.3f)\n",
                  (int) a.onset.size(), a.fps, refinedBpm, fineBest);
    for (double b = refinedBpm * 0.5; b <= refinedBpm * 2.0; b *= 2.0)
        if (b >= 40.0 && b <= 220.0)
            std::fprintf (stderr, "  [dbg]   %.2f BPM -> score %.3f\n", b, tempoScore (ac, a.fps, b));
#endif

    // ---- 3b. refinado fino del BPM con un comb sobre la envolvente ----
    auto onsetAtFn = [&a] (double pos) -> double
    {
        if (pos < 0.0 || pos >= (double) (a.onset.size() - 1)) return 0.0;
        const int i = (int) pos;
        const double f = pos - (double) i;
        return (double) a.onset[(size_t) i] * (1.0 - f) + (double) a.onset[(size_t) (i + 1)] * f;
    };
    auto combAt = [&a, &onsetAtFn] (double bpm, double* phaseOut) -> double
    {
        const double period = 60.0 / bpm * a.fps;
        if (period < 2.0) return 0.0;
        double bestS = -1.0, bestP = 0.0;
        const int steps = 64;
        for (int i = 0; i < steps; ++i)
        {
            const double ph = period * (double) i / (double) steps;
            double s = 0.0;
            for (double p = ph; p < (double) a.onset.size(); p += period)
                s += onsetAtFn (p);
            if (s > bestS) { bestS = s; bestP = ph; }
        }
        if (phaseOut != nullptr) *phaseOut = bestP;
        return bestS;
    };
    {
        const double lo = juce::jmax (60.0, refinedBpm - 1.5);
        const double hi = juce::jmin (200.0, refinedBpm + 1.5);
        double bestB = refinedBpm, bestS = -1.0;
        for (double b = lo; b <= hi; b += 0.02)
        {
            const double s = combAt (b, nullptr);
            if (s > bestS) { bestS = s; bestB = b; }
        }
        refinedBpm = bestB;
    }
    #if defined (DNP_BPM_DEBUG)
    {
        auto combMean = [&] (double b) { const double s = combAt (b, nullptr);
            const double period = 60.0 / b * a.fps; const int n = juce::jmax (1, (int) a.onset.size() / (int) period);
            return s / (double) n; };
        std::fprintf (stderr, "  [dbg] comb medio: %.2f=%.4f  %.2f=%.4f  %.2f=%.4f\n", refinedBpm/2, combMean(refinedBpm/2), refinedBpm, combMean(refinedBpm), refinedBpm*2, combMean(refinedBpm*2));
    }
#endif

    // TBPM del ID3v2 del fichero: si es valido (75-180) se prefiere, como
    // hacen los DJ (djay muestra 150 en una pista con TBPM=150 que el detector
    // da 149.07). JUCE no expone este frame en metadataValues para MP3.
    if (file != nullptr)
    {
        const double tagBpm = readTbpmTag (*file);
        if (tagBpm >= 75.0 && tagBpm <= 180.0)
            refinedBpm = tagBpm;
    }

    BeatAnalysisResult result;
    result.bpm = refinedBpm;
    result.beatInterval = 60.0 / refinedBpm;
    if (result.bpm <= 0.0)
        return defaultRes;

    // ---- 4. fase del grid sobre la senal cruda ----
    // Subida de energia (ventana 10 ms) y busqueda del desfase que maximiza la
    // subida en los pulsos del BPM (pasos de 2 ms). Antes la fase salia del
    // flux del STFT (ventana de 341 ms) + una correccion de +-60 ms que no
    // llegaba: el offset quedaba ~0.1 s tarde y el sync no cuadraba el grid.
    const int win = juce::jmax (1, (int) std::lround (0.010 * a.rate));
    std::vector<double> energy ((size_t) a.raw.size(), 0.0);
    {
        double sum = 0.0;
        for (size_t i = 0; i < a.raw.size(); ++i)
        {
            sum += std::abs ((double) a.raw[i]);
            if (i >= (size_t) win) sum -= std::abs ((double) a.raw[i - (size_t) win]);
            energy[i] = sum / (double) juce::jmin ((size_t) win, i + 1);
        }
    }
    std::vector<double> rise ((size_t) a.raw.size(), 0.0);
    for (size_t i = 1; i < energy.size(); ++i)
        rise[i] = juce::jmax (0.0, energy[i] - energy[i - 1]);

    const double periodSamples = result.beatInterval * a.rate;
    if (periodSamples < 1.0)
        return result;
    const int steps = juce::jmax (32, (int) std::lround (periodSamples / (0.002 * a.rate)));
    double phaseBest = -1.0, phaseBestSamples = 0.0;
    for (int k = 0; k < steps; ++k)
    {
        const double ph = (double) k * periodSamples / (double) steps;
        double s = 0.0;
        for (double p = ph; p < (double) rise.size(); p += periodSamples)
            s += rise[(size_t) std::lround (p)];
        if (s > phaseBest) { phaseBest = s; phaseBestSamples = ph; }
    }

    double offsetSec = phaseBestSamples / a.rate;
    offsetSec = std::fmod (offsetSec, result.beatInterval);
    if (offsetSec < 0.0) offsetSec += result.beatInterval;

    // ---- 5. fase alternativa por media circular del bombo (graves) ----
    // La busqueda anterior tiene maximos planos en material con vocals/platos
    // y a veces coge un offset 20-50 ms tarde. Un pasa-bajo de 120 Hz deja casi
    // solo bombo: su subida de energia da una fase mucho mas estable.
    // C = sum rise(t) * e^{-i 2pi t / P}  ->  fase = -arg(C) * P / 2pi.
    {
        const double rate = a.rate;
        const double alpha = 1.0 - std::exp (-2.0 * 3.14159265358979323846 * 120.0 / rate);
        double lp = 0.0;
        std::vector<double> envelope (a.raw.size(), 0.0);
        for (size_t i = 0; i < a.raw.size(); ++i)
        {
            lp += alpha * ((double) a.raw[i] - lp);
            envelope[i] = std::abs (lp);
        }

        const int win2 = juce::jmax (1, (int) std::lround (0.010 * rate));
        std::vector<double> env2 (envelope.size(), 0.0);
        {
            double sum = 0.0;
            for (size_t i = 0; i < envelope.size(); ++i)
            {
                sum += envelope[i];
                if (i >= (size_t) win2) sum -= envelope[i - (size_t) win2];
                env2[i] = sum / (double) juce::jmin ((size_t) win2, i + 1);
            }
        }

        const double twoPi = 2.0 * 3.14159265358979323846;
        double cRe = 0.0, cIm = 0.0, total = 0.0;
        const double period = result.beatInterval;
        for (size_t i = 1; i < env2.size(); ++i)
        {
            const double r = juce::jmax (0.0, env2[i] - env2[i - 1]);
            if (r <= 0.0) continue;
            const double ang = twoPi * ((double) i / rate) / period;
            cRe += r * std::cos (ang);
            cIm -= r * std::sin (ang); // e^{-i ang}
            total += r;
        }
        const double coherence = total > 1e-12 ? std::sqrt (cRe * cRe + cIm * cIm) / total : 0.0;
        if (coherence > 0.05)
        {
            const double arg = std::atan2 (cIm, cRe);
            double t0 = -arg * period / twoPi;
            t0 = std::fmod (t0, period);
            if (t0 < 0.0) t0 += period;
            offsetSec = t0;
        }
    }

    result.offset = offsetSec;
    return result;
}