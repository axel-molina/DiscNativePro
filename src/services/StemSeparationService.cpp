#include "StemSeparationService.h"
#include "TwoStemEngine.h"
#include "LibraryCacheManager.h"
#include "OnnxStemEngine.h"

#include <juce_audio_formats/juce_audio_formats.h>
#include <juce_events/juce_events.h>

std::atomic<int> StemSeparationService::modelAvailable { 0 };

StemSeparationService& StemSeparationService::getInstance()
{
    static StemSeparationService instance;
    return instance;
}

StemSeparationService::StemSeparationService()
    : juce::Thread("StemSeparation"), engine(std::make_unique<OnnxStemEngine>())
{
    startThread(juce::Thread::Priority::low);
}

StemSeparationService::~StemSeparationService()
{
    stopThread(3000);
}

juce::File StemSeparationService::stemsRoot()
{
    // En Windows la ruta era la de macOS ("Application Support"), que crea una
    // carpeta rara dentro de Roaming y hacia que createDirectory() fallara: no
    // se escribia ninguna cache. Cada plataforma usa su convencion.
#if JUCE_MAC
    auto dir = juce::File::getSpecialLocation (juce::File::userApplicationDataDirectory)
                   .getChildFile ("Application Support/DiscNativePro/stems");
#else
    auto dir = juce::File::getSpecialLocation (juce::File::userApplicationDataDirectory)
                   .getChildFile ("DiscNativePro/stems");
#endif
    dir.createDirectory();
    return dir;
}

juce::String StemSeparationService::signatureFor(const juce::File& audioFile)
{
    const auto canonical = audioFile.getFullPathName();
    const auto modTime = audioFile.getLastModificationTime().toMilliseconds();
    const auto size = audioFile.getSize();
    return juce::String::toHexString(canonical.hashCode64()) + "-"
         + juce::String(modTime) + "-" + juce::String(size);
}

juce::String StemSeparationService::stemsDirFor(const juce::File& audioFile)
{
    if (!audioFile.existsAsFile())
        return {};
    auto dir = stemsRoot().getChildFile(signatureFor(audioFile));
    static const char* names[] = { "vocals.wav", "drums.wav", "bass.wav", "other.wav" };
    for (auto* n : names)
        if (!dir.getChildFile(n).existsAsFile())
            return {};
    return dir.getFullPathName();
}

juce::File StemSeparationService::stems2CacheDirFor(const juce::File& audioFile)
{
    return stemsRoot().getParentDirectory().getChildFile("stems2")
               .getChildFile(signatureFor(audioFile));
}

juce::File StemSeparationService::stems2DirFor(const juce::File& audioFile)
{
    if (!audioFile.existsAsFile())
        return {};
    auto dir = stems2CacheDirFor(audioFile);
    if (!dir.getChildFile("vocals.wav").existsAsFile()
        || !dir.getChildFile("instrumental.wav").existsAsFile())
        return {};
    return dir;
}

bool StemSeparationService::isModelAvailable()
{
    int expected = 0;
    if (modelAvailable.compare_exchange_strong(expected, -1))
        modelAvailable.store(OnnxStemEngine::isModelAvailable() ? 1 : 2);

    while (modelAvailable.load() == -1)
        juce::Thread::sleep(10);
    return modelAvailable.load() == 1;
}

void StemSeparationService::resetModelAvailabilityCache()
{
    int expected = modelAvailable.load();
    while (expected != 0)
    {
        if (expected == -1)
        {
            juce::Thread::sleep(1);
            expected = modelAvailable.load();
        }
        else if (modelAvailable.compare_exchange_strong(expected, 0))
            return;
    }
}

juce::File StemSeparationService::modelFile()
{
    static const juce::String name = "htdemucs_fp32.onnx";
    // Misma prioridad que OnnxStemEngine::modelFile(): bundle → exe → app support.
    return OnnxStemEngine::modelFile();
}

void StemSeparationService::downloadModelIfMissingAsync(
    const juce::String& url,
    const juce::String& name,
    juce::int64 expectedBytes,
    std::function<void(bool, const juce::String&)> onComplete)
{
    if (url.isEmpty())
    {
        if (onComplete)
            juce::MessageManager::callAsync([onComplete]() { onComplete(false, "URL de descarga vacía."); });
        return;
    }

    juce::Thread::launch([url, name, expectedBytes, onComplete]()
    {
        const auto destDir = juce::File::getSpecialLocation(juce::File::userApplicationDataDirectory)
#if JUCE_MAC
                                 .getChildFile("Application Support/DiscNativePro/models");
#else
                                 .getChildFile("DiscNativePro/models");
#endif
        destDir.createDirectory();
        auto target = destDir.getChildFile(name);

        if (target.existsAsFile() && target.getSize() == expectedBytes)
        {
            resetModelAvailabilityCache();
            if (onComplete)
                juce::MessageManager::callAsync([onComplete]() { onComplete(true, {}); });
            return;
        }

        juce::TemporaryFile download(target);

        juce::URL dlUrl(url);
        std::unique_ptr<juce::InputStream> stream(dlUrl.createInputStream(
            juce::URL::InputStreamOptions(juce::URL::ParameterHandling::inAddress)
                .withConnectionTimeoutMs(20000)
                .withNumRedirectsToFollow(10)
                .withExtraHeaders("User-Agent: DiscNativePro-ModelDownloader\r\n"
                                  "Accept: application/octet-stream\r\n")));

        if (stream == nullptr)
        {
            if (onComplete)
                juce::MessageManager::callAsync([onComplete]() { onComplete(false, "No se pudo conectar al servidor de descargas."); });
            return;
        }

        std::unique_ptr<juce::FileOutputStream> out(download.getFile().createOutputStream());
        if (out == nullptr || !out->openedOk())
        {
            if (onComplete)
                juce::MessageManager::callAsync([onComplete]() { onComplete(false, "No se pudo escribir el modelo en disco."); });
            return;
        }

        constexpr juce::int64 bufferSize = 64 * 1024;
        juce::HeapBlock<char> buffer((size_t)bufferSize);
        juce::int64 bytesWritten = 0;
        while (!stream->isExhausted())
        {
            int read = stream->read(buffer.get(), (int)bufferSize);
            if (read <= 0)
                break;
            if (!out->write(buffer.get(), (size_t)read))
                break;
            bytesWritten += read;
        }
        out->flush();
        const bool written = out->getStatus().wasOk() && bytesWritten == expectedBytes;
        out.reset();

        const bool ok = written && download.getFile().getSize() == expectedBytes
                                && download.overwriteTargetFileWithTemporary();
        if (ok)
            resetModelAvailabilityCache();

        if (onComplete)
        {
            const juce::String err = ok ? juce::String()
                                        : juce::String("La descarga no completó: ") + juce::String(bytesWritten / (1024 * 1024)) + " MB.";
            juce::MessageManager::callAsync([onComplete, ok, err]() { onComplete(ok, err); });
        }
    });
}

bool StemSeparationService::maybeEnqueue(const juce::File& audioFile)
{
    if (!audioFile.existsAsFile())
        return false;

    // Ya separada: solo asegura el estado en el caché.
    if (stemsDirFor(audioFile).isNotEmpty())
    {
        LibraryCacheManager::getInstance().updateStemsStatus(audioFile, "ready",
                                                             stemsDirFor(audioFile));
        return false;
    }

    // Misma política que DeckPlayer: los stems se cargan a RAM solo para
    // pistas ≤ 900 s; separar una mezcla larga sería trabajo (y ~50 bytes por
    // muestra) que nunca se va a usar.
    {
        juce::AudioFormatManager fmt;
        fmt.registerBasicFormats();
        std::unique_ptr<juce::AudioFormatReader> r(fmt.createReaderFor(audioFile));
        if (r == nullptr)
            return false;
        const auto durSec = (double)r->lengthInSamples / juce::jmax(1.0, r->sampleRate);
        if (durSec <= 0.0 || durSec > 900.0)
            return false;
    }

    if (!isModelAvailable())
        return false; // sin modelo embebido: la cola no encola (Settings muestra el hint)

    const auto firma = signatureFor(audioFile);

    {
        std::lock_guard<std::mutex> lock(stateMutex);
        if (inQueue.count(firma) > 0 || firma == processingFirma || failed.count(firma) > 0)
            return false;
        queue.push_back(audioFile);
        inQueue.insert(firma);
    }

    LibraryCacheManager::getInstance().updateStemsStatus(audioFile, "processing", {});
    notify();
    return true;
}

int StemSeparationService::getQueueCount()
{
    std::lock_guard<std::mutex> lock(stateMutex);
    return (int)queue.size() + (processingFirma.isNotEmpty() ? 1 : 0);
}

void StemSeparationService::enqueueBatchAsync(const std::vector<juce::File>& files,
                                              std::function<void(int)> onDone)
{
    auto pending = std::make_shared<std::vector<juce::File>>(files);
    auto callback = std::make_shared<std::function<void(int)>>(std::move(onDone));
    juce::Thread::launch([this, pending, callback]()
    {
        int enqueued = 0;
        for (const auto& f : *pending)
            if (maybeEnqueue(f))
                ++enqueued;
        juce::MessageManager::callAsync([callback, enqueued]()
        {
            if (*callback)
                (*callback)(enqueued);
        });
    });
}

float StemSeparationService::getProgress()
{
    const float fast = twoStemProgress.load();
    if (fast >= 0.0f)
        return fast;

    std::lock_guard<std::mutex> lock (stateMutex);
    if (engine == nullptr || processingFirma.isEmpty())
        return -1.0f;
    return engine->getProgress();
}
StemSeparationService::Status StemSeparationService::getStatus(const juce::File& audioFile)
{
    if (stemsDirFor(audioFile).isNotEmpty())
        return Status::Ready;

    const auto firma = signatureFor(audioFile);
    std::lock_guard<std::mutex> lock(stateMutex);
    if (firma == processingFirma)
        return Status::Processing;
    if (inQueue.count(firma) > 0)
        return Status::Queued;
    if (failed.count(firma) > 0)
        return Status::Failed;
    return Status::None;
}

void StemSeparationService::run()
{
    while (!threadShouldExit())
    {
        juce::File next;
        bool haveNext = false;
        {
            std::lock_guard<std::mutex> lock(stateMutex);
            processingFirma = {};
            if (!queue.empty())
            {
                next = queue.front();
                queue.pop_front();
                inQueue.erase(signatureFor(next));
                processingFirma = signatureFor(next);
                haveNext = true;
            }
        }

        // Sin trabajo: esperar SIN retener stateMutex (si se durmiera con el
        // lock tomado, maybeEnqueue del hilo de mensajes se bloquearía antes
        // de poder hacer notify() → deadlock de carga de deck).
        if (!haveNext)
        {
            wait(-1); // hasta notify() de maybeEnqueue
            continue;
        }

        const auto firma = processingFirma;

        const bool ok = separateOne(next, firma);

        {
            std::lock_guard<std::mutex> lock(stateMutex);
            processingFirma = {};
            if (!ok)
                failed.insert(firma);
        }

        // Pequeña pausa entre pistas para no mantener el CPU al 100 % seguido.
        wait(500);
    }
}

void StemSeparationService::shutdown()
{
    stopThread(5000); // la cancelación entre chunks termina en ≤ ~2.5 s
    engine->shutdown();
}

// Preparacion rapida de la cache 2-stem (voces/instrumental) con el motor
// ligero por GPU: de una pasada, sin depender de que suene la pista entera.
bool StemSeparationService::prepareTwoStem (const juce::File& audioFile)
{
    if (! audioFile.existsAsFile() || ! TwoStemEngine::isModelAvailable())
        return false;

    const auto outDir = stems2CacheDirFor (audioFile);
    outDir.getParentDirectory().createDirectory();
    outDir.createDirectory();
    juce::AudioFormatManager fmt;
    fmt.registerBasicFormats();
    std::unique_ptr<juce::AudioFormatReader> reader (fmt.createReaderFor (audioFile));
    if (reader == nullptr)
        return false;

    TwoStemEngine eng;
    juce::String err;
    if (! eng.init (&err))
        return false;

    const auto tmpV = outDir.getChildFile ("vocals.part.wav");
    const auto tmpI = outDir.getChildFile ("instrumental.part.wav");
    tmpV.deleteFile();
    tmpI.deleteFile();

    juce::WavAudioFormat wav;
    std::unique_ptr<juce::AudioFormatWriter> wV (wav.createWriterFor (new juce::FileOutputStream (tmpV), 44100.0, 2, 16, {}, 0));
    std::unique_ptr<juce::AudioFormatWriter> wI (wav.createWriterFor (new juce::FileOutputStream (tmpI), 44100.0, 2, 16, {}, 0));
    if (wV == nullptr || wI == nullptr)
        return false;

    constexpr int kFeed = 32768;
    constexpr int kOutCap = kFeed + 200000;
    std::vector<float> inL ((size_t) kFeed), inR ((size_t) kFeed);
    std::vector<float> oVL ((size_t) kOutCap), oVR ((size_t) kOutCap),
                       oIL ((size_t) kOutCap), oIR ((size_t) kOutCap);

    const juce::int64 srcLen = reader->lengthInSamples;
    twoStemProgress.store (0.0f);
    double rd = 0.0;
    juce::AudioBuffer<float> win;

    auto writeOut = [&] (int n)
    {
        if (n <= 0) return;
        const float* vc[2] = { oVL.data(), oVR.data() };
        const float* ic[2] = { oIL.data(), oIR.data() };
        wV->writeFromFloatArrays (vc, 2, n);
        wI->writeFromFloatArrays (ic, 2, n);
    };

    while (rd < (double) srcLen)
    {
        const int n = (int) juce::jmin ((double) kFeed, (double) srcLen - rd);
        if (n <= 0) break;

        win.setSize (2, n + 4, false, false, false);
        reader->read (&win, 0, n, (juce::int64) rd, true, true);
        for (int i = 0; i < n; ++i)
        {
            inL[(size_t) i] = win.getSample (0, i);
            inR[(size_t) i] = win.getSample (1, i);
        }

        writeOut (eng.process (inL.data(), inR.data(), n,
                               oVL.data(), oVR.data(), oIL.data(), oIR.data(), kOutCap));
        rd += (double) n;
        if (srcLen > 0)
            twoStemProgress.store (juce::jlimit (0.0f, 0.95f, (float) (rd / (double) srcLen)));
    }

    writeOut (eng.flush (oVL.data(), oVR.data(), oIL.data(), oIR.data(), kOutCap));

    wV.reset();
    wI.reset();

    if (! tmpV.moveFileTo (outDir.getChildFile ("vocals.wav")))
    { twoStemProgress.store (-1.0f); return false; }
    if (! tmpI.moveFileTo (outDir.getChildFile ("instrumental.wav")))
    { twoStemProgress.store (-1.0f); return false; }

    twoStemProgress.store (1.0f);
    return true;
}
bool StemSeparationService::separateOne(const juce::File& audioFile, const juce::String& firma)
{
    if (threadShouldExit())
        return false;

    auto finalDir = stemsRoot().getChildFile(firma);
    finalDir.createDirectory();

    // El motor escribe los 4 WAVs (44.1 kHz PCM16) directo al caché definitivo.
    if (!engine->separate(audioFile, finalDir, [this]() { return threadShouldExit(); }))
    {
        finalDir.deleteRecursively();
        return false;
    }

    static const char* names[] = { "vocals.wav", "drums.wav", "bass.wav", "other.wav" };
    for (auto* n : names)
        if (!finalDir.getChildFile(n).existsAsFile())
        {
            finalDir.deleteRecursively();
            return false;
        }

    // Marcador de versión (de cara a futuras migraciones de formato).
    finalDir.getChildFile("stems.json").replaceWithText("{ \"version\": 1 }");

    LibraryCacheManager::getInstance().updateStemsStatus(audioFile, "ready",
                                                         finalDir.getFullPathName());
    return true;
}
