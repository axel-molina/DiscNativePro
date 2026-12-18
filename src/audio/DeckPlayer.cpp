#include "DeckPlayer.h"
#include "BeatDetector.h"
#include "KeyDetector.h"
#include "SectionAnalyzer.h"
#include "StretchAdapter.h"
#include "AudioEngine.h" // getSettingsFile (persistencia del modo de stems)
#include "../services/LibraryCacheManager.h"
#include "../services/StemSeparationService.h"
#include "../services/TwoStemEngine.h"
#include <juce_events/juce_events.h>
#include <algorithm>
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <vector>

namespace
{
// P5: pool dedicado de 1 hilo. El análisis (decodificación + onsets + key)
// nunca corre en el hilo de mensajes ni compite con el streaming de disco
// (TimeSliceThread) ni con el callback de audio.
juce::ThreadPool& analysisPool()
{
    static juce::ThreadPool pool(1);
    return pool;
}

// Normaliza una banda a su máximo: los temas con master bajo muestran picos
// igual que los altos (beneficia al overview y al vertical).
void normaliseBand(std::vector<float>& band)
{
    float maxV = 1e-6f;
    for (const float v : band)
        maxV = juce::jmax(maxV, v);
    for (float& v : band)
        v /= maxV;
}

// F6: estado inicial de Magic Cues (settings.json, "magicCuesDefault", ON por
// defecto). Sin clave o JSON inválido → true.
bool readMagicCuesDefaultSetting()
{
    auto file = AudioEngine::getSettingsFile();
    if (!file.existsAsFile())
        return true;

    auto json = juce::JSON::parse(file);
    if (!json.isObject() || !json.hasProperty("magicCuesDefault"))
        return true;

    return json["magicCuesDefault"];
}

// F2: etiqueta de clave con el mismo criterio que usa analyze() en el deck.
juce::String keyLabel(const KeyAnalysisResult& key)
{
    return (key.formattedKey.isNotEmpty() && key.formattedKey != "--") ? key.formattedKey : key.camelot;
}

// F2: índice del tramo que más tiempo cubre. Es la referencia contra la que se
// decide si el tramo actual es una modulación.
int dominantKeySectionIndex(const std::vector<KeySectionResult>& sections)
{
    int best = -1;
    double bestSpan = -1.0;
    for (size_t i = 0; i < sections.size(); ++i)
    {
        const double span = sections[i].endSec - sections[i].startSec;
        if (span > bestSpan)
        {
            bestSpan = span;
            best = static_cast<int>(i);
        }
    }
    return best;
}

// F3: convierte sumas de energía por bucket en la envolvente 0..1: RMS,
// normalización por el percentil 95 (un grito aislado no aplana el resto de
// la pista) y suavizado de un polo para que la línea no vibre a 60 Hz.
std::vector<float> finaliseVocalActivity(const std::vector<double>& sums,
                                         const std::vector<juce::int64>& counts)
{
    const int points = (int)sums.size();
    std::vector<float> out((size_t)points, 0.0f);
    std::vector<float> sorted;
    sorted.reserve((size_t)points);
    for (int i = 0; i < points; ++i)
    {
        const auto n = counts[(size_t)i];
        if (n <= 0)
            continue;
        const float rms = (float)std::sqrt(sums[(size_t)i] / (double)n);
        out[(size_t)i] = rms;
        if (rms > 0.0f)
            sorted.push_back(rms);
    }
    if (sorted.empty())
        return {};
    std::sort(sorted.begin(), sorted.end());
    const float ref = juce::jmax(1e-5f, sorted[(size_t)(0.95 * (double)(sorted.size() - 1))]);
    const float scale = 1.0f / ref;
    float prev = 0.0f;
    for (float& v : out)
    {
        v = juce::jlimit(0.0f, 1.0f, v * scale);
        prev = 0.6f * prev + 0.4f * v;
        v = prev;
    }
    return out;
}

// F3: envolvente a partir del stem de voz completo en RAM (4-stem o caché
// 2-stem). Se recorre por bucket (rangos contiguos, cache-friendly) para no
// hacer una división por muestra.
std::vector<float> vocalActivityFromBuffer(const juce::AudioBuffer<float>& buf)
{
    const int n = buf.getNumSamples();
    if (n <= 0 || buf.getNumChannels() <= 0)
        return {};
    const int points = DeckPlayer::vocalActivityPoints;
    std::vector<double> sums((size_t)points, 0.0);
    std::vector<juce::int64> counts((size_t)points, 0);
    const int chans = juce::jmin(2, buf.getNumChannels());
    for (int b = 0; b < points; ++b)
    {
        const juce::int64 start = (juce::int64)b * n / points;
        const juce::int64 end = (juce::int64)(b + 1) * n / points;
        double sum = 0.0;
        juce::int64 count = 0;
        for (int ch = 0; ch < chans; ++ch)
        {
            const float* data = buf.getReadPointer(ch);
            for (juce::int64 i = start; i < end; ++i)
            {
                sum += (double)data[i] * (double)data[i];
                ++count;
            }
        }
        sums[(size_t)b] = sum;
        counts[(size_t)b] = count;
    }
    return finaliseVocalActivity(sums, counts);
}
} // namespace

DeckPlayer::DeckPlayer(juce::AudioFormatManager& fm, juce::TimeSliceThread& thread)
    : formatManager(fm), diskThread(thread),
      stretcher(std::make_unique<StretchAdapter>()),
      analysis(std::make_shared<AnalysisShared>())
{
    for (size_t i = 0; i < hotCues.size(); ++i)
    {
        hotCues[i].store(0.0);
        hotCuesActive[i].store(false);
    }
    for (auto& g : stemGain)
        g.store(1.0f);
    scratchRing.setSize(2, scratchRingSize);
    scratchRing.clear();
    scratchTail.setSize(2, scratchTailSize);
    scratchTail.clear();
    playbackPosSamples.store(0);
    seekPending.store(false);
    seekTargetSec.store(0.0);
    firstBeatOffsetSeconds.store(0.0);
    stemsPrecompute4.store(loadStemsModeDefault());
}
DeckPlayer::~DeckPlayer()
{
    // Ningún trabajo pendiente vuelve a tocar este deck (ver publishIfCurrent).
    // El DeckPlayer se destruye en el hilo de mensajes, igual que las
    // publicaciones diferidas, así que la bandera basta como barrera.
    if (analysis != nullptr)
        analysis->alive.store(false);

    // El job del pool chequea esta bandera cada pasada (≤ 25 ms + una llamada
    // al motor ~0.35 s); el destructor del pool espera su salida.
    stems2Quit.store(true);

    releaseResources();
}

bool DeckPlayer::loadFile(const juce::File& audioFile)
{
    if (!audioFile.existsAsFile())
        return false;

    auto* reader = formatManager.createReaderFor(audioFile);
    if (reader == nullptr)
        return false;

    // P5: segundo reader, exclusivo del worker de análisis. Los
    // AudioFormatReader no son seguros para lecturas concurrentes con la
    // reproducción, así que ambos caminos nunca comparten handle.
    std::shared_ptr<juce::AudioFormatReader> analysisReader(formatManager.createReaderFor(audioFile));

    // Toda carga invalida el trabajo anterior: sus resultados se descartan.
    const int generation = analysis->generation.fetch_add(1) + 1;

    {
        const juce::ScopedLock sl(lock);

        // Stop and clear previous pipeline
        playing.store(false);
        loaded.store(false);

        resamplingSource.reset();
        bufferingSource.reset();
        readerSource.reset();

        currentFile = audioFile;

        // Metadata extraction
        trackTitle = reader->metadataValues.getValue("title", audioFile.getFileNameWithoutExtension());
        trackArtist = reader->metadataValues.getValue("artist", "Artista Local");
        trackKey = "--";
        trackCamelot = "--";

        double duration = (double)reader->lengthInSamples / reader->sampleRate;
        trackDurationSeconds.store(duration);
        cuePositionSeconds.store(0.0);
        origFileSampleRate = reader->sampleRate > 0.0 ? (double)reader->sampleRate : 44100.0;
        updateRateFactor();

        // P3 sobre P5: la pista nueva no hereda seek pendiente, fase ni
        // posicion de la anterior (el analisis llega despues y repone el offset).
        seekPending.store(false);
        seekTargetSec.store(0.0);
        playbackPosSamples.store(0);
        firstBeatOffsetSeconds.store(0.0);

        // P16: el grid corregido de la pista anterior no se hereda (si la
        // pista tenía corrección persistida, el llamante la reaplica después).
        gridBpmOverride.store(0.0);
        gridOffsetOverride.store(-1.0);
        detectedBpm.store(0.0);
        detectedOffsetSeconds.store(0.0);

        // Fase rápida: sin analizadores ni waveform. BPM/peaks quedan vacíos
        // hasta que el worker publique (la UI muestra "--" y el waveform se
        // rellena en cuanto llega el overview rápido).
        originalBpm.store(0.0);
        currentBpm.store(0.0);
        peaksLow.clear();
        peaksMid.clear();
        peaksHigh.clear();
        sectionsReady.store(false);
        sections.clear();
        sectionsBpm = 0.0;
        ++sectionRevision;
        analysis->sectionGeneration.fetch_add(1);

        // F2: los tramos de tonalidad tampoco se heredan de la pista anterior.
        keySectionsReady.store(false);
        keySections.clear();
        dominantKeySection = -1;
        ++keySectionRevision;
        analysis->keySectionGeneration.fetch_add(1);

        // F3: la envolvente de voz tampoco se hereda (se repone desde la
        // caché si ya estaba calculada para esta pista).
        vocalActivity.clear();
        vocalActivityReady.store(false);

        // F6: Magic Cues no se heredan de la pista anterior; el switch vuelve
        // al default global y el preset se repone desde caché o al analizar.
        magicOn.store(readMagicCuesDefaultSetting());
        autoCuesReady.store(false);
        for (auto& cue : autoCues)
            cue.store(0.0);
        // F7: la cola y el relevo pertenecen a la pista anterior.
        clearPendingActions();

        // Reset hot cues
        for (size_t i = 0; i < hotCues.size(); ++i)
        {
            hotCues[i].store(0.0);
            hotCuesActive[i].store(false);
        }
        // P27: reaplicar hotcues persistidos por pista (0 = vacío).
        CachedTrackMetadata meta;
        if (LibraryCacheManager::getInstance().getTrack(audioFile, meta))
        {
            if (meta.sectionsVersion == SectionAnalyzer::version && validTrackSections(meta.sections, duration))
            {
                sections = meta.sections;
                sectionsBpm = meta.sectionsBpm;
                sectionsReady.store(true);
            }
            if (meta.keySectionsVersion == KeyDetector::keySectionsVersion
                && validKeySections(meta.keySections, duration))
            {
                keySections = meta.keySections;
                dominantKeySection = dominantKeySectionIndex(keySections);
                keySectionsReady.store(true);
            }
            // F3: envolvente de voz ya calculada para esta pista.
            if (meta.vocalActivityVersion == vocalActivityVersion
                && meta.vocalActivity.size() == (size_t)vocalActivityPoints)
            {
                vocalActivity = meta.vocalActivity;
                vocalActivityReady.store(true);
            }
            for (size_t i = 0; i < hotCues.size(); ++i)
            {
                if (meta.hotCues[i] > 0.0 && meta.hotCues[i] < duration)
                {
                    hotCues[i].store(meta.hotCues[i]);
                    hotCuesActive[i].store(true);
                    hotCueLabels[i] = meta.hotCueLabels[i];
                }
            }
            // F6: preset Magic y switch guardados para esta pista.
            if (meta.autoCuesVersion == autoCuesVersion)
            {
                bool any = false;
                for (size_t i = 0; i < autoCues.size(); ++i)
                {
                    const double c = meta.autoCues[i];
                    const bool valid = c > 0.0 && c < duration;
                    autoCues[i].store(valid ? c : 0.0);
                    any = any || valid;
                }
                autoCuesReady.store(any);
            }
            magicOn.store(meta.magicOn);
        }
        // F6: con secciones ya restauradas de caché el preset se calcula aquí
        // mismo (sin esperar al análisis asíncrono).
        if (sectionsReady.load() && !autoCuesReady.load())
            recomputeAutoCues();
        loopActive.store(false);
        // La region de loop pertenece a la pista: se limpia al cargar otra,
        // si no la onda podria mostrar el loop de la pista anterior (P40).
        loopStartSeconds.store(0.0);
        loopLengthSeconds.store(0.0);

        // Build the streaming audio pipeline
        // 1. AudioFormatReaderSource takes ownership of reader
        numSrcChannels = (int)reader->numChannels;
        readerSource = std::make_unique<juce::AudioFormatReaderSource>(reader, true);

        // 2. BufferingAudioSource reads ahead in background thread (approx 4 seconds of buffer)
        // Memory footprint is tiny (~1-2MB) even for 2-hour long sets!
        constexpr int bufferSize = 32768 * 4;
        // ponytail: prefill desactivado (6.º argumento). El prefills por defecto
        // duerme ~10 ms en prepareToPlay (2 tandas de 5 ms) y eso es justo el
        // bloqueo que P5 elimina. El hilo de disco llena el buffer en paralelo
        // en cuanto el deck suena; el peor caso es un bloque de silencio si se
        // pulsa PLAY en el mismo milisegundo de la carga.
        bufferingSource = std::make_unique<juce::BufferingAudioSource>(readerSource.get(), diskThread, false, bufferSize, 2, false);

        // 3. ResamplingAudioSource allows smooth pitch / tempo changes (+/- 8%, etc.)
        resamplingSource = std::make_unique<juce::ResamplingAudioSource>(bufferingSource.get(), false, 2);

        if (currentSampleRate > 0.0)
        {
            int blockSize = expectedSamplesPerBlock > 0 ? expectedSamplesPerBlock : 512;
            bufferingSource->prepareToPlay(blockSize, currentSampleRate);
            resamplingSource->prepareToPlay(blockSize, currentSampleRate);
            stretcher->prepare(currentSampleRate);
        }

        stretcher->reset();
        // B1: bajo lock y con los sources recién creados, aquí el ratio se
        // aplica directamente en vez de encolar el aviso.
        applyPlaybackSpeed();

        // P22: nueva pista = stems de la anterior fuera. Bajo el mismo lock
        // que getNextAudioBlock: sin ventana de carrera con el hilo de audio.
        stemsActive.store(false);
        stemsInRam.store(false);
        stemsReady.store(false);
        for (auto& b : stemBuffers)
            b.setSize(2, 0, false, false, true);

        // P25: el streaming 2-stem de la pista anterior también fuera.
        stems2Active.store(false);
        stems2Engaged.store(false);
        stems2Covered.store(false);
        stems2Cached.store(false);
        stems2CacheDone.store(false); // nueva pista: el worker puede armar caché otra vez
        stems2CacheLen44 = 0;
        stems2ModelOk.store(false); // S3: la capacidad se recalcula por pista abajo
        for (auto& b : stems2CacheBuf)
            b.setSize(2, 0, false, false, true);

        loaded.store(true);
    }

    // P22: stems. Solo pistas de duración razonable (mezclas largas no caben
    // en RAM). Si ya están separados se cargan a buffers; si no, se encola la
    // separación (queda lista para la próxima carga).
    const auto stemDir = StemSeparationService::stemsDirFor(audioFile);
    const double durSec = trackDurationSeconds.load();
    if (stemDir.isNotEmpty() && durSec > 0.0 && durSec <= 900.0)
    {
        stemsReady.store(true);
        startStemsLoad(stemDir, generation);
    }
    // P25 Fase D: caché 2-stem — la segunda carga de la pista es instantánea.
    else if (loadStems2Cache(StemSeparationService::stems2DirFor(audioFile)))
    {
        // Caché 2-stem en RAM: sin worker, sin modelo. El callback cubre toda
        // la pista desde stems2CacheBuf.
        stems2Engaged.store(true);
    }
    else if (!stemsPrecompute4.load() && durSec > 0.0 && durSec <= 900.0
             && TwoStemEngine::isModelAvailable())
    {
        // P25 / S3 (issue #6): modo Rápido. Se declara la capacidad pero NO se
        // arranca el worker — cargar una pista no debe pagar sesión ONNX, un
        // reader extra ni 14 MB de anillos si nadie va a usar los stems. El
        // hilo de separación nace al pulsar STEMS (startStems2FromCursor).
        stems2ModelOk.store(true);
    }
    else
    {
        StemSeparationService::getInstance().maybeEnqueue(audioFile);
    }

    // Fase de análisis: worker propio, resultados publicados en el hilo de mensajes.
    startAnalysis(std::move(analysisReader), generation);

    return true;
}

void DeckPlayer::startAnalysis(std::shared_ptr<juce::AudioFormatReader> analysisReader, int generation)
{
    if (analysisReader == nullptr || analysis == nullptr)
        return;

    auto shared = analysis;
    const juce::File fileForTag = currentFile;
    analysisPool().addJob([this, shared, reader = std::move(analysisReader), generation, fileForTag]()
    {
        auto isCurrent = [&shared, generation]()
        {
            return shared->alive.load() && shared->generation.load() == generation;
        };

        // 1) Overview rápido (~2000 puntos, ventanas cortas repartidas): la
        //    bandeja pinta un waveform real en milisegundos.
        {
            std::vector<float> low, mid, high;
            computeQuickOverview(reader.get(), 2000, low, mid, high);
            if (!isCurrent())
                return;
            publishIfCurrent(shared, generation, [this, low, mid, high]() mutable
            {
                peaksLow = std::move(low);
                peaksMid = std::move(mid);
                peaksHigh = std::move(high);
            });
        }

        // 2) Overview completo (8000 puntos, una pasada secuencial).
        {
            std::vector<float> low, mid, high;
            computeFullOverview(reader.get(), 8000, low, mid, high);
            if (!isCurrent())
                return;
            publishIfCurrent(shared, generation, [this, low, mid, high]() mutable
            {
                peaksLow = std::move(low);
                peaksMid = std::move(mid);
                peaksHigh = std::move(high);
            });
        }

        // 3) BPM + offset del primer beat (solo atomos: el label se refresca en
        //    el timer de la UI y el controlador de fase lee el offset).
        const auto beatRes = BeatDetector::analyze(reader.get(), &fileForTag);
        if (!isCurrent())
            return;
        publishIfCurrent(shared, generation, [this, bpm = beatRes.bpm, offset = beatRes.offset]()
        {
            detectedBpm.store(bpm);
            detectedOffsetSeconds.store(offset);
            // P16: si hay grid corregido a mano, el análisis no lo pisa.
            const double gBpm = gridBpmOverride.load();
            if (gBpm > 0.0)
            {
                originalBpm.store(gBpm);
                currentBpm.store(gBpm * (1.0 + (double)pitchPercent.load() / 100.0));
            }
            else
            {
                originalBpm.store(bpm);
                currentBpm.store(bpm * (1.0 + (double)pitchPercent.load() / 100.0));
            }
            const double gOff = gridOffsetOverride.load();
            firstBeatOffsetSeconds.store(gOff >= 0.0 ? gOff : offset);
        });

        // 4) Tonalidad (Camelot + musical).
        const auto keyRes = KeyDetector::analyze(reader.get());
        if (!isCurrent())
            return;
        publishIfCurrent(shared, generation,
                         [this,
                          key = (keyRes.formattedKey.isNotEmpty() && keyRes.formattedKey != "--")
                                    ? keyRes.formattedKey
                                    : keyRes.camelot,
                          camelot = keyRes.camelot, reader]()
        {
            {
                const juce::ScopedLock sl(lock);
                trackKey = key;
                trackCamelot = camelot;
            }
            startSectionAnalysis(reader);
            startKeySectionAnalysis();
        });
    });
}

const TrackSection* DeckPlayer::getCurrentSection() const
{
    const int index = sectionIndexAt(getPosition());
    return index >= 0 ? &sections[static_cast<size_t>(index)] : nullptr;
}

const TrackSection* DeckPlayer::getNextSection() const
{
    const int index = sectionIndexAt(getPosition());
    return index >= 0 && static_cast<size_t>(index + 1) < sections.size()
        ? &sections[static_cast<size_t>(index + 1)] : nullptr;
}

int DeckPlayer::getSectionBarsRemaining(double seconds) const
{
    const int index = sectionIndexAt(seconds);
    if (index < 0) return 0;
    const double bpm = getOriginalBpm();
    return sectionBarsRemaining(sections[static_cast<size_t>(index)], seconds, bpm > 0.0 ? bpm : sectionsBpm);
}

void DeckPlayer::startSectionAnalysis(std::shared_ptr<juce::AudioFormatReader> reader)
{
    if (!isLoaded() || getOriginalBpm() <= 0.0) return;
    auto shared = analysis;
    const int generation = shared->generation.load();
    const int sectionGeneration = shared->sectionGeneration.fetch_add(1) + 1;
    const double bpm = getOriginalBpm(), offset = getFirstBeatOffset();
    const auto file = currentFile;
    sectionsReady.store(false);
    sections.clear();
    ++sectionRevision;

    CachedTrackMetadata meta;
    if (LibraryCacheManager::getInstance().getTrack(file, meta)
        && meta.sectionsVersion == SectionAnalyzer::version
        && std::abs(meta.sectionsBpm - bpm) < 1e-6 && std::abs(meta.sectionsOffset - offset) < 1e-6
        && validTrackSections(meta.sections, getLengthInSeconds()))
    {
        sections = std::move(meta.sections);
        sectionsBpm = bpm;
        sectionsReady.store(true);
        recomputeAutoCues();
        return;
    }
    if (reader == nullptr) reader.reset(formatManager.createReaderFor(file));
    if (reader == nullptr) return;
    const auto modTime = file.getLastModificationTime().toMilliseconds();
    const auto fileSize = file.getSize();
    analysisPool().addJob([this, shared, generation, sectionGeneration, reader, bpm, offset, file, modTime, fileSize]
    {
        auto cancelled = [shared, generation, sectionGeneration]
        {
            return !shared->alive.load() || shared->generation.load() != generation
                || shared->sectionGeneration.load() != sectionGeneration;
        };
        auto result = SectionAnalyzer::analyze(reader.get(), bpm, offset, cancelled);
        if (cancelled() || result.empty()) return;
        publishIfCurrent(shared, generation,
                         [this, shared, sectionGeneration, analysedSections = std::move(result), bpm, file, offset, modTime, fileSize]() mutable
        {
            if (shared->sectionGeneration.load() != sectionGeneration
                || file.getLastModificationTime().toMilliseconds() != modTime || file.getSize() != fileSize)
                return;
            sections = std::move(analysedSections);
            sectionsBpm = bpm;
            sectionsReady.store(true);
            ++sectionRevision;
            LibraryCacheManager::getInstance().updateSections(file, sections, bpm, offset);
            recomputeAutoCues();
        });
    });
}

void DeckPlayer::startKeySectionAnalysis()
{
    // loadFile ya restauró los tramos desde caché si eran válidos.
    if (!isLoaded() || keySectionsReady.load()) return;
    auto shared = analysis;
    const int generation = shared->generation.load();
    const int keyGeneration = shared->keySectionGeneration.fetch_add(1) + 1;
    const auto file = currentFile;

    // Reader propio: un AudioFormatReader no es seguro para lectura concurrente
    // y este trabajo no debe depender del reader del análisis de secciones.
    auto reader = std::shared_ptr<juce::AudioFormatReader>(formatManager.createReaderFor(file));
    if (reader == nullptr) return;
    const auto modTime = file.getLastModificationTime().toMilliseconds();
    const auto fileSize = file.getSize();
    analysisPool().addJob([this, shared, generation, keyGeneration, reader, file, modTime, fileSize]
    {
        auto cancelled = [shared, generation, keyGeneration]
        {
            return !shared->alive.load() || shared->generation.load() != generation
                || shared->keySectionGeneration.load() != keyGeneration;
        };
        auto result = KeyDetector::analyzeSections(reader.get(), 8.0, 4.0, cancelled);
        if (cancelled() || result.empty()) return;
        publishIfCurrent(shared, generation,
                         [this, shared, keyGeneration, analysed = std::move(result), file, modTime, fileSize]() mutable
        {
            if (shared->keySectionGeneration.load() != keyGeneration
                || file.getLastModificationTime().toMilliseconds() != modTime || file.getSize() != fileSize)
                return;
            keySections = std::move(analysed);
            dominantKeySection = dominantKeySectionIndex(keySections);
            keySectionsReady.store(true);
            ++keySectionRevision;
            LibraryCacheManager::getInstance().updateKeySections(file, keySections);
        });
    });
}

void DeckPlayer::publishIfCurrent(const std::shared_ptr<AnalysisShared>& shared, int generation,
                                  std::function<void()> publishFn)
{
    // callAsync preserva el orden (rápido antes que completo) y los pintores son
    // del hilo de mensajes: allí se asignan peaks, BPM y tonalidad sin carreras.
    juce::MessageManager::callAsync([shared, generation, publish = std::move(publishFn)]() mutable
    {
        if (!shared->alive.load() || shared->generation.load() != generation)
            return; // deck destruido u otra pista cargada: resultado obsoleto
        publish();
    });
}

void DeckPlayer::prepareToPlay(int samplesPerBlockExpected, double sampleRate)
{
    currentSampleRate = sampleRate;
    expectedSamplesPerBlock = samplesPerBlockExpected;

    const juce::ScopedLock sl(lock);

    updateRateFactor();

    // Buffer para sustituir el exceso del loop (fuera del hilo de audio).
    if (loopScratch.getNumSamples() < juce::jmax (1, samplesPerBlockExpected))
        loopScratch.setSize (2, juce::jmax (1, samplesPerBlockExpected), false, true, true);

    if (bufferingSource != nullptr)
        bufferingSource->prepareToPlay(samplesPerBlockExpected, sampleRate);

    if (resamplingSource != nullptr)
    {
        resamplingSource->prepareToPlay(samplesPerBlockExpected, sampleRate);
        stretcher->prepare(sampleRate);
        // B1: prepareToPlay toma el lock de forma bloqueante desde el hilo de
        // dispositivo, así que el ratio se aplica aquí y no se encola.
        applyPlaybackSpeed();
    }
    else if (stretcher != nullptr)
    {
        stretcher->prepare(sampleRate);
    }
}

void DeckPlayer::releaseResources()
{
    const juce::ScopedLock sl(lock);
    if (resamplingSource != nullptr)
        resamplingSource->releaseResources();
    if (bufferingSource != nullptr)
        bufferingSource->releaseResources();
}

void DeckPlayer::getNextAudioBlock(const juce::AudioSourceChannelInfo& bufferToFill)
{
    if (!loaded.load() || externalAudioActive.load())
    {
        bufferToFill.clearActiveBufferRegion();
        return;
    }

    // Nunca bloquear el hilo de audio: loadFile() retiene este mismo lock
    // mientras hace la busqueda en LibraryCacheManager y construye el
    // BufferingAudioSource (~1 MB). Bloqueando ahi se produce un dropout por
    // inversion de prioridad; con try-lock el peor caso es un bloque de silencio
    // mientras carga la pista.
    const juce::ScopedTryLock stl(lock);
    if (! stl.isLocked())
    {
        bufferToFill.clearActiveBufferRegion();
        return;
    }

    if (resamplingSource == nullptr || bufferingSource == nullptr)
    {
        bufferToFill.clearActiveBufferRegion();
        return;
    }

    // B1: aplicar el ratio de pitch/keylock aquí, bajo el try-lock de arriba.
    // AudioEngine::processPhaseAlign() corre ANTES de este callback, así que el
    // hilo de audio entra por aquí sin pasar por ningún otro candado del deck:
    // es la única ruta segura para tocar resamplingSource/stretcher. Exchange()
    // lo consume una vez por bloque, así un bend MIDI no recalcula el resampler
    // por cada mensaje. Se hace antes del early-return de pausa para que el ratio
    // quede correcto también con el transporte parado.
    if (speedApplyPending.exchange(false, std::memory_order_acq_rel))
        applyPlaybackSpeed();

    // P3: el seek se aplica tambien con el transporte en pausa (la aguja, el
    // tiempo y la onda deben moverse al hacer clic o arrastrar sobre la onda).
    if (seekPending.exchange(false))
        applyPendingSeek(seekTargetSec.load());

    if (!playing.load())
    {
        bufferToFill.clearActiveBufferRegion();
        return;
    }

    // F7: la cola de pre-triggering solo avanza con el transporte sonando y
    // respeta el orden de encolado (la cabeza bloquea al resto).
    drainPendingActions();

    // Loop exacto por tramos. Se renderiza hasta el borde del loop, se reancla
    // al inicio y se sigue rellenando el MISMO bloque. Antes se renderizaba el
    // bloque entero y se corregia despues: eso dejaba el cursor en start+exceso
    // y el inicio del loop rotaba ~2,3 ms en cada pasada (se iba de mezcla).
    if (loopActive.load() && ! scratchTouch.load() && bufferingSource != nullptr
        && ! inLoopCorrection && ! seekPending.load())
    {
        const double startSec   = loopStartSeconds.load();
        const double lengthSec  = loopLengthSeconds.load();
        const double deviceRate = currentSampleRate > 0.0 ? currentSampleRate : 44100.0;

        if (lengthSec > 0.0 && lengthSec * deviceRate > 2.0 * (double) bufferToFill.numSamples)
        {
            const double endSec = startSec + lengthSec;
            const int total = bufferToFill.numSamples;
            int written = 0;
            int guard = 0;

            while (written < total && guard++ < 512)
            {
                const double posSec = getPosition();

                if (posSec >= endSec - 0.5 / deviceRate)
                {
                    applyPendingSeek (startSec); // reancla al inicio del loop
                    continue;
                }

                // OJO con las unidades: samplesPerOutput son MUESTRAS DE ARCHIVO
                // por muestra de salida, asi que el numerador va en muestras de
                // archivo (fileSr), no del dispositivo. Con deviceRate, un MP3 de
                // 44,1 kHz en un dispositivo de 48 kHz sobreestimaba el tramo un
                // 8,8 % en cada vuelta: el loop derivaba.
                const double fileSr = origFileSampleRate > 0.0 ? origFileSampleRate : deviceRate;
                const double toEndOut = ((endSec - posSec) * fileSr)
                                            / juce::jmax (0.2, samplesPerOutput);
                const int chunk = juce::jlimit (1, total - written,
                                   juce::jmin (total - written, (int) std::lround (toEndOut)));

                juce::AudioSourceChannelInfo part (bufferToFill.buffer,
                                                   bufferToFill.startSample + written, chunk);
                inLoopCorrection = true;
                getNextAudioBlock (part);
                inLoopCorrection = false;
                written += chunk;

                if (! playing.load())
                {
                    bufferToFill.clearActiveBufferRegion();
                    return;
                }
            }

            return;
        }
    }

    // Scratch v3: pitch sigue a la mano. Adelante = resampler existente con
    // ratio dinámico (barrido de pitch real). Atrás = render invertido real
    // con pitch-tracking. Transiciones con crossfade; transporte congelado.
    if (scratchTouch.load())
    {
        double sr = currentSampleRate > 0.0 ? currentSampleRate : 44100.0;
        // P26: el cursor de BufferingAudioSource vive en muestras de ARCHIVO;
        // las conversiones cursor<->segundos del scratch usan fileSr. El anillo
        // de historial y el avance slip siguen en muestras de dispositivo (sr).
        const double fileSr = origFileSampleRate > 0.0 ? origFileSampleRate : 44100.0;
        double dur = trackDurationSeconds.load();
        int N = bufferToFill.numSamples;
        double rate = (double)scratchVelRevPerSec.load() * 1.8; // audio-sec por sec, con signo

        // Slip (P15): bajo la mano el track sigue a tempo nominal en una
        // posicion virtual; al soltar, retoma donde habria estado.
        if (slipEnabled.load())
        {
            if (!slipActive)
            {
                slipActive = true;
                slipVirtualSec.store(getPosition());
            }
            // B2: pitchPercent se guarda EN PORCENTAJE (AudioEngine.cpp:769-773).
            // Sin /100, un pitch de +8 % pedía ratio 9.0 y el jlimit lo dejaba en
            // 4.0: la posicion virtual avanzaba 4x de mas durante el scratch y al
            // soltar el deck retomaba en otro lugar. Con -8 % hacia el otro
            // extremo (ratio 0.25).
            const double tempoRate = juce::jlimit(0.25, 4.0,
                1.0 + (double) pitchPercent.load() / 100.0);
            slipVirtualSec.store(slipVirtualSec.load() + (double) N / sr / tempoRate);
        }

        // P3: la aguja y el tiempo siguen a la mano tambien durante el scratch.
        // getPosition() descuenta la latencia del stretcher, asi que se repone
        // aqui para que la posicion publicada sea la que se esta oyendo.
        auto publishScratchPos = [&]()
        {
            const double latency = keylock.load() ? stretcher->getLatencySeconds() : 0.0;
            playbackPosSamples.store((juce::int64)((scratchAnchorSec + latency) * fileSr));
        };

        if (!scratchAnchorInit)
        {
            scratchAnchorSec = (double)bufferingSource->getNextReadPosition() / fileSr;
            scratchDir = 0;
            scratchAnchorInit = true;
            scratchTail.clear();
        }

        int dir = (rate > 0.005) ? 1 : ((rate < -0.005) ? -1 : 0);
        if (dir != scratchDir)
        {
            if (dir >= 0)
                bufferingSource->setNextReadPosition((juce::int64)(scratchAnchorSec * fileSr));
            else
                revHead = (double)ringWritePos; // reversa: cabeza = lo último escuchado
            scratchTail.clear();
            scratchDir = dir;
        }

        if (dir == 0)
        {
            bufferToFill.clearActiveBufferRegion(); // mano quieta = vinilo parado
            return;
        }

        if (dir > 0)
        {
            if (keylock.load())
            {
                // Con Key Lock el tempo lo maneja el stretch (pitch intacto).
                stretcher->setTempoRate(juce::jlimit(0.02, 4.0, rate));
                float* dstPtrs[2] = { nullptr, nullptr };
                auto* fwdBuf = bufferToFill.buffer;
                int fwdCh = fwdBuf->getNumChannels();
                for (int ch = 0; ch < juce::jmin(fwdCh, 2); ++ch)
                    dstPtrs[ch] = fwdBuf->getWritePointer(ch, bufferToFill.startSample);
                stretcher->render(bufferingSource.get(), numSrcChannels, dstPtrs, juce::jmin(fwdCh, 2), N);
            }
            else
            {
                // P26: el ratio es muestras-de-entrada/salida; con rateFactor el
                // scratch avanza fileRate/deviceRate muestras por muestra.
                resamplingSource->setResamplingRatio(juce::jlimit(0.02, 4.0, rate * rateFactor.load()));
                resamplingSource->getNextAudioBlock(bufferToFill);
            }
            writeScratchRing(bufferToFill); // lo escuchado queda en historial
            scratchAnchorSec = (double)bufferingSource->getNextReadPosition() / fileSr;
            if (dur > 0.0 && scratchAnchorSec > dur)
                scratchAnchorSec = dur; // tope sin auto-stop
            publishScratchPos();
            prevReadPos = (juce::int64)(scratchAnchorSec * fileSr);
            return;
        }

        // --- Atrás: consumir del anillo de historial (siempre caliente) ---
        double speed = juce::jmin(-rate, 4.0);
        double step = speed * (double)N; // samples de anillo por bloque
        double oldest = (double)ringWritePos - (double)ringValid;
        double avail = revHead - oldest;
        if (avail < 8.0 || N > scratchRingSize / 2)
        {
            bufferToFill.clearActiveBufferRegion(); // sin historial: silencio limpio
            return;
        }
        if (step > avail)
            step = avail; // tope suave al inicio del historial

        auto* outBuf = bufferToFill.buffer;
        int outCh = outBuf->getNumChannels();
        int ringCh = scratchRing.getNumChannels();
        for (int ch = 0; ch < outCh; ++ch)
        {
            int rc = ch % ringCh;
            float* d = outBuf->getWritePointer(ch, bufferToFill.startSample);
            const float* tail = scratchTail.getReadPointer(rc % scratchTail.getNumChannels());
            for (int i = 0; i < N; ++i)
            {
                // Ventana [revHead - step, revHead] recorrida al revés con pitch-tracking
                double p = revHead - ((double)i * step / (double)juce::jmax(1, N - 1));
                float v = readScratchRing(rc, p);
                if (i < scratchXfade)
                {
                    float t = (float)i / (float)scratchXfade;
                    float g = t * t * (3.0f - 2.0f * t);
                    v = tail[i] * (1.0f - g) + v * g;
                }
                d[i] = v;
            }
            float* t = scratchTail.getWritePointer(rc % scratchTail.getNumChannels());
            const float* tailSrc = outBuf->getReadPointer(ch, bufferToFill.startSample + N - scratchXfade);
            for (int i = 0; i < scratchXfade; ++i)
                t[i] = tailSrc[i];
        }

        revHead -= step;
        scratchAnchorSec -= step / sr; // aguja UI sigue a la mano
        if (scratchAnchorSec < 0.0)
            scratchAnchorSec = 0.0;
        bufferingSource->setNextReadPosition((juce::int64)(scratchAnchorSec * fileSr)); // cursor = aguja
        publishScratchPos();
        prevReadPos = (juce::int64)(scratchAnchorSec * fileSr);
        return; // sin loop-wrap ni auto-stop durante el toque
    }

    // Seek seguro: el pendiente ya se aplico al inicio del bloque (tambien en
    // pausa), antes de decidir si hay audio que renderizar.

    // Process audio block from streaming reader.
    // Key Lock ON: tempo por stretch (pitch intacto). OFF: resample clásico.
    const juce::int64 rpBefore = bufferingSource->getNextReadPosition();
    if (keylock.load())
    {
        float* dstPtrs[2] = { nullptr, nullptr };
        auto* outBuf = bufferToFill.buffer;
        int outCh = outBuf->getNumChannels();
        int useCh = juce::jmin(outCh, 2);
        for (int ch = 0; ch < useCh; ++ch)
            dstPtrs[ch] = outBuf->getWritePointer(ch, bufferToFill.startSample);
        stretcher->render(bufferingSource.get(), numSrcChannels, dstPtrs, useCh, bufferToFill.numSamples);
    }
    else
    {
        resamplingSource->getNextAudioBlock(bufferToFill);
    }

    // P22: modo stems — la salida audible es la suma de stems con sus gains
    // (original muteado). La posición de cada stem se deriva del cursor del
    // master: hereda tempo, keylock, loops y seeks sin pipeline propio.
    if (stemsActive.load() && stemsInRam.load())
    {
        auto* outBuf = bufferToFill.buffer;
        const int outCh = juce::jmin(outBuf->getNumChannels(), 2);
        const int N = bufferToFill.numSamples;
        const juce::int64 rpAfter = bufferingSource->getNextReadPosition();
        const double delta = (double)(rpAfter - rpBefore);

        bool canFollow = delta > 0.0 && delta < origFileSampleRate * 8.0 && N > 0;
        if (canFollow)
        {
            const double latencySec = keylock.load() ? stretcher->getLatencySeconds() : 0.0;
            const double startSec = ((double)rpBefore - latencySec * origFileSampleRate) / origFileSampleRate;
            const double stepSec = (delta / origFileSampleRate) / (double)N;

            for (int ch = 0; ch < outCh; ++ch)
            {
                auto* out = outBuf->getWritePointer(ch, bufferToFill.startSample);
                for (int i = 0; i < N; ++i)
                    out[i] = 0.0f; // original fuera
            }

            for (int s = 0; s < 4; ++s)
            {
                const float g = stemGain[(size_t)s].load();
                if (g <= 0.001f)
                    continue;
                const auto& buf = stemBuffers[(size_t)s];
                if (buf.getNumSamples() <= 0)
                    continue;
                const double stemSr = stemSampleRate[(size_t)s] > 0.0 ? stemSampleRate[(size_t)s] : origFileSampleRate;
                const int stemCh = juce::jmin(buf.getNumChannels(), 2);

                for (int ch = 0; ch < outCh; ++ch)
                {
                    auto* out = outBuf->getWritePointer(ch, bufferToFill.startSample);
                    const float* data = buf.getReadPointer(ch % stemCh);
                    const int len = buf.getNumSamples();
                    for (int i = 0; i < N; ++i)
                        out[i] += g * readStemInterp(data, len, (startSec + stepSec * (double)i) * stemSr);
                }
            }
        }
        else
        {
            // Seek/reversa/loop wrap: silencio limpio hasta que el cursor
            // vuelva a avanzar de forma continua.
            for (int ch = 0; ch < outCh; ++ch)
                outBuf->clear(ch, bufferToFill.startSample, N);
        }
    }
    // P25: modo 2-stem en streaming. Misma matemática de cursor que P22; si el
    // tramo del bloque está dentro de la zona separada, la salida es VOC/INST
    // del anillo (original muteado); si no, la mezcla original sigue sonando
    // sin cortes hasta que el worker la cubra (degradación elegante).
    else if (stems2Engaged.load() && stems2Active.load())
    {
        auto* outBuf = bufferToFill.buffer;
        const int outCh = juce::jmin(outBuf->getNumChannels(), 2);
        const int N = bufferToFill.numSamples;
        const juce::int64 rpAfter = bufferingSource->getNextReadPosition();
        const double delta = (double)(rpAfter - rpBefore);

        const bool canFollow = delta > 0.0 && delta < origFileSampleRate * 8.0 && N > 0;
        if (canFollow)
        {
            const double latencySec = keylock.load() ? stretcher->getLatencySeconds() : 0.0;
            const double startSec = ((double)rpBefore - latencySec * origFileSampleRate) / origFileSampleRate;
            const double stepSec = (delta / origFileSampleRate) / (double)N;

            const double begin44 = startSec * 44100.0;
            const double end44 = (startSec + stepSec * (double)(N - 1)) * 44100.0;
            const bool cached = stems2Cached.load();
            const juce::int64 origin = s2Origin44.load();
            const juce::int64 wEnd = s2WriteEnd44.load();
            const juce::int64 cStart = juce::jmax(origin, wEnd - (juce::int64)stems2RingSamples);
            const bool covered = cached
                ? (end44 <= (double)stems2CacheLen44 - 2.0)
                : (begin44 >= (double)(cStart + 1) && end44 <= (double)(wEnd - 2));
            stems2Covered.store(covered);

            if (covered)
            {
                const float gV = stemGain[0].load();
                const float gI = stemGain[1].load();
                if (cached)
                {
                    // Caché completa en RAM: lectura directa a 44.1 kHz.
                    const int cLen = (int)stems2CacheLen44;
                    for (int ch = 0; ch < outCh; ++ch)
                    {
                        auto* out = outBuf->getWritePointer(ch, bufferToFill.startSample);
                        const auto cIdx = (size_t)juce::jmin(ch, 1);
                        const auto* vD = stems2CacheBuf[0].getReadPointer((int)cIdx);
                        const auto* iD = stems2CacheBuf[1].getReadPointer((int)cIdx);
                        for (int i = 0; i < N; ++i)
                        {
                            const double p44 = (startSec + stepSec * (double)i) * 44100.0;
                            out[i] = gV * readStemInterp(vD, cLen, p44)
                                   + gI * readStemInterp(iD, cLen, p44);
                        }
                    }
                }
                else
                {
                    for (int ch = 0; ch < outCh; ++ch)
                    {
                        auto* out = outBuf->getWritePointer(ch, bufferToFill.startSample);
                        for (int i = 0; i < N; ++i)
                        {
                            const double p44 = (startSec + stepSec * (double)i) * 44100.0;
                            out[i] = gV * readStems2Ring(stems2Ring[0], ch, p44, origin)
                                   + gI * readStems2Ring(stems2Ring[1], ch, p44, origin);
                        }
                    }
                }
            }
        }
        else
        {
            stems2Covered.store(false);
        }
    }

    writeScratchRing(bufferToFill); // historial para la reversa del scratch

    // Actualizar posición atómica sin lock para getPosition
    if (bufferingSource != nullptr && currentSampleRate > 0.0)
    {
        auto rp = bufferingSource->getNextReadPosition();
        playbackPosSamples.store(rp);

        if (bufferToFill.numSamples > 0 && ! seekJustApplied)
        {
            const double measured = (double) (rp - rpBefore) / (double) bufferToFill.numSamples;

            // Solo medidas plausibles (un seek o un salto dan valores absurdos).
            if (measured > 0.5 && measured < 2.0)
                samplesPerOutput = measured;
        }

        seekJustApplied = false;

        // Slip (P15): durante loop, la posicion virtual avanza con el delta
        // real del cursor (respeta keylock y resample). Al terminar el loop o
        // el scratch (condicion falsa), retoma en la posicion virtual.
        const bool loopOn = loopActive.load();
        if (!slipEnabled.load())
        {
            slipActive = false; // slip apagado en caliente: descarta la virtual
        }
        else
        {
            if (!slipActive && loopOn)
            {
                slipActive = true;
                slipVirtualSec.store(getPosition());
                prevReadPos = rp;
            }
            if (slipActive)
            {
                const juce::int64 delta = rp - prevReadPos;
                // P26: el delta es en muestras de archivo; el avance virtual es
                // en segundos de pista.
                if (delta > 0 && delta < (juce::int64) origFileSampleRate)
                    slipVirtualSec.store(slipVirtualSec.load()
                                         + (double) delta / origFileSampleRate);
                prevReadPos = rp;

                if (!loopOn)
                {
                    // el loop/scratch termino: retomar donde habria estado
                    slipActive = false;
                    seekPending.store(true);
                    seekTargetSec.store(juce::jlimit(0.0, trackDurationSeconds.load(),
                                                     slipVirtualSec.load()));
                }
            }
        }
    }

    // Fallback para loops mas cortos que un bloque (no se trocean): se pide el
    // seek al inicio y se aplica en el bloque siguiente.
    if (loopActive.load() && ! scratchTouch.load() && bufferingSource != nullptr)
    {
        const double startSec  = loopStartSeconds.load();
        const double lengthSec = loopLengthSeconds.load();

        if (lengthSec > 0.0 && getPosition() >= startSec + lengthSec)
        {
            seekPending.store (true);
            seekTargetSec.store (startSec);
        }
    }
    // Check End of Track
    if (!scratchTouch.load() && trackDurationSeconds.load() > 0.0 && getPosition() >= trackDurationSeconds.load())
    {
        playing.store(false);
        seekPending.store(true);
        seekTargetSec.store(trackDurationSeconds.load());
    }
}

void DeckPlayer::writeScratchRing(const juce::AudioSourceChannelInfo& info)
{
    int N = info.numSamples;
    if (N <= 0 || N > scratchRingSize || info.buffer == nullptr)
        return;
    int chs = juce::jmin(info.buffer->getNumChannels(), scratchRing.getNumChannels());
    int first = juce::jmin(N, scratchRingSize - ringWritePos);
    for (int ch = 0; ch < chs; ++ch)
    {
        const float* s = info.buffer->getReadPointer(ch, info.startSample);
        float* d = scratchRing.getWritePointer(ch);
        std::memcpy(d + ringWritePos, s, sizeof(float) * (size_t)first);
        if (first < N)
            std::memcpy(d, s + first, sizeof(float) * (size_t)(N - first));
    }
    ringWritePos = (ringWritePos + N) % scratchRingSize;
    ringValid = juce::jmin(ringValid + N, scratchRingSize);
}

float DeckPlayer::readScratchRing(int ch, double pos) const
{
    int sz = scratchRingSize;
    double q = pos - std::floor(pos / (double)sz) * (double)sz; // módulo siempre positivo
    int i0 = (int)q;
    int i1 = (i0 + 1 < sz) ? i0 + 1 : 0;
    double fr = q - (double)i0;
    const float* s = scratchRing.getReadPointer(ch);
    return s[i0] + (float)fr * (s[i1] - s[i0]);
}

void DeckPlayer::beginScratch(){
    scratchVelRevPerSec.store(0.0f);
    scratchAnchorInit = false;
    scratchDir = 0;
    scratchTouch.store(true);
}

void DeckPlayer::endScratch()
{
    scratchTouch.store(false);
    scratchVelRevPerSec.store(0.0f);
    updatePlaybackSpeed(); // restaura ratio de pitch
}

void DeckPlayer::play()
{
    if (loaded.load())
    {
        // P84: tras llegar al fin, el cursor queda parked en la duración y el
        // check de fin re-apagaba el transporte. Comportamiento estándar DJ:
        // play desde el final reinicia desde el principio.
        const double dur = trackDurationSeconds.load();
        if (dur > 0.0 && getPosition() >= dur - 1e-4)
            setPosition(0.0);
        playing.store(true);
    }
}

void DeckPlayer::pause()
{
    playing.store(false);
}

void DeckPlayer::stop()
{
    playing.store(false);
    setPosition(0.0);
}

void DeckPlayer::triggerCue()
{
    if (!loaded.load())
        return;

    if (playing.load())
    {
        // Pioneer DJ behavior: If playing, pause and jump to cue point
        pause();
        setPosition(cuePositionSeconds.load());
    }
    else
    {
        // If paused, jump to cue point and preview
        setPosition(cuePositionSeconds.load());
    }
}

void DeckPlayer::setCuePosition()
{
    if (loaded.load())
    {
        cuePositionSeconds.store(getPosition());
    }
}

void DeckPlayer::setPosition(double seconds, bool userInitiated)
{
    if (currentSampleRate <= 0.0)
        return;
    double dur = trackDurationSeconds.load();
    double target = seconds;
    if (dur > 0.0)
        target = juce::jlimit(0.0, dur, target);
    else
        target = juce::jmax(0.0, target);
    if (userInitiated)
    {
        userSeekSerial.fetch_add(1);
        // F7: un seek de la persona invalida lo que estaba pre-cargado.
        clearPendingActions();
    }
    seekTargetSec.store(target);
    seekPending.store(true);

    // P25: un salto fuera de la zona ya separada reinicia el motor ahí (el
    // worker se entera por el par seekGen/target). Dentro de la zona cubierta
    // el anillo ya tiene el audio: no hace falta.
    // Con caché 2-stem en RAM toda la pista está cubierta: sin re-sembrado.
    if (stems2Engaged.load() && !stems2Cached.load())
    {
        const juce::int64 target44 = (juce::int64)(target * 44100.0);
        const juce::int64 wEnd = s2WriteEnd44.load();
        const juce::int64 cStart = juce::jmax(s2Origin44.load(),
                                              wEnd - (juce::int64)stems2RingSamples);
        if (target44 >= wEnd - 2 || target44 < cStart)
        {
            s2SeekTarget44.store(target44);
            s2SeekGen.fetch_add(1);
        }
    }
}

void DeckPlayer::applyPendingSeek(double targetSec)
{
    if (bufferingSource == nullptr || currentSampleRate <= 0.0 || stretcher == nullptr)
        return;

    // El cursor de lectura va a saltar: el avance de este bloque no sirve para
    // medir samplesPerOutput (salia ~0.02 y el tramo del loop se estimaba mal,
    // de ahi que el loop siguiera desplazandose).
    seekJustApplied = true;
    // P26: el cursor vive en muestras de archivo — la conversión usa file-rate.
    double sr = origFileSampleRate > 0.0 ? origFileSampleRate : currentSampleRate;
    double dur = trackDurationSeconds.load();
    double target = targetSec;
    if (dur > 0.0)
        target = juce::jlimit(0.0, dur, target);
    else
        target = juce::jmax(0.0, target);

    // P3: con Key Lock, getPosition() descuenta la latencia del stretcher, asi
    // que el cursor de lectura tiene que compensarla. Sin esto setPosition() y
    // getPosition() no son inversas y cada seek relativo se anula (el
    // controlador de fase queda clavado a la latencia del stretcher).
    if (keylock.load())
        target += stretcher->getLatencySeconds();

    int64_t targetSample = (int64_t)(target * sr);
    targetSample = juce::jmax((int64_t)0, targetSample);
    bufferingSource->setNextReadPosition(targetSample);
    playbackPosSamples.store(targetSample);

    double rate = 1.0;
    if (keylock.load())
    {
        rate = juce::jlimit(0.02, 4.0, (double)1.0f + ((double)pitchPercent.load() / 100.0) + (double)pitchBend.load());
        rate *= rateFactor.load(); // P26: seek() pide el ratio entrada/salida efectivo
    }
    if (stretcher->reanchorWithPreRoll(bufferingSource.get(), targetSample, rate))
    {
    }
    else
    {
        stretcher->reset();
    }
}

bool DeckPlayer::enqueuePendingAction(PendingAction action)
{
    const int tail = pendingTail.load(std::memory_order_relaxed);
    const int next = (tail + 1) % pendingCapacity;
    if (next == pendingHead.load(std::memory_order_acquire))
        return false;

    const int head = pendingHead.load(std::memory_order_acquire);
    action.order = ((tail - head + pendingCapacity) % pendingCapacity) + 1;
    pendingActions[(size_t)tail] = action;
    pendingTail.store(next, std::memory_order_release);
    return true;
}

void DeckPlayer::clearPendingActions()
{
    // A2: aquí la cabeza se SALTA a la cola (no avanza de a uno). El hilo de
    // audio es el único que la avanza incrementalmente, y su drain publica con
    // CAS: si este clear corre a mitad de un drenaje, el CAS falla y la acción
    // obsoleta se descarta en vez de reescribir una cabeza vieja que «resucitaría»
    // un StopAtBoundary o un StemSet de la pista anterior en el bloque siguiente.
    pendingHead.store(pendingTail.load(std::memory_order_acquire), std::memory_order_release);
    stopAtBoundary.store(false);
    startAtBoundary.store(false);
    boundaryStopFired.store(false);
}

int DeckPlayer::getPendingCount() const
{
    const int head = pendingHead.load(std::memory_order_acquire);
    const int tail = pendingTail.load(std::memory_order_acquire);
    return (tail - head + pendingCapacity) % pendingCapacity;
}

void DeckPlayer::setStemGainDeferred(int stemIndex, float gain, double atSec)
{
    PendingAction action;
    action.type = PendingAction::Type::StemSet;
    action.stemIndex = stemIndex;
    action.stemGain = juce::jlimit(0.0f, 1.0f, gain);
    action.targetSec = atSec;
    enqueuePendingAction(action);
}

void DeckPlayer::drainPendingActions()
{
    const double pos = getPosition();
    for (;;)
    {
        const int head = pendingHead.load(std::memory_order_acquire);
        if (head == pendingTail.load(std::memory_order_acquire))
            return;

        const PendingAction& next = pendingActions[(size_t)head];
        if (pos + 1e-6 < next.targetSec)
            return;

        const PendingAction action = next;
        // A2: publicar con CAS. clearPendingActions() salta la cabeza a la cola;
        // si eso ocurre entre la lectura de `head` y esta publicación, un store
        // normal la pisaría con head+1 (valor viejo) y el bucle siguiente vería
        // la cola "no vacía" y ejecutaría la acción de la pista anterior.
        int expected = head;
        if (!pendingHead.compare_exchange_strong(expected, (head + 1) % pendingCapacity,
                                                 std::memory_order_acq_rel,
                                                 std::memory_order_acquire))
            return; // hubo un clear: la cola quedó vacía y esta acción se descarta

        switch (action.type)
        {
            case PendingAction::Type::JumpSection:
                if (action.targetSec > 0.0)
                    setPosition(action.targetSec, false);
                break;
            case PendingAction::Type::LoopSection:
                if (action.endSec > action.targetSec)
                    setLoop(action.targetSec, action.endSec - action.targetSec, true);
                break;
            case PendingAction::Type::StopAtBoundary:
                stopAtBoundary.store(false);
                boundaryStopFired.store(true);
                pause();
                break;
            case PendingAction::Type::StemSet:
                if (action.stemIndex >= 0 && action.stemIndex < 4)
                    stemGain[(size_t)action.stemIndex].store(action.stemGain);
                break;
        }
    }
}

double DeckPlayer::getPosition() const
{
    if (currentSampleRate <= 0.0)
        return 0.0;
    // P26: playbackPosSamples son muestras de archivo; el tiempo es sobre el
    // sample rate del archivo (trackDurationSeconds usa el mismo espacio).
    const double fileSr = origFileSampleRate > 0.0 ? origFileSampleRate : currentSampleRate;
    double pos = (double)playbackPosSamples.load() / fileSr;
    if (keylock.load() && stretcher != nullptr)
        pos -= stretcher->getLatencySeconds();
    if (pos < 0.0) pos = 0.0;
    return pos;
}

double DeckPlayer::getBeatPhase() const
{
    // P28: fase sobre el grid del archivo (file-time), igual que beatInterval.
    double bpm = originalBpm.load();
    if (bpm <= 0.0)
        bpm = getBpm();
    if (bpm <= 0.0) bpm = 120.0;
    double interval = 60.0 / bpm;
    if (interval <= 0.0) interval = 0.5;
    double offset = firstBeatOffsetSeconds.load();
    double pos = getPosition();
    double phase = std::fmod(pos - offset, interval);
    if (phase < 0.0) phase += interval;
    return phase / interval;
}

void DeckPlayer::seekRelative(double deltaSeconds, bool userInitiated)
{
    double cur = getPosition();
    double target = cur + deltaSeconds;
    double maxDur = trackDurationSeconds.load();
    if (maxDur > 0.0)
        target = juce::jlimit(0.0, maxDur, target);
    else
        target = juce::jmax(0.0, target);
    setPosition(target, userInitiated);
}

void DeckPlayer::setPitchPercent(float percent)
{
    float range = pitchRange.load();
    float clamped = juce::jlimit(-range, range, percent);
    pitchClamped.store(std::abs(percent - clamped) > 1e-6f);
    pitchPercent.store(clamped);
    currentBpm.store(originalBpm.load() * (1.0 + (double)clamped / 100.0));
    updatePlaybackSpeed();
}

void DeckPlayer::setPitchBend(float bend)
{
    pitchBend.store(bend);
    updatePlaybackSpeed();
}

void DeckPlayer::updatePlaybackSpeed()
{
    // B1: solo publica el aviso. pitchPercent, pitchBend, keylock,
    // keyShiftSemitones y rateFactor ya son atómicos, así que no hay estado que
    // copiar: lo que cambia es QUÉ hilo aplica el ratio. Este método lo llaman
    // el hilo MIDI (pitch bend, keylock desde la UI) y el hilo de audio
    // (endScratch, phase-align) sin el lock del deck; loadFile() reemplaza
    // resamplingSource bajo ese lock, y desreferenciar el unique_ptr viejo ahí
    // era un uso tras free. El cálculo vive en applyPlaybackSpeed().
    speedApplyPending.store(true, std::memory_order_release);
}

void DeckPlayer::applyPlaybackSpeed()
{
    // B1: requiere `lock` tomado (getNextAudioBlock con try-lock, loadFile y
    // prepareToPlay con lock completo).
    // 0% pitch = ratio 1.0; +8% pitch = ratio 1.08; -8% pitch = ratio 0.92
    float totalSpeed = 1.0f + (pitchPercent.load() / 100.0f) + pitchBend.load();
    totalSpeed = juce::jlimit(0.2f, 2.0f, totalSpeed);

    // P20: Key Shift — factor de transposición (±6 semitonos máx.)
    const int st = keyShiftSemitones.load();
    const double shift = std::pow(2.0, (double)st / 12.0);

    if (keylock.load())
    {
        // Key Lock: el tempo lo maneja el stretch, el resampler queda neutro.
        // La transposición la aplica el stretcher (no altera el tempo).
        stretcher->setTempoRate((double)totalSpeed);
        stretcher->setInputRateFactor(rateFactor.load()); // P26
        // P31: el stretcher corre al rate del dispositivo pero recibe muestras
        // al rate del archivo; inputRateFactor corrige el tempo, no el tono. El
        // tono queda desplazado deviceRate/fileRate y se cancela con un transpose
        // de 12*log2(fileRate/deviceRate) semitonos (= 12*log2(rateFactor)).
        const double ratePitchCorrection = 12.0 * std::log2(rateFactor.load());
        stretcher->setTransposeSemitones((double)st + ratePitchCorrection);
        if (resamplingSource != nullptr)
            resamplingSource->setResamplingRatio(1.0);
    }
    else if (resamplingSource != nullptr)
    {
        // Sin Key Lock la transposición va por resample: cambia pitch y tempo
        // a la vez (comportamiento clásico de giradiscos). P26: el factor
        // file→device corrige el tempo si el archivo no está al rate del device.
        resamplingSource->setResamplingRatio((double)totalSpeed * shift * rateFactor.load());
    }
}

void DeckPlayer::updateRateFactor()
{
    const double dev = currentSampleRate > 0.0 ? currentSampleRate : 44100.0;
    const double file = origFileSampleRate > 0.0 ? origFileSampleRate : 44100.0;
    rateFactor.store(juce::jlimit(0.25, 4.0, file / dev));
}

// ---------------- P22: stems ----------------

void DeckPlayer::publishVocalActivity(std::vector<float>&& activity)
{
    if (activity.size() != (size_t)vocalActivityPoints)
        return;
    // F3: persistir primero; la próxima carga pinta la línea sin recalcular.
    if (currentFile.existsAsFile())
        LibraryCacheManager::getInstance().updateVocalActivity(currentFile, activity, vocalActivityVersion);
    vocalActivity = std::move(activity);
    vocalActivityReady.store(true);
    // F6: la primera voz mejora el cue "4 compases antes".
    recomputeAutoCues();
}

void DeckPlayer::startStemsLoad(const juce::String& dir, int generation)
{
    auto shared = analysis;
    analysisPool().addJob([this, shared, dir, generation]()
    {
        auto isCurrent = [&shared, generation]()
        {
            return shared->alive.load() && shared->generation.load() == generation;
        };

        static const char* names[] = { "vocals.wav", "drums.wav", "bass.wav", "other.wav" };
        std::array<juce::AudioBuffer<float>, 4> bufs;
        std::array<double, 4> srs { 0.0, 0.0, 0.0, 0.0 };

        for (int s = 0; s < 4; ++s)
        {
            if (!isCurrent())
                return;
            auto stemFile = juce::File(dir).getChildFile(names[s]);
            std::unique_ptr<juce::AudioFormatReader> r(formatManager.createReaderFor(stemFile));
            if (r == nullptr || r->lengthInSamples <= 0)
                return;
            srs[(size_t)s] = r->sampleRate;
            bufs[(size_t)s].setSize(2, (int)r->lengthInSamples, false, false, true);
            r->read(&bufs[(size_t)s], 0, (int)r->lengthInSamples, 0, true, true);
        }

        if (!isCurrent())
            return;

        // F3: envolvente de voz a partir del stem vocals, calculada en el
        // worker (no bloquea el hilo de mensajes al publicar).
        auto vocalEnv = vocalActivityFromBuffer(bufs[0]);

        publishIfCurrent(shared, generation, [this, local = std::move(bufs), srs,
                                             vocal = std::move(vocalEnv)]() mutable
        {
            for (int s = 0; s < 4; ++s)
            {
                stemBuffers[s] = std::move(local[(size_t)s]);
                stemSampleRate[s] = srs[(size_t)s];
            }
            stemsInRam.store(true);
            publishVocalActivity(std::move(vocal));
        });
    });
}

bool DeckPlayer::tryAttachStemsIfReady()
{
    if (!loaded.load() || stemsReady.load())
        return false;
    const double durSec = trackDurationSeconds.load();
    if (durSec <= 0.0 || durSec > 900.0)
        return false;
    const auto stemDir = StemSeparationService::stemsDirFor(currentFile);
    if (stemDir.isEmpty())
        return false;
    stemsReady.store(true);
    // P23f + S3: si el 2-stem estaba sonando, su worker ya no sirve (el callback
    // prioriza los 4 stems en RAM). Detenerlo libera CPU y los 14 MB del anillo.
    if (stems2Engaged.load() && !stems2Cached.load())
        stopStems2Worker();
    startStemsLoad(stemDir, analysis->generation.load());
    return true;
}

float DeckPlayer::readStemInterp(const float* data, int length, double pos)
{
    if (pos < 0.0 || pos >= (double)(length - 1))
        return 0.0f;
    const int i0 = (int)pos;
    const float f = (float)(pos - (double)i0);
    return data[i0] * (1.0f - f) + data[i0 + 1] * f;
}

// ---------------- P25: stems 2-stem en streaming ----------------

float DeckPlayer::readStems2Ring(const juce::AudioBuffer<float>& ring, int ch, double pos44,
                                 juce::int64 origin44)
{
    const double n = (double)stems2RingSamples;
    double q = std::fmod(pos44 - (double)origin44, n);
    if (q < 0.0)
        q += n;
    const int i0 = (int)q;
    const int i1 = (i0 + 1 < stems2RingSamples) ? i0 + 1 : 0;
    const float f = (float)(q - (double)i0);
    const float* d = ring.getReadPointer(ch % ring.getNumChannels());
    return d[i0] * (1.0f - f) + d[i1] * f;
}

bool DeckPlayer::loadStems2Cache(const juce::File& cacheDir)
{
    if (cacheDir.getFullPathName().isEmpty())
        return false;
    const char* names[2] = { "vocals.wav", "instrumental.wav" };
    juce::AudioBuffer<float> bufs[2];
    for (int i = 0; i < 2; ++i)
    {
        auto reader = std::unique_ptr<juce::AudioFormatReader>(
            formatManager.createReaderFor(cacheDir.getChildFile(names[i])));
        // El engine emite a 44.1 kHz: la caché escrita por nosotros siempre
        // está a esa tasa. Cualquier desvío invalida la caché.
        if (reader == nullptr || std::abs(reader->sampleRate - 44100.0) > 0.5
            || reader->lengthInSamples < 2 || reader->numChannels < 1)
            return false;
        const auto len = (int)reader->lengthInSamples;
        bufs[i].setSize(2, len, false, false, true);
        bufs[i].clear();
        reader->read(&bufs[i], 0, len, 0, true, true);
        if (reader->numChannels < 2)
            bufs[i].copyFrom(1, 0, bufs[i], 0, 0, len);
    }
    stems2CacheBuf[0] = std::move(bufs[0]);
    stems2CacheBuf[1] = std::move(bufs[1]);
    stems2CacheLen44 = stems2CacheBuf[0].getNumSamples();

    // La caché debe cubrir la duración de la pista. Las escritas antes de
    // corregir el ratio del resampler del worker quedaron ~18 % más largas
    // (contenido comprimido en el tiempo); su firma path+mtime+size no cambia,
    // así que se detectan por duración y se borran para que el streaming
    // corregido las re-escriba.
    const double durSec = trackDurationSeconds.load();
    const double cacheSec = (double)stems2CacheLen44 / 44100.0;
    if (durSec > 1.0 && std::abs(cacheSec - durSec) > 0.5)
    {
        cacheDir.getChildFile("vocals.wav").deleteFile();
        cacheDir.getChildFile("instrumental.wav").deleteFile();
        stems2CacheBuf[0].setSize(2, 0, false, false, true);
        stems2CacheBuf[1].setSize(2, 0, false, false, true);
        stems2CacheLen44 = 0;
        return false;
    }

    // F3: la caché 2-stem trae la voz de esta pista; si la biblioteca aún no
    // tiene la envolvente (caché creada por un build anterior), se calcula
    // una vez aquí. La lectura de los WAV ya bloqueó el hilo más que esto.
    if (!vocalActivityReady.load())
        publishVocalActivity(vocalActivityFromBuffer(stems2CacheBuf[0]));

    stems2Cached.store(true); // publicado al final: el callback ve buffers completos
    return true;
}

bool DeckPlayer::loadStemsModeDefault()
{
    auto file = AudioEngine::getSettingsFile();
    if (file.existsAsFile())
    {
        auto json = juce::JSON::parse(file);
        if (json.isObject() && json.hasProperty("stemsMode"))
            return json["stemsMode"].toString().trim().equalsIgnoreCase("full");
    }
    return false; // Rápido (2-stem en streaming) es el default
}

void DeckPlayer::saveStemsModeDefault(bool precompute4)
{
    auto file = AudioEngine::getSettingsFile();
    juce::var json;
    if (file.existsAsFile())
        json = juce::JSON::parse(file);
    if (!json.isObject())
        json = juce::var(new juce::DynamicObject());
    if (auto* obj = json.getDynamicObject())
        obj->setProperty("stemsMode", precompute4 ? juce::String("full") : juce::String("fast"));
    auto parent = file.getParentDirectory();
    if (!parent.exists())
        parent.createDirectory();
    juce::FileOutputStream out(file);
    if (out.openedOk())
    {
        out.setPosition(0);
        out.truncate();
        out.writeString(juce::JSON::toString(json));
        out.flush();
    }
}

// ---------------- S3 (issue #6): arranque perezoso del worker 2-stem ----------------

bool DeckPlayer::startStems2FromCursor()
{
    if (stems2Engaged.load() || !stems2Capable())
        return false;

    // El worker debe nacer en el cursor: si la pista ya suena, separar desde 0
    // sería trabajo que nunca se escucha.
    const double origRate = origFileSampleRate > 0.0 ? origFileSampleRate : 44100.0;
    const juce::int64 start44 = juce::jmax((juce::int64) 0,
        (juce::int64) (((double) playbackPosSamples.load() / origRate) * 44100.0));

    // Un job viejo (apagado que no drenó, pista anterior) aún pisa los anillos:
    // se lo señala y se lo espera. FUERA del lock: puede tardar hasta 3 s y con
    // el lock tomado el callback de audio no procesa → silencio audible.
    const int epoch = s2AbortSeq.fetch_add(1) + 1;
    if (stems2Pool.getNumJobs() > 0 && !stems2Pool.removeAllJobs(true, 3000))
    {
        juce::Logger::writeToLog("stems2: el worker anterior no liberó el pool");
        return false;
    }

    auto sepReader = std::shared_ptr<juce::AudioFormatReader>(
        formatManager.createReaderFor(currentFile));
    if (sepReader == nullptr)
    {
        // Sin reader no hay streaming: se encola htdemucs como hacía la carga.
        StemSeparationService::getInstance().maybeEnqueue(currentFile);
        return false;
    }

    // Los 14 MB del anillo se asignan y limpian sin lock; bajo lock solo se
    // publican. El RT lee stems2Ring desde getNextAudioBlock (try-lock en :708),
    // así que asignarlos sueltos sería una carrera real.
    juce::AudioBuffer<float> fresh[2];
    for (auto& ring : fresh)
    {
        ring.setSize(2, stems2RingSamples, false, false, true);
        ring.clear();
    }

    {
        const juce::ScopedLock sl(lock);
        for (int i = 0; i < 2; ++i)
            stems2Ring[i] = std::move(fresh[i]);
        // Zona vacía publicada: covered exige begin44 >= cStart+1, y con
        // cStart == wEnd el bloque nunca está cubierto → sigue sonando la mezcla.
        s2Origin44.store(start44);
        s2WriteEnd44.store(start44);
        stems2Covered.store(false);
        stems2Engaged.store(true);
    }

    startStems2Stream(std::move(sepReader), currentFile, start44,
                      analysis != nullptr ? analysis->generation.load() : 0, epoch);
    return true;
}

void DeckPlayer::stopStems2Worker()
{
    if (stems2Cached.load())
        return; // caché completa en RAM: no hay worker que parar
    if (!stems2Engaged.load() && stems2Pool.getNumJobs() == 0)
        return; // ya parado: no hay a quién señalar ni memoria que liberar

    // stems2Quit es de una sola vía (solo lo enciende ~DeckPlayer), así que el
    // corte limpio de este arranque es la época de abort.
    s2AbortSeq.fetch_add(1);

    // Esperar la salida fuera del lock, por el mismo motivo del arranque.
    const bool drained = stems2Pool.removeAllJobs(true, 3000);

    {
        const juce::ScopedLock sl(lock);
        // Bajar engaged primero corta la lectura RT del anillo; si el job sigue
        // vivo (timeout: disco colgado) NO se libera la memoria, porque todavía
        // la pisa. Queda inerte hasta el próximo startStems2FromCursor.
        stems2Engaged.store(false);
        stems2Covered.store(false);
        if (drained)
            for (auto& ring : stems2Ring)
                ring.setSize(2, 0, false, false, true);
    }
}

void DeckPlayer::setStems2Active(bool on)
{
    // S3.7: esto crea un AudioFormatReader, una sesión ONNX y 14 MB de anillos.
    // MidiManager lo llama desde el hilo de MIDI (:808), así que el trabajo se
    // reencuola al message thread; sin instance no hay a quien encolar.
    auto* mm = juce::MessageManager::getInstanceWithoutCreating();
    if (mm == nullptr)
        return;
    if (!mm->isThisTheMessageThread())
    {
        juce::MessageManager::callAsync([this, on]() { setStems2Active(on); });
        return;
    }

    if (!on)
    {
        stems2Active.store(false);
        stopStems2Worker();
        return;
    }

    if (stems2Engaged.load())
    {
        stems2Active.store(true); // ya sea worker vivo o caché en RAM
        return;
    }
    if (isStemsReady() || !stems2Capable())
        return;

    if (startStems2FromCursor())
        stems2Active.store(true);
}

void DeckPlayer::startStems2Stream(std::shared_ptr<juce::AudioFormatReader> reader,
                                   const juce::File& audioFile, juce::int64 startOrigin44,
                                   int generation, int abortSeq)
{
    auto shared = analysis;
    stems2Pool.addJob([this, shared, reader, audioFile, startOrigin44, generation, abortSeq]() mutable
    {
        auto isCurrent = [&shared, generation, abortSeq, this]()
        {
            return shared->alive.load() && shared->generation.load() == generation
                && abortSeq == s2AbortSeq.load();
        };
        if (!isCurrent())
            return;

        // Motor persistente por deck (init ~0.1 s con la conversión CoreML ya
        // cacheada) y tocado solo por este worker: el pool de 1 hilo serializa.
        if (stems2Engine == nullptr)
            stems2Engine = std::make_unique<TwoStemEngine>();
        juce::String err;
        if (!stems2Engine->isInitialised() && !stems2Engine->init(&err))
        {
            // Sin motor no hay streaming: se baja el modo para que el botón no
            // quede encendido sobre un anillo que nadie va a llenar.
            stems2Engaged.store(false);
            stems2Active.store(false);
            stems2Covered.store(false);
            return;
        }
        stems2Engine->reset();

        const double origRate = origFileSampleRate > 0.0 ? origFileSampleRate : 44100.0;
        const juce::int64 totalSrc = reader->lengthInSamples;
        constexpr int kFeed = 16384;                // muestras 44.1k por pasada
        constexpr juce::int64 kAhead44 = 44100 * 8; // ventana de adelanto
        constexpr int kOutCap = kFeed + TwoStemEngine::latencySamples + 4096;

        std::vector<float> inL((size_t)kFeed), inR((size_t)kFeed);
        std::vector<float> oVL((size_t)kOutCap), oVR((size_t)kOutCap),
            oIL((size_t)kOutCap), oIR((size_t)kOutCap);
        juce::AudioBuffer<float> srcBuf(2, kFeed + 8);

        // Lectura del archivo (rate original) con resample lineal a 44.1 kHz
        // solo si hace falta. rd = posición fraccional próxima, en muestras.
        // ratio = muestras de archivo consumidas por muestra de salida a
        // 44.1 kHz (semántica de GenericInterpolator::process): un archivo de
        // 48 kHz consume 1.088 muestras por salida. Invertirlo comprime el
        // stream de stems en el tiempo y detunea toda la pista.
        const bool resample = std::abs(origRate - 44100.0) > 0.5;
        const double ratio = origRate / 44100.0;
        double rd = 0.0;
        juce::int64 winStart = -1;
        juce::int64 winLen = 0;

        auto cursor44 = [&]() -> juce::int64
        {
            return (juce::int64)(((double)playbackPosSamples.load() / origRate) * 44100.0);
        };

        juce::int64 lastSeekGen = s2SeekGen.load();
        // El origen lo fija la carga (0), no playbackPosSamples: leerlo aquí
        // corre una carrera con play() inmediato y siembra en un punto adelantado.
        juce::int64 origin44 = startOrigin44;
        juce::int64 writeEnd44 = origin44;
        rd = (double)origin44 * (origRate / 44100.0);
        s2Origin44.store(origin44);
        s2WriteEnd44.store(writeEnd44);

        // P25 Fase D: escritura de la caché 2-stem. Solo si el stream arranca
        // en 0 y no hay seek: los writers son secuenciales, una re-siembra los
        // invalida. Al cubrir la pista completa se renombra a la caché final.
        const auto cacheDir = StemSeparationService::stems2CacheDirFor(audioFile);
        auto tmpV = cacheDir.getChildFile("vocals.part.wav");
        auto tmpI = cacheDir.getChildFile("instrumental.part.wav");
        juce::WavAudioFormat wavFmt;
        std::unique_ptr<juce::AudioFormatWriter> wV, wI;
        bool cacheDone = stems2CacheDone.load();
        auto killCache = [&]()
        {
            if (!cacheDone)
            {
                wV.reset();
                wI.reset();
                tmpV.deleteFile();
                tmpI.deleteFile();
            }
        };
        if (origin44 == 0 && !cacheDone && cacheDir.createDirectory().wasOk())
        {
            tmpV.deleteFile();
            tmpI.deleteFile();
            wV.reset(wavFmt.createWriterFor(new juce::FileOutputStream(tmpV), 44100.0, 2, 16, {}, 0));
            wI.reset(wavFmt.createWriterFor(new juce::FileOutputStream(tmpI), 44100.0, 2, 16, {}, 0));
            if (wV == nullptr || wI == nullptr)
            {
                wV.reset();
                wI.reset();
            }
        }

        // F3: energía de voz por bucket, acumulada mientras corre el stream.
        // Una re-siembra (seek) invalida lo acumulado: ya no es la pista entera.
        const int vocalPoints = vocalActivityPoints;
        const juce::int64 totalOut44 = (juce::int64)(((double)totalSrc / origRate) * 44100.0);
        bool vocalValid = origin44 == 0 && totalOut44 > 0;
        std::vector<double> vocalSums((size_t)vocalPoints, 0.0);
        std::vector<juce::int64> vocalCounts((size_t)vocalPoints, 0);

        auto fillFeed = [&]() -> int
        {
            if (rd >= (double)(totalSrc - 1))
                return 0;
            if (!resample)
            {
                // jmin con template explícito instanciaría SIMDRegister<int64> en GCC
                // (overload de juce_SIMDRegister_Impl.h) y no compila en Linux.
                const auto toRead = juce::jmin((juce::int64) kFeed, totalSrc - (juce::int64) rd);
                if (toRead <= 0)
                    return 0;
                if (winStart != (juce::int64)rd || winLen < toRead)
                {
                    winStart = (juce::int64)rd;
                    winLen = toRead;
                    srcBuf.setSize(2, (int)toRead, false, false, false);
                    reader->read(&srcBuf, 0, (int)toRead, winStart, true, true);
                }
                std::memcpy(inL.data(), srcBuf.getReadPointer(0), sizeof(float) * (size_t)toRead);
                std::memcpy(inR.data(), srcBuf.getReadPointer(1), sizeof(float) * (size_t)toRead);
                rd += (double)toRead;
                return (int)toRead;
            }
            int n = 0;
            while (n < kFeed && rd < (double)(totalSrc - 1))
            {
                const juce::int64 i0 = (juce::int64)rd;
                if (i0 < winStart || i0 + 1 >= winStart + winLen)
                {
                    winStart = i0;
                    winLen = juce::jmin((juce::int64) 65536, totalSrc - (juce::int64) i0);
                    srcBuf.setSize(2, (int)winLen, false, false, false);
                    reader->read(&srcBuf, 0, (int)winLen, winStart, true, true);
                }
                const float p = (float)(rd - (double)winStart);
                const int j0 = (int)p;
                const float f = p - (float)j0;
                const float* sl = srcBuf.getReadPointer(0);
                const float* srr = srcBuf.getReadPointer(1);
                inL[(size_t)n] = sl[j0] * (1.0f - f) + sl[j0 + 1] * f;
                inR[(size_t)n] = srr[j0] * (1.0f - f) + srr[j0 + 1] * f;
                rd += ratio;
                ++n;
            }
            return n;
        };

        bool flushed = false;
        while (!stems2Quit.load() && isCurrent())
        {
            // Seek fuera de cobertura: reinicia el motor en el destino.
            if (s2SeekGen.load() != lastSeekGen)
            {
                lastSeekGen = s2SeekGen.load();
                killCache(); // writers secuenciales: una re-siembra invalida la caché
                vocalValid = false; // F3: la acumulación de voz ya no cubre la pista
                stems2Engine->reset();
                flushed = false;
                winStart = -1;
                winLen = 0;
                origin44 = s2SeekTarget44.load();
                writeEnd44 = origin44;
                rd = (double)origin44 * (origRate / 44100.0);
                s2Origin44.store(origin44);
                s2WriteEnd44.store(writeEnd44);
            }

            const bool allDone = flushed
                && writeEnd44 >= (juce::int64)(((double)totalSrc / origRate) * 44100.0);
            // Caché completa: los writers cubren [0, fin) → renombrar.
            if (allDone && (wV != nullptr || wI != nullptr))
            {
                wV.reset();
                wI.reset();
                tmpV.moveFileTo(cacheDir.getChildFile("vocals.wav"));
                tmpI.moveFileTo(cacheDir.getChildFile("instrumental.wav"));
                cacheDone = true;
                stems2CacheDone.store(true);
                // F3: la pasada cubrió la pista completa → publicar la
                // envolvente de voz junto con el cierre de la caché.
                if (vocalValid)
                {
                    auto env = finaliseVocalActivity(vocalSums, vocalCounts);
                    if (!env.empty())
                        publishIfCurrent(shared, generation, [this, vocal = std::move(env)]() mutable
                        {
                            publishVocalActivity(std::move(vocal));
                        });
                }
            }
            // El flush se drena siempre (el final de pista puede quedar sin
            // cubrir si el adelanto supera la ventana); el feed respeta la
            // ventana de adelanto.
            if (allDone || (!flushed && writeEnd44 - cursor44() >= kAhead44))
            {
                juce::Thread::sleep(25);
                continue;
            }

            int n = 0;
            if (!flushed)
            {
                n = fillFeed();
                if (n <= 0)
                    flushed = true;
            }

            int emitted = 0;
            if (n > 0)
                emitted = stems2Engine->process(inL.data(), inR.data(), n,
                                                oVL.data(), oVR.data(), oIL.data(), oIR.data(), kOutCap);
            else if (flushed)
                emitted = stems2Engine->flush(oVL.data(), oVR.data(), oIL.data(), oIR.data(), kOutCap);

            if (emitted > 0)
            {
                const int ringN = stems2RingSamples;
                const int idx = (int)(((writeEnd44 - origin44) % ringN + ringN) % ringN);
                const int first = juce::jmin(emitted, ringN - idx);
                auto* vL = stems2Ring[0].getWritePointer(0);
                auto* vR = stems2Ring[0].getWritePointer(1);
                auto* iL = stems2Ring[1].getWritePointer(0);
                auto* iR = stems2Ring[1].getWritePointer(1);
                std::memcpy(vL + idx, oVL.data(), sizeof(float) * (size_t)first);
                std::memcpy(vR + idx, oVR.data(), sizeof(float) * (size_t)first);
                std::memcpy(iL + idx, oIL.data(), sizeof(float) * (size_t)first);
                std::memcpy(iR + idx, oIR.data(), sizeof(float) * (size_t)first);
                if (first < emitted)
                {
                    const int rest = emitted - first;
                    std::memcpy(vL, oVL.data() + first, sizeof(float) * (size_t)rest);
                    std::memcpy(vR, oVR.data() + first, sizeof(float) * (size_t)rest);
                    std::memcpy(iL, oIL.data() + first, sizeof(float) * (size_t)rest);
                    std::memcpy(iR, oIR.data() + first, sizeof(float) * (size_t)rest);
                }
                if (wV != nullptr)
                {
                    const float* vc[2] = { oVL.data(), oVR.data() };
                    wV->writeFromFloatArrays(vc, 2, emitted);
                }
                if (wI != nullptr)
                {
                    const float* ic[2] = { oIL.data(), oIR.data() };
                    wI->writeFromFloatArrays(ic, 2, emitted);
                }
                if (vocalValid)
                {
                    int consumed = 0;
                    while (consumed < emitted)
                    {
                        const juce::int64 pos = writeEnd44 + consumed;
                        const int bucket = juce::jlimit(0, vocalPoints - 1,
                            (int)((pos * (juce::int64)vocalPoints) / totalOut44));
                        const juce::int64 bucketEnd = ((juce::int64)(bucket + 1) * totalOut44) / vocalPoints;
                        int chunk = (int)juce::jmin((juce::int64)(emitted - consumed), bucketEnd - pos);
                        if (chunk <= 0)
                            chunk = emitted - consumed;
                        const float* vl = oVL.data() + consumed;
                        const float* vr = oVR.data() + consumed;
                        double sum = 0.0;
                        for (int i = 0; i < chunk; ++i)
                            sum += (double)vl[i] * (double)vl[i] + (double)vr[i] * (double)vr[i];
                        vocalSums[(size_t)bucket] += sum;
                        vocalCounts[(size_t)bucket] += 2 * (juce::int64)chunk;
                        consumed += chunk;
                    }
                }
                if (!isCurrent())
                {
                    killCache();
                    return;
                }
                writeEnd44 += emitted;
                s2WriteEnd44.store(writeEnd44); // publicar DESPUÉS de escribir
            }
        }
        killCache();
    });
}

void DeckPlayer::setHotCue(int index, double positionSeconds)
{
    if (index >= 0 && index < numHotCues)
    {
        // P28: cuantizar al beat más cercano del grid del archivo si hay BPM.
        // Si no hay BPM (currentBpm/originalBpm en 0) la posición queda cruda.
        if (originalBpm.load() > 0.0)
        {
            positionSeconds = quantizedBeatPos(positionSeconds, getFirstBeatOffset(),
                                               60.0 / originalBpm.load(), 0.0);
            positionSeconds = juce::jlimit(0.0, juce::jmax(0.0, getLengthInSeconds()),
                                           positionSeconds);
        }
        auto uIdx = static_cast<size_t>(index);
        hotCues[uIdx].store(positionSeconds);
        hotCuesActive[uIdx].store(true);
        hotCueLabels[uIdx].clear();
        // F6: guardar un cue manual desactiva Magic (el usuario toma control).
        if (magicOn.exchange(false))
            persistAutoCues();
    }
}

void DeckPlayer::jumpToHotCue(int index)
{
    if (index >= 0 && index < numHotCues)
    {
        const double position = getHotCue(index);
        if (hasHotCue(index) && position > 0.0)
        {
            setPosition(position);
            play();
        }
    }
}

void DeckPlayer::clearHotCue(int index)
{
    if (index >= 0 && index < numHotCues)
    {
        auto uIdx = static_cast<size_t>(index);
        hotCuesActive[uIdx].store(false);
        hotCueLabels[uIdx].clear();
        // F6: borrar un cue manual también desactiva Magic.
        if (magicOn.exchange(false))
            persistAutoCues();
    }
}

void DeckPlayer::setHotCueLabel(int index, const juce::String& label)
{
    if (index >= 0 && index < numHotCues)
        hotCueLabels[static_cast<size_t>(index)] = label;
}

juce::String DeckPlayer::getHotCueLabel(int index) const
{
    if (index < 0 || index >= numHotCues)
        return {};
    return hotCueLabels[static_cast<size_t>(index)];
}

bool DeckPlayer::hasHotCue(int index) const
{
    return index >= 0 && index < numHotCues && getHotCue(index) > 0.0;
}

double DeckPlayer::getHotCue(int index) const
{
    if (index < 0 || index >= numHotCues)
        return 0.0;

    const auto uIdx = static_cast<size_t>(index);
    // F6: con Magic activo manda el preset; los slots sin preset caen al cue
    // manual del usuario (comportamiento acumulativo, no destructivo).
    if (magicOn.load() && autoCuesReady.load())
    {
        const double magic = autoCues[uIdx].load();
        if (magic > 0.0)
            return magic;
    }

    return hotCuesActive[uIdx].load() ? hotCues[uIdx].load() : 0.0;
}

void DeckPlayer::setMagicCuesEnabled(bool enabled)
{
    magicOn.store(enabled);
    persistAutoCues();
}

void DeckPlayer::recomputeAutoCues()
{
    // F6 (v2, estilo djay): reglas sobre anclas estructurales y cuantizadas al
    // compas. Slots: 0 Intro, 1 primer vocal (lead-in), 2 Buildup, 3 Drop/Chorus,
    // 4 Interlude (Bridge), 5 Outro, 6 Mix Out (16 compases antes del final),
    // 7 ultimos 8 compases. Cada regla cae a la siguiente opcion si no hay ancla.
    std::array<double, numHotCues> cues {};
    const double duration = getLengthInSeconds();

    if (!sections.empty() && duration > 0.0)
    {
        double bpm = getOriginalBpm();
        if (bpm <= 20.0) bpm = sectionsBpm;
        if (bpm <= 20.0) bpm = 120.0;
        const double barSec = 4.0 * 60.0 / bpm;
        const double offset = getFirstBeatOffset();

        auto snapBar = [&] (double t) -> double
        {
            if (barSec <= 0.0) return t;
            const double k = std::round ((t - offset) / barSec);
            double out = offset + k * barSec;
            if (out < 0.0) out += barSec * std::ceil ((-out) / barSec);
            return juce::jlimit (0.0, juce::jmax (0.0, duration - 0.01), out);
        };

        const TrackSection* intro = nullptr;
        const TrackSection* buildup = nullptr;
        const TrackSection* drop = nullptr;
        const TrackSection* chorus = nullptr;
        const TrackSection* bridge = nullptr;
        const TrackSection* outro = nullptr;
        const TrackSection* verse = nullptr;
        for (const auto& s : sections)
        {
            if (s.type == SectionType::Intro && intro == nullptr)         intro = &s;
            else if (s.type == SectionType::Buildup && buildup == nullptr) buildup = &s;
            else if (s.type == SectionType::Drop && drop == nullptr)      drop = &s;
            else if (s.type == SectionType::Chorus && chorus == nullptr)  chorus = &s;
            else if (s.type == SectionType::Bridge && bridge == nullptr)  bridge = &s;
            else if (s.type == SectionType::Outro && outro == nullptr)    outro = &s;
            else if (s.type == SectionType::Verse && verse == nullptr)    verse = &s;
        }

        // 0. Intro: inicio de la seccion Intro (o de la primera seccion).
        cues[0] = snapBar (intro != nullptr ? intro->startSec : sections.front().startSec);

        // 1. Primer vocal (lead-in): primeras dos muestras seguidas con voz, o
        //    si no hay envolvente vocal, el primer verso / estribillo.
        double voiceStart = -1.0;
        if (vocalActivityReady.load() && vocalActivity.size() >= 8)
        {
            for (size_t i = 0; i + 1 < vocalActivity.size(); ++i)
            {
                if (vocalActivity[i] > 0.25f && vocalActivity[i + 1] > 0.25f)
                {
                    voiceStart = (double) i * duration / (double) vocalActivity.size();
                    break;
                }
            }
        }
        if (voiceStart < 0.0 && verse != nullptr) voiceStart = verse->startSec;
        if (voiceStart < 0.0 && chorus != nullptr) voiceStart = chorus->startSec;
        if (voiceStart >= 0.0) cues[1] = snapBar (voiceStart);

        // 2. Buildup -> Drop -> Chorus.
        if (buildup != nullptr) cues[2] = snapBar (buildup->startSec);
        else if (drop != nullptr) cues[2] = snapBar (drop->startSec);
        else if (chorus != nullptr) cues[2] = snapBar (chorus->startSec);

        // 3. Drop -> Chorus.
        if (drop != nullptr) cues[3] = snapBar (drop->startSec);
        else if (chorus != nullptr) cues[3] = snapBar (chorus->startSec);

        // 4. Interlude (Bridge).
        if (bridge != nullptr) cues[4] = snapBar (bridge->startSec);

        // 5. Outro: primera seccion de Outro, o el inicio de la ultima seccion.
        if (outro != nullptr) cues[5] = snapBar (outro->startSec);
        else cues[5] = snapBar (sections.back().startSec);

        // 6. Mix Out: 16 compases antes del final.
        cues[6] = snapBar (duration - 16.0 * barSec);

        // 7. Ultimos 8 compases.
        cues[7] = snapBar (duration - 8.0 * barSec);
    }

    // Dedupe: no repetir el mismo punto en dos pads (p. ej. sin Buildup,
    // drop y chorus caen al mismo sitio). El punto 0 queda como pad vacio.
    std::array<double, numHotCues> finalCues {};
    bool any = false;
    for (size_t i = 0; i < autoCues.size(); ++i)
    {
        double c = (cues[i] > 0.0 && cues[i] < duration) ? cues[i] : 0.0;
        if (c > 0.0)
        {
            for (size_t j = 0; j < i; ++j)
            {
                if (finalCues[j] > 0.0 && std::abs (finalCues[j] - c) < 0.05)
                {
                    c = 0.0;
                    break;
                }
            }
        }
        finalCues[i] = c;
        autoCues[i].store(c);
        any = any || c > 0.0;
    }
    autoCuesReady.store(any);
    persistAutoCues();
}
void DeckPlayer::persistAutoCues()
{
    if (!currentFile.existsAsFile())
        return;

    std::array<double, numHotCues> cues {};
    for (size_t i = 0; i < autoCues.size(); ++i)
        cues[i] = autoCues[i].load();

    LibraryCacheManager::getInstance().updateAutoCues(currentFile, cues, autoCuesVersion, magicOn.load());
}

void DeckPlayer::setLoop(double startSeconds, double lengthSeconds, bool enabled)
{
    // Una longitud <= 0 haria que la comprobacion de fin de loop
    // (currentPos >= start + length) fuese siempre cierta y el deck re-seekearia
    // en cada bloque. Se rechaza el loop y se desactiva.
    if (lengthSeconds <= 0.0 || startSeconds < 0.0)
    {
        loopActive.store(false);
        return;
    }

    // Cuantizacion del INICIO del loop a la rejilla: si se pulsa el loop unas
    // decimas tarde, el loop nacia desplazado y habia que adelantarlo a mano en
    // cada pista. Se ajusta al beat mas cercano cuando hay grid fiable.
    double start = startSeconds;
    const double bpm = originalBpm.load();
    if (enabled && bpm > 30.0 && trackDurationSeconds.load() > 0.0)
    {
        const double beat = 60.0 / bpm;
        const double gridOffset = firstBeatOffsetSeconds.load();
        const double k = std::round((start - gridOffset) / beat);
        const double snapped = gridOffset + k * beat;

        // Solo si el ajuste es pequeno (menos de 1/4 de beat): una pulsacion
        // tardia. Asi no se mueve un loop puesto a proposito fuera del grid.
        if (std::abs(snapped - start) <= beat * 0.25 && snapped >= 0.0)
            start = snapped;
    }

    loopStartSeconds.store(start);
    loopLengthSeconds.store(lengthSeconds);
    loopActive.store(enabled);
}

void DeckPlayer::exitLoop()
{
    loopActive.store(false);
}

void DeckPlayer::phraseLoop()
{
    if (!isLoaded() || !hasSections())
        return;

    const int index = sectionIndexAt(getPosition());
    if (index < 0)
        return;

    const auto& section = sections[static_cast<size_t>(index)];
    const double start = loopStartSeconds.load();
    const double length = loopLengthSeconds.load();

    // Toggle: si el loop activo cae dentro de esta sección, se suelta.
    if (loopActive.load()
        && start >= section.startSec - 0.01
        && start + length <= section.endSec + 0.01)
    {
        exitLoop();
        return;
    }

    setLoop(section.startSec, section.endSec - section.startSec, true);
}

void DeckPlayer::phraseJump(int direction)
{
    if (direction == 0 || !isLoaded() || !hasSections())
        return;

    const int index = sectionIndexAt(getPosition());
    if (index < 0)
        return;

    const int target = index + (direction < 0 ? -1 : 1);
    if (target < 0 || target >= static_cast<int>(sections.size()))
        return;

    setPosition(sections[static_cast<size_t>(target)].startSec);
}

double DeckPlayer::quantizedBeatPos(double pos, double firstBeat, double interval, double beats)
{
    if (interval <= 0.0)
        return pos;
    const double idx = std::round((pos - firstBeat) / interval) + beats;
    return firstBeat + idx * interval;
}

double DeckPlayer::rollStartFor(double pos, double firstBeat, double interval, double beats)
{
    const double length = beats * interval;
    if (length <= 0.0)
        return pos;
    const double k = std::floor((pos - firstBeat) / length);
    return firstBeat + k * length;
}

double DeckPlayer::beatInterval() const
{
    // P28: el grid describe el ARCHIVO y las posiciones están en tiempo de
    // archivo (P26), así que el intervalo debe ser file-time (originalBpm),
    // no el BPM ajustado por pitch — con pitch ≠ 0 beat jump / roll derivaban.
    double bpm = originalBpm.load();
    if (bpm <= 0.0)
        bpm = currentBpm.load();
    if (bpm <= 0.0)
        bpm = 120.0;
    return 60.0 / bpm;
}

void DeckPlayer::jumpBeats(double beats)
{
    const double interval = beatInterval();
    if (interval <= 0.0)
        return;
    setPosition(quantizedBeatPos(getPosition(), getFirstBeatOffset(), interval, beats), true);
}

void DeckPlayer::startLoopRoll(double beats)
{
    const double interval = beatInterval();
    if (interval <= 0.0 || beats <= 0.0)
        return;
    const double start = juce::jmax(0.0, rollStartFor(getPosition(), getFirstBeatOffset(),
                                                      interval, beats));
    setLoop(start, beats * interval, true);
}

void DeckPlayer::releaseLoopRoll()
{
    if (!loopActive.load())
        return;
    const double end = loopStartSeconds.load() + loopLengthSeconds.load();
    loopActive.store(false);
    if (!slipEnabled.load())
        setPosition(end, false); // sin slip: continuar desde el fin del loop
    // con slip: el hilo de audio desengancha y retoma en la posicion virtual
}

void DeckPlayer::setReplayGainDb(double db)
{
    const double clamped = juce::jlimit(-15.0, 15.0, db);
    replayGainLinear.store((float) std::pow(10.0, clamped / 20.0));
}

void DeckPlayer::setGridBpm(double bpm)
{
    const double clamped = juce::jlimit(40.0, 250.0, bpm);
    gridBpmOverride.store(clamped);
    originalBpm.store(clamped);
    currentBpm.store(clamped * (1.0 + (double)pitchPercent.load() / 100.0));
    if (detectedBpm.load() > 0.0) startSectionAnalysis();
}

void DeckPlayer::setFirstBeatOffset(double seconds)
{
    const double dur = juce::jmax(0.0, trackDurationSeconds.load());
    const double clamped = juce::jlimit(0.0, dur, seconds);
    gridOffsetOverride.store(clamped);
    firstBeatOffsetSeconds.store(clamped);
    if (detectedBpm.load() > 0.0) startSectionAnalysis();
}

void DeckPlayer::resetGrid()
{
    gridBpmOverride.store(0.0);
    gridOffsetOverride.store(-1.0);
    const double bpm = detectedBpm.load();
    originalBpm.store(bpm);
    currentBpm.store(bpm * (1.0 + (double)pitchPercent.load() / 100.0));
    firstBeatOffsetSeconds.store(detectedOffsetSeconds.load());
    if (bpm > 0.0) startSectionAnalysis();
}

juce::String DeckPlayer::getTrackTitle() const
{
    const juce::ScopedLock sl(lock);
    return trackTitle;
}

juce::String DeckPlayer::getTrackArtist() const
{
    const juce::ScopedLock sl(lock);
    return trackArtist;
}

juce::String DeckPlayer::getTrackKey() const
{
    const juce::ScopedLock sl(lock);
    return trackKey;
}

juce::String DeckPlayer::getTrackCamelot() const
{
    const juce::ScopedLock sl(lock);
    return trackCamelot;
}

juce::Colour DeckPlayer::getTrackKeyColour() const
{
    const juce::ScopedLock sl(lock);
    return KeyDetector::getCamelotColour(trackKey);
}

int DeckPlayer::keySectionIndexAt(double seconds) const
{
    if (keySections.empty() || !std::isfinite(seconds)
        || seconds < keySections.front().startSec || seconds > keySections.back().endSec)
        return -1;
    const auto it = std::upper_bound(keySections.begin(), keySections.end(), seconds,
                                     [](double sec, const KeySectionResult& section) { return sec < section.startSec; });
    return static_cast<int>(std::distance(keySections.begin(), it)) - 1;
}

juce::String DeckPlayer::getDisplayKey() const
{
    const int index = keySectionIndexAt(getPosition());
    if (index >= 0)
        return keyLabel(keySections[static_cast<size_t>(index)].key);
    const juce::ScopedLock sl(lock);
    return trackKey;
}

juce::String DeckPlayer::getDisplayCamelot() const
{
    const int index = keySectionIndexAt(getPosition());
    if (index >= 0)
        return keySections[static_cast<size_t>(index)].key.camelot;
    const juce::ScopedLock sl(lock);
    return trackCamelot;
}

juce::Colour DeckPlayer::getDisplayKeyColour() const
{
    return KeyDetector::getCamelotColour(getDisplayCamelot());
}

bool DeckPlayer::isKeyModulating() const
{
    if (!keySectionsReady.load() || dominantKeySection < 0) return false;
    const int index = keySectionIndexAt(getPosition());
    if (index < 0 || index == dominantKeySection) return false;
    const auto& current = keySections[static_cast<size_t>(index)].key;
    const auto& dominant = keySections[static_cast<size_t>(dominantKeySection)].key;
    return current.camelot != dominant.camelot;
}

juce::String DeckPlayer::getDominantKey() const
{
    if (dominantKeySection < 0 || dominantKeySection >= static_cast<int>(keySections.size()))
        return {};
    return keyLabel(keySections[static_cast<size_t>(dominantKeySection)].key);
}

void DeckPlayer::computeQuickOverview(juce::AudioFormatReader* reader, size_t numPoints,
                                     std::vector<float>& low, std::vector<float>& mid,
                                     std::vector<float>& high)
{
    // Overview rápido: ventanas cortas repartidas por la pista. Coste
    // proporcional a numPoints (2000 lecturas de ~21 ms a 48 kHz), no a la
    // duración total: sirve para pintar algo real mientras llega el completo.
    low.assign(numPoints, 0.0f);
    mid.assign(numPoints, 0.0f);
    high.assign(numPoints, 0.0f);

    if (reader == nullptr || reader->lengthInSamples <= 0 || numPoints == 0)
        return;

    const int64_t totalSamples = reader->lengthInSamples;
    const int numCh = juce::jmax(1, (int)reader->numChannels);
    const int window = (int)juce::jmin<int64_t>(1024, totalSamples);
    if (window <= 0)
        return;

    juce::AudioBuffer<float> windowBuf(numCh, window);

    for (size_t p = 0; p < numPoints; ++p)
    {
        const int64_t pos = (int64_t)((double)p / (double)numPoints * (double)totalSamples);
        const int n = (int)juce::jmin<int64_t>((int64_t)window, totalSamples - pos);
        if (n <= 0 || !reader->read(&windowBuf, 0, n, pos, true, true))
            break;

        const float* left = windowBuf.getReadPointer(0);
        const float* right = (numCh > 1) ? windowBuf.getReadPointer(1) : nullptr;

        double peak = 0.0, sum = 0.0;
        for (int i = 0; i < n; ++i)
        {
            double v = std::abs((double)left[i]);
            if (right != nullptr)
                v = (v + std::abs((double)right[i])) * 0.5;
            peak = juce::jmax(peak, v);
            sum += v;
        }
        const double avg = sum / (double)n;

        // Misma matemática de bandas que el overview completo.
        low[p]  = (float)juce::jlimit(0.0, 1.0, peak * 0.95);
        mid[p]  = (float)juce::jlimit(0.0, 1.0, avg * 1.5);
        high[p] = (float)juce::jlimit(0.0, 1.0, (peak - avg) * 1.25);
    }

    normaliseBand(low);
    normaliseBand(mid);
    normaliseBand(high);
}

void DeckPlayer::computeFullOverview(juce::AudioFormatReader* reader, size_t numPoints,
                                     std::vector<float>& low, std::vector<float>& mid,
                                     std::vector<float>& high)
{
    // Alta resolución para el vertical con zoom (8000 pts ≈ 100 KB).
    // Una sola pasada secuencial: sin seeks dispersos, óptimo en MP3.
    low.assign(numPoints, 0.0f);
    mid.assign(numPoints, 0.0f);
    high.assign(numPoints, 0.0f);

    if (reader == nullptr || reader->lengthInSamples <= 0 || numPoints == 0)
        return;

    int64_t totalSamples = reader->lengthInSamples;
    const int numCh = juce::jmax(1, (int)reader->numChannels);

    std::vector<double> ptPeak(numPoints, 0.0);
    std::vector<double> ptSum(numPoints, 0.0);
    std::vector<int64_t> ptCount(numPoints, 0);

    const int chunkSize = 65536;
    juce::AudioBuffer<float> chunkBuf(numCh, chunkSize);
    int64_t pos = 0;
    const double invTotalSamples = (totalSamples > 0) ? ((double)numPoints / (double)totalSamples) : 0.0;

    while (pos < totalSamples)
    {
        int n = (int)juce::jmin<int64_t>((int64_t)chunkSize, totalSamples - pos);
        if (!reader->read(&chunkBuf, 0, n, pos, true, true))
            break;

        const float* left = chunkBuf.getReadPointer(0);
        const float* right = (numCh > 1) ? chunkBuf.getReadPointer(1) : nullptr;

        for (int i = 0; i < n; ++i)
        {
            float v = std::abs(left[i]);
            if (right != nullptr)
                v = (v + std::abs(right[i])) * 0.5f;

            size_t p = static_cast<size_t>(static_cast<double>(pos + i) * invTotalSamples);
            if (p >= numPoints) p = numPoints - 1;

            if ((double)v > ptPeak[p]) ptPeak[p] = (double)v;
            ptSum[p] += (double)v;
            ptCount[p]++;
        }
        pos += n;
    }

    for (size_t p = 0; p < numPoints; ++p)
    {
        float peak = (float)ptPeak[p];
        float avg = ptCount[p] > 0 ? (float)(ptSum[p] / (double)ptCount[p]) : 0.0f;
        low[p]  = juce::jlimit(0.0f, 1.0f, peak * 0.95f);
        mid[p]  = juce::jlimit(0.0f, 1.0f, avg * 1.5f);
        high[p] = juce::jlimit(0.0f, 1.0f, (peak - avg) * 1.25f);
    }

    normaliseBand(low);
    normaliseBand(mid);
    normaliseBand(high);
}



