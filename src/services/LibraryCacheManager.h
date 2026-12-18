#pragma once

#include <juce_core/juce_core.h>
#include "../audio/TrackSection.h"
#include "../audio/KeyDetector.h"
#include <array>
#include <unordered_map>
#include <mutex>
#include <vector>
#include <atomic>
#include <memory>

struct CachedTrackMetadata
{
    juce::String title;
    juce::String artist;
    juce::String album;
    double duration { 0.0 };
    double bpm { 0.0 };
    juce::String key;
    // Valoración personal por pista (0 = sin valorar; 1–5 estrellas).
    int rating { 0 };
    int year { 0 };
    juce::String genre;
    int bitrateKbps { 0 };
    // P16: beat grid corregido a mano. gridBpm <= 0 = sin corrección.
    double gridBpm { 0.0 };
    double gridFirstBeatOffset { 0.0 };
    // Silencio al inicio/fin (segundos, umbral -60 dB) y ganancia ReplayGain 2 (dB).
    double silenceStart { 0.0 };
    double silenceEnd { 0.0 };
    double replayGainDb { 0.0 };
    bool replayGainValid { false };
    // Serato: ya se intento la importacion (no repetir si el usuario borra cues),
    // etiquetas de hot cues y loops (segundos).
    bool seratoImported { false };
    std::array<juce::String, 8> hotCueLabels;
    std::vector<std::pair<double, double>> seratoLoops;
    int audioMetaVersion { 0 };    // P27: hotcues persistentes por pista (segundos; 0 = vacío). F1: 8 slots.
    std::array<double, 8> hotCues {};
    juce::int64 lastModifiedTime { 0 };
    juce::int64 fileSizeBytes { 0 };
    // P22: separación de stems. "none" / "processing" / "ready".
    juce::String stemsStatus { "none" };
    juce::String stemsDir;
    std::vector<TrackSection> sections;
    juce::String structureSignature;
    double sectionsBpm { 0.0 };
    double sectionsOffset { 0.0 };
    int sectionsVersion { 0 };
    // F2: tonalidad por tramo (modulaciones) y versión del algoritmo.
    std::vector<KeySectionResult> keySections;
    int keySectionsVersion { 0 };
    // F3: envolvente de actividad vocal (buckets uniformes 0..1) y versión.
    std::vector<float> vocalActivity;
    int vocalActivityVersion { 0 };
    // F6: preset Magic Cues (segundos; 0 = sin cue), versión y switch por pista.
    std::array<double, 8> autoCues {};
    int autoCuesVersion { 0 };
    bool magicOn { true };
};

class LibraryCacheManager
{
public:
    static LibraryCacheManager& getInstance();

    bool getTrack(const juce::File& file, CachedTrackMetadata& outMeta);
    void storeTrack(const juce::File& file, const CachedTrackMetadata& meta, bool autoSave = false);
    void updateBpmAndKey(const juce::File& file, double bpm, const juce::String& key, double duration = 0.0);
    void updateGrid(const juce::File& file, double gridBpm, double gridFirstBeatOffset);
    // Version del algoritmo de silencio + ganancia; subir al cambiarlo.
    static constexpr int audioMetaAlgoVersion = 2;
    void updateSilenceAndGain(const juce::File& file, double startSecs, double endSecs,
                              double gainDb, bool gainValid);    void updateSections(const juce::File& file, const std::vector<TrackSection>& sections,
                        double bpm, double firstBeatOffset);
    void updateKeySections(const juce::File& file, const std::vector<KeySectionResult>& keySections);
    // F3: la versión la aporta DeckPlayer (este módulo no conoce su constante).
    void updateVocalActivity(const juce::File& file, const std::vector<float>& activity, int version);
    // F6: preset Magic Cues + switch por pista (la versión la aporta DeckPlayer).
    void updateAutoCues(const juce::File& file, const std::array<double, 8>& cues,
                        int version, bool magicOn);
    void updateHotCues(const juce::File& file, const std::array<double, 8>& hotCues);
    // Fuerza que el escaner de fondo recalcule BPM, tonalidad, secciones, silencio y
    // ganancia (no toca cues ni grid manual).
    void invalidateAnalysis(const juce::File& file);
    void updateSeratoImport(const juce::File& file, const std::array<juce::String, 8>& labels,
                            const std::vector<std::pair<double, double>>& loops);
    // Valoración por canción: 0–5, persistida de inmediato (no se invalida por modTime/size).
    int getRating(const juce::File& file);
    void updateRating(const juce::File& file, int rating);
    void updateStemsStatus(const juce::File& file, const juce::String& status, const juce::String& dir);
    juce::String getStemsStatus(const juce::File& file); // "none"/"processing"/"ready" ("" = sin entrada)
    bool hasStemsJobInProgress(); // algún track con separación en curso

    void loadCache();
    void saveCache();

    size_t getCachedCount();
    // P26: todas las pistas indexadas (para el precálculo en lote de stems).
    std::vector<juce::File> getCachedTracks();
    void clear();

private:
    LibraryCacheManager();
    ~LibraryCacheManager();

    juce::File getCacheFile() const;

    // A3: encola un guardado diferido. saveCache() recorre TODA la biblioteca y
    // serializa vocalActivity (hasta 4096 floats por pista como juce::var
    // individuales); hacerlo en el hilo de UI colgaba la interfaz en cada clic de
    // estrella o en cada lote del scanner. El worker serializa en su propio hilo
    // y coalesce la ráfaga con una ventana de debounce.
    void requestSave();

    class SaveWorker final : public juce::Thread
    {
    public:
        explicit SaveWorker(LibraryCacheManager& o)
            : juce::Thread("LibCacheSave"), owner(o) {}
        void request() { pending.store(true, std::memory_order_release); notify(); }
        void run() override;

    private:
        LibraryCacheManager& owner;
        std::atomic<bool> pending { false };
        juce::uint32 lastSaveMs { 0 }; // solo lo toca el hilo del worker
        static constexpr int debounceMs = 3000;
        static constexpr int pollMs = 250;
    };

    std::mutex cacheMutex;
    std::unordered_map<juce::String, CachedTrackMetadata> cache; // Key: Canonical Full Path
    bool isDirty { false };
    std::unique_ptr<SaveWorker> saveWorker;

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR(LibraryCacheManager)
};
