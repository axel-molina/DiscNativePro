#pragma once

#include <juce_core/juce_core.h>
#include <atomic>
#include <deque>
#include <functional>
#include <memory>
#include <set>
#include <vector>

// P23: separación offline de stems con el motor ML embebido (OnnxStemEngine +
// htdemucs ONNX, sin procesos externos), cola FIFO en un thread de baja
// prioridad. La política es "solo al cargar al deck": la library nunca encola
// masivamente. Los WAVs quedan en
// ~/Library/Application Support/DiscNativePro/stems/<firma>/{vocals,drums,bass,other}.wav
class OnnxStemEngine;

class StemSeparationService : private juce::Thread
{
public:
    enum class Status { None, Queued, Processing, Ready, Failed };

    static StemSeparationService& getInstance();
    ~StemSeparationService() override;

    // Encola la pista si corresponde (dedupe interno: ready/queued/processing/
    // failed no se re-encolan; sin modelo embebido no encola). Devuelve true
    // si quedó encolada en esta llamada.
    bool maybeEnqueue(const juce::File& audioFile);

    // P26: encola un lote en un hilo efímero (cada maybeEnqueue lee cabeceras
    // de audio; así el message thread no se bloquea) y reporta el total
    // encolado de vuelta en el message thread.
    void enqueueBatchAsync(const std::vector<juce::File>& files,
                           std::function<void(int enqueued)> onDone);

    // Cantidad de pistas pendientes en la cola (para UI).
    int getQueueCount();

    Status getStatus(const juce::File& audioFile);

    // Prepara la cache 2-stem (voces/instrumental) de una pista con el motor
    // ligero por GPU. Mucho mas rapido y ligero que la separacion de 4 stems.
    bool prepareTwoStem(const juce::File& audioFile);

    // 0..1 si esa pista es la que se esta separando ahora; -1 si no.
    float getProgress();

    // true si la build incluye el modelo htdemucs (resultado cacheado).
    static bool isModelAvailable();

    // Ruta donde la app busca el modelo 4-stem (htdemucs_fp32.onnx); {} si no existe.
    static juce::File modelFile();

    static void downloadModelIfMissingAsync(const juce::String& url,
                                            const juce::String& name,
                                            juce::int64 expectedBytes,
                                            std::function<void(bool, const juce::String&)> onComplete);

    static void resetModelAvailabilityCache();

    // Directorio de stems válidos para la pista (los 4 WAVs presentes); "" si no.
    static juce::String stemsDirFor(const juce::File& audioFile);

    // Cierre ordenado desde el shutdown de la app: detiene el thread y libera
    // la sesión ORT en contexto vivo (evita el abort de ReleaseEnv en el
    // teardown estático).
    void shutdown();

    // Firma de invalidez (path canónico + modTime + size), igual que el caché.
    static juce::String signatureFor(const juce::File& audioFile);

    static juce::File stemsRoot();

    // P25: caché 2-stem (vocals/instrumental) escrita por el streaming de
    // DeckPlayer. Devuelve el directorio si los dos WAVs existen; vacío si no.
    static juce::File stems2DirFor(const juce::File& audioFile);
    // Directorio destino de la caché 2-stem para esta pista (puede no existir).
    static juce::File stems2CacheDirFor(const juce::File& audioFile);

private:
    StemSeparationService();
    void run() override;
    bool separateOne(const juce::File& audioFile, const juce::String& firma);

    std::atomic<float> twoStemProgress { -1.0f };   // progreso de prepareTwoStem
    std::unique_ptr<OnnxStemEngine> engine;
    std::mutex stateMutex;
    std::deque<juce::File> queue;
    std::set<juce::String> inQueue;   // firmas
    std::set<juce::String> failed;    // firmas (solo esta sesión)
    juce::String processingFirma;

    static std::atomic<int> modelAvailable; // 0 desconocido, 1 sí, 2 no

    JUCE_DECLARE_NON_COPYABLE(StemSeparationService)
};
