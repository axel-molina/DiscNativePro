#pragma once

#include <juce_core/juce_core.h>
#include <juce_events/juce_events.h>
#include <functional>
#include <mutex>
#include <unordered_map>
#include <unordered_set>

class YouTubeAudioDownloader
{
public:
    using ProgressCallback = std::function<void(float progress, const juce::String& statusText)>;
    using CompletionCallback = std::function<void(const juce::File& audioFile, bool success, const juce::String& errorMsg)>;

    static YouTubeAudioDownloader& getInstance();

    // Cache directory: ~/Library/Caches/DiscNativePro/YouTubeAudio/
    juce::File getCacheFolder() const;

    // P80: mantenimiento de la caché temporal. Solo afecta a los .m4a de
    // getCacheFolder(); los archivos de la carpeta de Descargas son permanentes.
    static void clearCache();
    static void enforceCacheLimit(int maxMB = 500);

    // Returns the cached file if already downloaded and valid (> 10KB)
    juce::File getCachedAudioFile(const juce::String& videoId) const;

    // Checks if a specific track is currently being downloaded
    bool isDownloading(const juce::String& videoId) const;

    // Locates the yt-dlp binary (App Support, Bundle Resources, Homebrew, PATH)
    // P70: onlyOwn=true ignora Homebrew/PATH y solo busca los binarios que
    // instala la app (para no reintentar un ejecutable externo roto).
    juce::String getBinaryPath (bool onlyOwn = false) const;

    // Ensures binary is installed; if missing, downloads the standalone binary async
    void ensureBinaryInstalledAsync(std::function<void(bool success)> onDone = nullptr);

    // Downloads YouTube audio in background
    // Callbacks are dispatched safely on the JUCE Message Thread
    // cacheOnly=true → la descarga queda SOLO en la caché temporal (la usan
    // los modes automáticos de P79: stopgap, prefetch y audio para cue).
    // cacheOnly=false → respeta el toggle 'Guardar descargas en disco' (botón Descargar).
    void downloadAudioAsync(const juce::String& videoId,
                            ProgressCallback onProgress,
                            CompletionCallback onComplete,
                            bool cacheOnly = false);

    void downloadAudioAsync(const juce::String& videoId,
                            const juce::String& title,
                            const juce::String& artist,
                            ProgressCallback onProgress,
                            CompletionCallback onComplete,
                            bool cacheOnly = false);

    // P80: asegura que el audio (ya en caché) quede copiado en la carpeta de
    // Descargas permanente. Devuelve el archivo destino, o {} si no se pudo.
    static juce::File saveCachedToDownloads(const juce::String& videoId,
                                             const juce::String& title,
                                             const juce::String& artist);

    // P95: archivo ya persistido en Descargas para este videoId, o {} si no está.
    // Permite distinguir "guardado en disco" de "solo en caché temporal".
    static juce::File getSavedDownloadsFile(const juce::String& videoId);

    // Aborts download for a specific video ID if active
    void cancelDownload(const juce::String& videoId);

    // Listener triggered when a track is successfully saved to the persistent downloads folder
    std::function<void(const juce::File& file, const juce::String& videoId, const juce::String& title, const juce::String& artist)> onTrackSavedToDownloads;

private:
    YouTubeAudioDownloader();
    ~YouTubeAudioDownloader() = default;

    mutable std::mutex mutex;
    std::unordered_set<std::string> activeDownloads;
    std::unordered_map<std::string, std::shared_ptr<std::atomic<bool>>> cancelFlags;

    JUCE_DECLARE_NON_COPYABLE(YouTubeAudioDownloader)
};
