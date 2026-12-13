#pragma once

#include <juce_core/juce_core.h>
#include <juce_events/juce_events.h>
#include <atomic>
#include <deque>
#include <functional>
#include <mutex>
#include <unordered_set>

#include "YouTubeService.h"

// Integración QRCodeDj: polling HTTP contra Supabase (RPCs dj_*), pipeline
// serial búsqueda → descarga → biblioteca/playlist/AutoMix, y reporte de
// estado de vuelta a la web. Un único pedido a la vez, sin bloqueos en el
// hilo de audio (este servicio vive en su propio hilo y solo publica eventos
// al hilo de mensajes).

struct QrCodeDjRequest
{
    juce::String requestId; // uuid de song_requests
    juce::String eventId;
    juce::String eventName;
    juce::String title;
    juce::String artist;
};

class QrCodeDjService : private juce::Thread
{
public:
    struct Event
    {
        enum class Type
        {
            StatusChanged,   // state/progress/error de un pedido
            DownloadReady,   // archivo listo en Descargas: hay que integrarlo
            TokenRejected    // el token fue revocado o es inválido
        };

        Type type { Type::StatusChanged };
        juce::String requestId;
        juce::String title;
        juce::String artist;
        juce::String state;      // queued | searching | downloading | added | failed
        int progress { -1 };     // 0–100, -1 = sin dato
        juce::String error;
        juce::File file;         // DownloadReady
    };

    using Listener = std::function<void(const Event&)>;

    static QrCodeDjService& getInstance();

    // Hilo de mensajes: el listener se invoca siempre ahí.
    void setListener(Listener listener);

    // Configuración (settings.json → bloque "qrCodeDj"; token en SecretStore).
    bool isEnabled() const;
    void setEnabled(bool enabled);
    bool hasToken() const;
    // Guarda el token en SecretStore y reinicia el polling si estaba activo.
    bool setToken(const juce::String& token);
    void clearToken();
    int getIntervalSeconds() const;
    void setIntervalSeconds(int seconds);
    int getCooldownSeconds() const;
    void setCooldownSeconds(int seconds);
    juce::String getSupabaseUrl() const;
    void setSupabaseUrl(const juce::String& url);

    // 0 apagado · 1 sin token · 2 conectando · 3 conectado · 4 token rechazado
    int getState() const;
    bool isBusy() const;
    juce::String getLastError() const;

    void start();
    void stop();

    // Botón "Probar" de Ajustes: dj_poll directo (el resultado llega por onDone
    // en el hilo de mensajes).
    void testConnection(std::function<void(bool ok, juce::String message)> onDone);

    // MainComponent avisa cuándo terminó de integrar un DownloadReady
    // (playlist + AutoMix). El pipeline espera esto antes de reportar added.
    void notifyIntegrationDone(const juce::String& requestId, bool ok, const juce::String& error);

    struct HistoryEntry
    {
        juce::String requestId;
        juce::String title;
        juce::String artist;
        juce::String state;
        int progress { -1 };
        juce::String error;
        juce::String time; // HH:MM local
    };

    // Últimos pedidos de la sesión, el más reciente primero (máx 20).
    std::vector<HistoryEntry> getHistory() const;

private:
    QrCodeDjService();
    ~QrCodeDjService() override;

    void run() override;

    struct ReportItem
    {
        juce::String requestId;
        juce::String status;
        juce::String videoId;
        juce::String error;
        int progress { -1 };
        int attempts { 0 };
        juce::int64 nextAttemptAtMs { 0 };
    };

    // RPC helpers (devolución por referencia; true = respuesta HTTP 2xx válida)
    bool rpcCall(const juce::String& rpcName, const juce::String& body, juce::var& out);
    bool rpcPoll(const juce::String& localToken, std::vector<QrCodeDjRequest>& out,
                 juce::String& error);
    bool rpcClaim(const juce::String& localToken, const juce::String& requestId);
    bool rpcReport(const juce::String& localToken, const ReportItem& item);
    bool rpcResetOrphans(const juce::String& localToken);

    void enqueueReport(const ReportItem& item);
    void flushReports(const juce::String& localToken);
    void report(const juce::String& requestId, const juce::String& status,
                const juce::String& videoId, const juce::String& error, int progress);

    void processRequest(const QrCodeDjRequest& req, const juce::String& localToken);
    void emit(const Event& ev);

    static int scoreResult(const YouTubeSearchResult& r,
                           const juce::String& queryTitle,
                           const juce::String& queryArtist);
    static juce::String normalizeForMatch(const juce::String& text);
    static juce::String songKey(const juce::String& title, const juce::String& artist);

    // settings.json
    juce::var readSettingsBlock() const;
    void writeSettingsBlock(const juce::var& block) const;

    mutable std::mutex configMutex;
    bool enabled { false };
    int intervalSeconds { 12 };
    int cooldownSeconds { 20 };
    juce::String supabaseUrl;
    juce::String token; // cargado de SecretStore al iniciar run() y al setToken

    mutable std::mutex listenerMutex;
    Listener listener;

    std::atomic<int> state { 0 };
    std::atomic<bool> busy { false };
    std::atomic<bool> tokenRejected { false };
    juce::int64 tokenRejectedUntilMs { 0 };
    juce::int64 nextPollAtMs { 0 };
    juce::int64 nextClaimAtMs { 0 };
    bool resetOrphansDone { false };

    mutable std::mutex reportsMutex;
    std::vector<ReportItem> reportQueue;

    std::unordered_set<juce::String> processedKeys; // dedupe por título+artista (sesión)

    mutable std::mutex historyMutex;
    std::deque<HistoryEntry> history; // más reciente primero (sesión)

    std::atomic<bool> integrationOk { false };
    mutable std::mutex integrationMutex;
    juce::String integrationError;
    std::atomic<bool> integrationAnswered { false };

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR(QrCodeDjService)
};
