#include "QrCodeDjService.h"

#include "QrCodeDjConfig.h"
#include "SecretStore.h"
#include "YouTubeAudioDownloader.h"

#include <cmath>

namespace
{
constexpr const char* tokenAccount = "qrcode.token";
constexpr int httpTimeoutMs = 8000;
constexpr int downloadTimeoutMs = 15 * 60 * 1000;
constexpr int integrationTimeoutMs = 10000;
constexpr int tokenRejectPauseMs = 30000;
constexpr juce::int64 reportBackoffMs[3] = { 2000, 4000, 8000 };

juce::File getSettingsFile()
{
    auto appData = juce::File::getSpecialLocation(juce::File::userApplicationDataDirectory)
                       .getChildFile("DiscNativePro");
    if (!appData.exists())
        appData.createDirectory();
    return appData.getChildFile("settings.json");
}

// Quita acentos comunes (es/fr/pt) y pasa a minúsculas para la heurística.
juce::String stripAccents(const juce::String& s)
{
    static const struct { const char* from; const char* to; } map[] = {
        { "á", "a" }, { "à", "a" }, { "â", "a" }, { "ä", "a" }, { "ã", "a" },
        { "é", "e" }, { "è", "e" }, { "ê", "e" }, { "ë", "e" },
        { "í", "i" }, { "ì", "i" }, { "î", "i" }, { "ï", "i" },
        { "ó", "o" }, { "ò", "o" }, { "ô", "o" }, { "ö", "o" }, { "õ", "o" },
        { "ú", "u" }, { "ù", "u" }, { "û", "u" }, { "ü", "u" },
        { "ñ", "n" }, { "ç", "c" },
    };
    juce::String out = s.toLowerCase();
    for (const auto& pair : map)
        out = out.replace(juce::String::fromUTF8(pair.from), pair.to);
    return out;
}

juce::StringArray queryTokens(const juce::String& normalized)
{
    juce::StringArray raw = juce::StringArray::fromTokens(normalized, " ", "\"");
    juce::StringArray tokens;
    for (const auto& t : raw)
        if (t.isNotEmpty() && t.length() > 1)
            tokens.add(t);
    return tokens;
}

juce::String rpcBase(const juce::String& supabaseUrl)
{
    juce::String base = supabaseUrl;
    if (!base.startsWithIgnoreCase("http"))
        base = "https://" + base;
    return base.trimCharactersAtEnd("/");
}
} // namespace

QrCodeDjService& QrCodeDjService::getInstance()
{
    static QrCodeDjService instance;
    return instance;
}

QrCodeDjService::QrCodeDjService()
    : juce::Thread("QrCodeDjPoll")
{
    supabaseUrl = QrCodeDjConfig::projectUrl;
    // El token se carga en run(): leer el Keychain en el hilo principal puede
    // congelar el arranque si macOS muestra el diálogo de consentimiento.

    auto block = readSettingsBlock();
    if (block.isObject())
    {
        if (block.hasProperty("enabled"))
            enabled = static_cast<bool>(block["enabled"]);
        if (block.hasProperty("intervalSeconds"))
            intervalSeconds = juce::jlimit(10, 120, static_cast<int>(block["intervalSeconds"]));
        if (block.hasProperty("cooldownSeconds"))
            cooldownSeconds = juce::jlimit(5, 300, static_cast<int>(block["cooldownSeconds"]));
        if (block.hasProperty("supabaseUrl") && block["supabaseUrl"].toString().isNotEmpty())
            supabaseUrl = block["supabaseUrl"].toString();
    }

    state.store(enabled ? 2 : 0);
}

QrCodeDjService::~QrCodeDjService()
{
    stop();
}

void QrCodeDjService::setListener(Listener l)
{
    const std::lock_guard<std::mutex> lock(listenerMutex);
    listener = std::move(l);
}

bool QrCodeDjService::isEnabled() const
{
    const std::lock_guard<std::mutex> lock(configMutex);
    return enabled;
}

void QrCodeDjService::setEnabled(bool value)
{
    {
        const std::lock_guard<std::mutex> lock(configMutex);
        enabled = value;
    }
    auto block = readSettingsBlock();
    juce::DynamicObject* obj = block.isObject() ? block.getDynamicObject() : nullptr;
    if (obj == nullptr)
    {
        obj = new juce::DynamicObject();
        block = juce::var(obj);
    }
    obj->setProperty("enabled", value);
    writeSettingsBlock(block);
    state.store(value ? (hasToken() ? 2 : 1) : 0);
}

bool QrCodeDjService::hasToken() const
{
    const std::lock_guard<std::mutex> lock(configMutex);
    return token.isNotEmpty();
}

bool QrCodeDjService::setToken(const juce::String& value)
{
    const auto trimmed = value.trim();
    if (trimmed.isEmpty())
        return false;

    if (!SecretStore::write(tokenAccount, trimmed))
        return false;

    {
        const std::lock_guard<std::mutex> lock(configMutex);
        token = trimmed;
    }
    tokenRejected.store(false);
    resetOrphansDone = false;
    state.store(enabled ? 2 : 1);
    return true;
}

void QrCodeDjService::clearToken()
{
    SecretStore::remove(tokenAccount);
    {
        const std::lock_guard<std::mutex> lock(configMutex);
        token = {};
    }
    tokenRejected.store(false);
    state.store(enabled ? 1 : 0);
}

int QrCodeDjService::getIntervalSeconds() const
{
    const std::lock_guard<std::mutex> lock(configMutex);
    return intervalSeconds;
}

void QrCodeDjService::setIntervalSeconds(int seconds)
{
    const int clamped = juce::jlimit(10, 120, seconds);
    {
        const std::lock_guard<std::mutex> lock(configMutex);
        intervalSeconds = clamped;
    }
    auto block = readSettingsBlock();
    juce::DynamicObject* obj = block.isObject() ? block.getDynamicObject() : nullptr;
    if (obj == nullptr)
    {
        obj = new juce::DynamicObject();
        block = juce::var(obj);
    }
    obj->setProperty("intervalSeconds", clamped);
    writeSettingsBlock(block);
}

int QrCodeDjService::getCooldownSeconds() const
{
    const std::lock_guard<std::mutex> lock(configMutex);
    return cooldownSeconds;
}

void QrCodeDjService::setCooldownSeconds(int seconds)
{
    const int clamped = juce::jlimit(5, 300, seconds);
    {
        const std::lock_guard<std::mutex> lock(configMutex);
        cooldownSeconds = clamped;
    }
    auto block = readSettingsBlock();
    juce::DynamicObject* obj = block.isObject() ? block.getDynamicObject() : nullptr;
    if (obj == nullptr)
    {
        obj = new juce::DynamicObject();
        block = juce::var(obj);
    }
    obj->setProperty("cooldownSeconds", clamped);
    writeSettingsBlock(block);
}

juce::String QrCodeDjService::getSupabaseUrl() const
{
    const std::lock_guard<std::mutex> lock(configMutex);
    return supabaseUrl;
}

void QrCodeDjService::setSupabaseUrl(const juce::String& url)
{
    const auto trimmed = url.trim();
    if (trimmed.isEmpty())
        return;
    {
        const std::lock_guard<std::mutex> lock(configMutex);
        supabaseUrl = trimmed;
    }
    auto block = readSettingsBlock();
    juce::DynamicObject* obj = block.isObject() ? block.getDynamicObject() : nullptr;
    if (obj == nullptr)
    {
        obj = new juce::DynamicObject();
        block = juce::var(obj);
    }
    obj->setProperty("supabaseUrl", trimmed);
    writeSettingsBlock(block);
    resetOrphansDone = false;
}

int QrCodeDjService::getState() const
{
    return state.load();
}

bool QrCodeDjService::isBusy() const
{
    return busy.load();
}

juce::String QrCodeDjService::getLastError() const
{
    return tokenRejected.load() ? juce::String("token_rejected") : juce::String();
}

void QrCodeDjService::start()
{
    if (enabled && !isThreadRunning())
    {
        state.store(2);
        startThread();
    }
}

void QrCodeDjService::stop()
{
    if (isThreadRunning())
        stopThread(4000);
}

juce::var QrCodeDjService::readSettingsBlock() const
{
    auto file = getSettingsFile();
    if (!file.existsAsFile())
        return {};
    auto json = juce::JSON::parse(file);
    if (!json.isObject() || !json.hasProperty("qrCodeDj"))
        return {};
    return json["qrCodeDj"];
}

void QrCodeDjService::writeSettingsBlock(const juce::var& block) const
{
    auto file = getSettingsFile();
    juce::var json = file.existsAsFile() ? juce::JSON::parse(file) : juce::var();
    if (!json.isObject())
        json = juce::var(new juce::DynamicObject());
    json.getDynamicObject()->setProperty("qrCodeDj", block);
    file.replaceWithText(juce::JSON::toString(json, true));
}

bool QrCodeDjService::rpcCall(const juce::String& rpcName, const juce::String& body, juce::var& out)
{
    juce::URL url(rpcBase(supabaseUrl) + "/rest/v1/rpc/" + rpcName);
    url = url.withPOSTData(body);
    std::unique_ptr<juce::InputStream> stream(url.createInputStream(
        juce::URL::InputStreamOptions(juce::URL::ParameterHandling::inAddress)
            .withConnectionTimeoutMs(httpTimeoutMs)
            .withExtraHeaders("apikey: " + juce::String(QrCodeDjConfig::anonKey) + "\r\n"
                              "Authorization: Bearer " + juce::String(QrCodeDjConfig::anonKey) + "\r\n"
                              "Content-Type: application/json\r\n"
                              "Accept: application/json\r\n")));

    if (stream == nullptr)
    {
        out = juce::String::fromUTF8("Sin conexión");
        return false;
    }

    const auto bodyText = stream->readEntireStreamAsString();
    int status = 0;
    if (auto* webStream = dynamic_cast<juce::WebInputStream*>(stream.get()))
        status = webStream->getStatusCode();
    if (status < 200 || status >= 300)
    {
        const auto json = juce::JSON::parse(bodyText);
        out = (json.isObject() && json.hasProperty("message"))
                  ? json["message"]
                  : juce::var("HTTP " + juce::String(status));
        juce::Logger::writeToLog("QrCodeDj RPC " + rpcName + " falló: HTTP "
                                 + juce::String(status) + " - " + out.toString());
        return false;
    }

    // PostgREST devuelve escalares desnudos (true/false/enteros) para RPCs
    // escalares y juce::JSON::parse solo acepta objetos/arrays: sin esta
    // normalización un claim exitoso se leía como fallo.
    const auto trimmedBody = bodyText.trim();
    if (trimmedBody == "true")
        out = juce::var(true);
    else if (trimmedBody == "false")
        out = juce::var(false);
    else
        out = juce::JSON::parse(bodyText);
    return true;
}

bool QrCodeDjService::rpcPoll(const juce::String& localToken,
                              std::vector<QrCodeDjRequest>& out,
                              juce::String& error)
{
    juce::DynamicObject::Ptr obj = new juce::DynamicObject();
    obj->setProperty("p_token", localToken);
    juce::var parsed;
    if (!rpcCall("dj_poll", juce::JSON::toString(juce::var(obj.get())), parsed))
    {
        error = parsed.toString();
        return false;
    }
    if (!parsed.isArray())
    {
        error = "Respuesta inesperada del servidor";
        return false;
    }

    for (const auto& row : *parsed.getArray())
    {
        if (!row.isObject())
            continue;
        QrCodeDjRequest req;
        req.requestId = row["request_id"].toString();
        req.eventId = row["event_id"].toString();
        req.eventName = row["event_name"].toString();
        req.title = row["title"].toString();
        req.artist = row["artist"].toString();
        if (req.requestId.isNotEmpty())
            out.push_back(req);
    }
    return true;
}

bool QrCodeDjService::rpcClaim(const juce::String& localToken, const juce::String& requestId)
{
    juce::DynamicObject::Ptr obj = new juce::DynamicObject();
    obj->setProperty("p_token", localToken);
    obj->setProperty("p_request_id", requestId);
    juce::var parsed;
    if (!rpcCall("dj_claim", juce::JSON::toString(juce::var(obj.get())), parsed))
        return false;
    return static_cast<bool>(parsed);
}

bool QrCodeDjService::rpcReport(const juce::String& localToken, const ReportItem& item)
{
    juce::DynamicObject::Ptr obj = new juce::DynamicObject();
    obj->setProperty("p_token", localToken);
    obj->setProperty("p_request_id", item.requestId);
    obj->setProperty("p_status", item.status);
    if (item.videoId.isNotEmpty())
        obj->setProperty("p_video_id", item.videoId);
    if (item.error.isNotEmpty())
        obj->setProperty("p_error", item.error);
    if (item.progress >= 0)
        obj->setProperty("p_progress", item.progress);
    juce::var parsed;
    if (!rpcCall("dj_report_status", juce::JSON::toString(juce::var(obj.get())), parsed))
        return false;
    if (!static_cast<bool>(parsed))
        juce::Logger::writeToLog("QrCodeDj dj_report_status sin efecto (0 filas): "
                                 + item.requestId + " -> " + item.status);
    return true;
}

bool QrCodeDjService::rpcResetOrphans(const juce::String& localToken)
{
    juce::DynamicObject::Ptr obj = new juce::DynamicObject();
    obj->setProperty("p_token", localToken);
    juce::var parsed;
    return rpcCall("dj_reset_orphans", juce::JSON::toString(juce::var(obj.get())), parsed);
}

void QrCodeDjService::enqueueReport(const ReportItem& item)
{
    const std::lock_guard<std::mutex> lock(reportsMutex);
    reportQueue.push_back(item);
}

void QrCodeDjService::flushReports(const juce::String& localToken)
{
    std::vector<ReportItem> pending;
    {
        const std::lock_guard<std::mutex> lock(reportsMutex);
        pending = reportQueue;
    }
    if (pending.empty())
        return;

    std::vector<ReportItem> remaining;
    for (auto& item : pending)
    {
        if (juce::Time::getMillisecondCounter() < item.nextAttemptAtMs)
        {
            remaining.push_back(item);
            continue;
        }
        if (rpcReport(localToken, item))
            continue; // entregado
        ++item.attempts;
        if (item.attempts >= 3)
            continue; // best-effort: se descarta tras 3 intentos
        item.nextAttemptAtMs = juce::Time::getMillisecondCounter()
                             + reportBackoffMs[juce::jmin(2, item.attempts - 1)];
        remaining.push_back(item);
    }

    const std::lock_guard<std::mutex> lock(reportsMutex);
    reportQueue = remaining;
}

void QrCodeDjService::report(const juce::String& requestId, const juce::String& status,
                             const juce::String& videoId, const juce::String& error, int progress)
{
    ReportItem item;
    item.requestId = requestId;
    item.status = status;
    item.videoId = videoId;
    item.error = error;
    item.progress = progress;
    enqueueReport(item);

    Event ev;
    ev.type = Event::Type::StatusChanged;
    ev.requestId = requestId;
    ev.state = status;
    ev.progress = progress;
    ev.error = error;
    emit(ev);
}

void QrCodeDjService::emit(const Event& ev)
{
    if (ev.type == Event::Type::StatusChanged && ev.requestId.isNotEmpty())
    {
        const std::lock_guard<std::mutex> lock(historyMutex);
        HistoryEntry* entry = nullptr;
        for (auto& h : history)
            if (h.requestId == ev.requestId)
            {
                entry = &h;
                break;
            }
        if (entry == nullptr)
        {
            HistoryEntry fresh;
            fresh.requestId = ev.requestId;
            history.push_front(fresh);
            entry = &history.front();
        }
        if (ev.title.isNotEmpty())
            entry->title = ev.title;
        if (ev.artist.isNotEmpty())
            entry->artist = ev.artist;
        entry->state = ev.state;
        entry->progress = ev.progress;
        entry->error = ev.error;
        entry->time = juce::Time::getCurrentTime().toString(false, true, false, false);
        while (history.size() > 20)
            history.pop_back();
    }

    Listener copy;
    {
        const std::lock_guard<std::mutex> lock(listenerMutex);
        copy = listener;
    }
    if (copy)
        juce::MessageManager::callAsync([copy, ev]() { copy(ev); });
}

std::vector<QrCodeDjService::HistoryEntry> QrCodeDjService::getHistory() const
{
    const std::lock_guard<std::mutex> lock(historyMutex);
    return { history.begin(), history.end() };
}

void QrCodeDjService::run()
{
    {
        const std::lock_guard<std::mutex> lock(configMutex);
        if (token.isEmpty())
            token = SecretStore::read(tokenAccount).trim();
    }

    while (!threadShouldExit())
    {
        juce::String localToken;
        bool localEnabled;
        int localInterval;
        int localCooldown;
        {
            const std::lock_guard<std::mutex> lock(configMutex);
            localToken = token;
            localEnabled = enabled;
            localInterval = intervalSeconds;
            localCooldown = cooldownSeconds;
        }

        if (!localEnabled || localToken.isEmpty())
        {
            state.store(localEnabled ? 1 : 0);
            wait(250);
            continue;
        }

        const auto now = juce::Time::getMillisecondCounter();

        if (tokenRejected.load())
        {
            if (now < tokenRejectedUntilMs)
            {
                wait(250);
                continue;
            }
            tokenRejected.store(false);
            state.store(2);
        }

        flushReports(localToken);

        if (!resetOrphansDone)
        {
            if (!rpcResetOrphans(localToken))
            {
                wait(2000);
                continue;
            }
            resetOrphansDone = true;
            // dj_reset_orphans actualiza last_used_at del token y dj_poll
            // tiene rate-limit de 3 s: se espera antes del primer poll para
            // no consumir un ciclo en un RATE_LIMIT de arranque.
            nextPollAtMs = now + 4000;
        }

        if (now < nextPollAtMs)
        {
            wait(250);
            continue;
        }

        std::vector<QrCodeDjRequest> approved;
        juce::String pollError;
        if (!rpcPoll(localToken, approved, pollError))
        {
            if (pollError.containsIgnoreCase("TOKEN_INVALID"))
            {
                tokenRejected.store(true);
                tokenRejectedUntilMs = static_cast<juce::int64>(now) + tokenRejectPauseMs;
                state.store(4);
                Event ev;
                ev.type = Event::Type::TokenRejected;
                emit(ev);
            }
            nextPollAtMs = static_cast<juce::int64>(now) + static_cast<juce::int64>(localInterval) * 1000;
            wait(250);
            continue;
        }

        state.store(3);

        if (approved.empty() || busy.load())
        {
            nextPollAtMs = static_cast<juce::int64>(now) + static_cast<juce::int64>(localInterval) * 1000;
            wait(250);
            continue;
        }

        const auto req = approved.front();

        // Dedupe por título+artista en esta sesión → estado added instantáneo.
        if (processedKeys.find(songKey(req.title, req.artist)) != processedKeys.end())
        {
            report(req.requestId, "added", {}, {}, {});
            nextPollAtMs = static_cast<juce::int64>(now) + static_cast<juce::int64>(localInterval) * 1000;
            continue;
        }

        if (!rpcClaim(localToken, req.requestId))
        {
            // Otro claim concurrente o fila borrada: se descarta en silencio.
            juce::Logger::writeToLog("QrCodeDj claim rechazado: " + req.title);
            nextPollAtMs = static_cast<juce::int64>(now) + static_cast<juce::int64>(localInterval) * 1000;
            continue;
        }
        juce::Logger::writeToLog("QrCodeDj claim OK: " + req.title);

        busy.store(true);
        report(req.requestId, "queued", {}, {}, {});
        flushReports(localToken);
        processRequest(req, localToken);
        busy.store(false);
        processedKeys.insert(songKey(req.title, req.artist));

        nextClaimAtMs = static_cast<juce::int64>(now) + static_cast<juce::int64>(localCooldown) * 1000;
        nextPollAtMs = nextClaimAtMs;
    }
}

void QrCodeDjService::processRequest(const QrCodeDjRequest& req, const juce::String& localToken)
{
    juce::Logger::writeToLog("QrCodeDj procesando: " + req.title + " - " + req.artist);
    report(req.requestId, "searching", {}, {}, {});
    flushReports(localToken);

    auto results = YouTubeService::search(req.title + " " + req.artist);
    if (results.empty() && req.artist.isNotEmpty())
        results = YouTubeService::search(req.artist);
    juce::Logger::writeToLog("QrCodeDj búsqueda: "
                             + juce::String(results.size()) + " resultados para "
                             + req.title);

    if (results.empty())
    {
        report(req.requestId, "failed", {},
               juce::String::fromUTF8("No se encontró la canción en YouTube"), {});
        flushReports(localToken);
        return;
    }

    const YouTubeSearchResult* best = nullptr;
    int bestScore = 0;
    int secondScore = 0;
    for (const auto& r : results)
    {
        const int score = scoreResult(r, req.title, req.artist);
        if (best == nullptr || score > bestScore)
        {
            secondScore = bestScore;
            bestScore = score;
            best = &r;
        }
        else if (score > secondScore)
        {
            secondScore = score;
        }
    }

    if (best == nullptr || bestScore < 40
        || (bestScore < 60 && (bestScore - secondScore) < 20))
    {
        report(req.requestId, "failed", {},
               juce::String::fromUTF8("No se encontró una versión confiable"), {});
        flushReports(localToken);
        return;
    }

    report(req.requestId, "searching", best->id, {}, {});
    flushReports(localToken);
    juce::Logger::writeToLog("QrCodeDj descargando: " + best->id + " (" + best->title + ")");

    // Descarga a caché temporal (cacheOnly): el guardado en Descargas es
    // explícito abajo, así el pipeline no depende del toggle del usuario.
    // Los callbacks se despachan al hilo de mensajes y pueden llegar después
    // de salir de esta función (cancel/timer): estado en heap compartido.
    auto downloadDone = std::make_shared<juce::WaitableEvent>();
    auto cachedFile = std::make_shared<juce::File>();
    auto dlOk = std::make_shared<bool>(false);
    auto dlError = std::make_shared<juce::String>();
    auto progressPct = std::make_shared<std::atomic<int>>(0);

    YouTubeAudioDownloader::getInstance().downloadAudioAsync(
        best->id, req.title, req.artist,
        [progressPct](float progress, const juce::String&) {
            progressPct->store(static_cast<int>(juce::jlimit(0.0f, 100.0f, progress * 100.0f)));
        },
        [downloadDone, cachedFile, dlOk, dlError](const juce::File& file, bool success,
                                                  const juce::String& errorMsg) {
            *cachedFile = file;
            *dlOk = success;
            *dlError = errorMsg;
            downloadDone->signal();
        },
        true);

    int lastReported = -1;
    const auto startedAt = juce::Time::getMillisecondCounter();
    while (!downloadDone->wait(200))
    {
        if (threadShouldExit())
        {
            YouTubeAudioDownloader::getInstance().cancelDownload(best->id);
            return;
        }
        const int p = progressPct->load();
        if (p >= lastReported + 10 && p <= 100)
        {
            lastReported = p;
            report(req.requestId, "downloading", best->id, {}, p);
            flushReports(localToken);
        }
        if (juce::Time::getMillisecondCounter() - startedAt > downloadTimeoutMs)
        {
            YouTubeAudioDownloader::getInstance().cancelDownload(best->id);
            report(req.requestId, "failed", best->id,
                   juce::String::fromUTF8("La descarga tardó demasiado"), {});
            flushReports(localToken);
            return;
        }
    }

    if (!*dlOk || *cachedFile == juce::File())
    {
        report(req.requestId, "failed", best->id,
               dlError->isNotEmpty() ? *dlError : "Video no disponible", {});
        flushReports(localToken);
        return;
    }

    // Guardar en Descargas dispara el hook de la biblioteca (addTrack), que
    // toca UI: se ejecuta en el hilo de mensajes y acá solo se espera.
    auto savedDone = std::make_shared<juce::WaitableEvent>();
    auto savedFile = std::make_shared<juce::File>();
    const juce::String savedVideoId = best->id;
    juce::MessageManager::callAsync([savedDone, savedFile, savedVideoId, req]() {
        *savedFile = YouTubeAudioDownloader::saveCachedToDownloads(savedVideoId, req.title, req.artist);
        savedDone->signal();
    });
    if (!savedDone->wait(10000) || *savedFile == juce::File())
    {
        report(req.requestId, "failed", best->id,
               juce::String::fromUTF8("No se pudo guardar el archivo (¿disco lleno?)"), {});
        flushReports(localToken);
        return;
    }

    // Handshake con MainComponent: biblioteca + playlist + AutoMix.
    integrationOk.store(false);
    integrationAnswered.store(false);
    {
        const std::lock_guard<std::mutex> lock(integrationMutex);
        integrationError = {};
    }

    Event ready;
    ready.type = Event::Type::DownloadReady;
    ready.requestId = req.requestId;
    ready.title = req.title;
    ready.artist = req.artist;
    ready.file = *savedFile;
    emit(ready);

    const auto integrationStart = juce::Time::getMillisecondCounter();
    while (!integrationAnswered.load())
    {
        if (threadShouldExit()
            || juce::Time::getMillisecondCounter() - integrationStart > integrationTimeoutMs)
        {
            const std::lock_guard<std::mutex> lock(integrationMutex);
            integrationError = juce::String::fromUTF8("La integración con la biblioteca tardó demasiado");
            break;
        }
        wait(100);
    }

    {
        const std::lock_guard<std::mutex> lock(integrationMutex);
        if (integrationOk.load())
            report(req.requestId, "added", best->id, {}, {});
        else
            report(req.requestId, "failed", best->id,
                   integrationError.isNotEmpty() ? integrationError : "No se pudo agregar a la biblioteca",
                   {});
        juce::Logger::writeToLog(juce::String("QrCodeDj resultado final: ")
                                 + (integrationOk.load() ? "added" : "failed"));
    }
    flushReports(localToken);
}

void QrCodeDjService::notifyIntegrationDone(const juce::String&, bool ok, const juce::String& error)
{
    integrationOk.store(ok);
    {
        const std::lock_guard<std::mutex> lock(integrationMutex);
        integrationError = error;
    }
    integrationAnswered.store(true);
}

void QrCodeDjService::testConnection(std::function<void(bool, juce::String)> onDone)
{
    juce::String localToken;
    juce::String localUrl;
    {
        const std::lock_guard<std::mutex> lock(configMutex);
        localToken = token;
        localUrl = supabaseUrl;
    }

    if (localToken.isEmpty())
    {
        juce::MessageManager::callAsync([onDone]() {
            onDone(false, juce::String::fromUTF8("Falta el token de conexión"));
        });
        return;
    }

    juce::Thread::launch([localToken, localUrl, onDone]() {
        juce::DynamicObject::Ptr obj = new juce::DynamicObject();
        obj->setProperty("p_token", localToken);
        juce::URL url(rpcBase(localUrl) + "/rest/v1/rpc/dj_poll");
        url = url.withPOSTData(juce::JSON::toString(juce::var(obj.get())));
        std::unique_ptr<juce::InputStream> stream(url.createInputStream(
            juce::URL::InputStreamOptions(juce::URL::ParameterHandling::inAddress)
                .withConnectionTimeoutMs(httpTimeoutMs)
                .withExtraHeaders("apikey: " + juce::String(QrCodeDjConfig::anonKey) + "\r\n"
                                  "Authorization: Bearer " + juce::String(QrCodeDjConfig::anonKey) + "\r\n"
                                  "Content-Type: application/json\r\n"
                                  "Accept: application/json\r\n")));

        bool ok = false;
        juce::String message;
        if (stream == nullptr)
        {
            message = juce::String::fromUTF8("Sin conexión con el servidor");
        }
        else
        {
            const auto bodyText = stream->readEntireStreamAsString();
            int status = 0;
            if (auto* webStream = dynamic_cast<juce::WebInputStream*>(stream.get()))
                status = webStream->getStatusCode();
            if (status >= 200 && status < 300)
            {
                ok = true;
                message = juce::String::fromUTF8("Conexi\u00f3n OK \u2014 el servidor respondi\u00f3");
            }
            else
            {
                const auto json = juce::JSON::parse(bodyText);
                const auto msg = (json.isObject() && json.hasProperty("message"))
                                     ? json["message"].toString()
                                     : juce::String("HTTP ") + juce::String(status);
                ok = false;
                message = msg.containsIgnoreCase("TOKEN_INVALID")
                              ? juce::String::fromUTF8("Token rechazado: fue revocado o es inv\u00e1lido")
                              : msg;
            }
        }

        juce::MessageManager::callAsync([onDone, ok, message]() { onDone(ok, message); });
    });
}

int QrCodeDjService::scoreResult(const YouTubeSearchResult& r,
                                 const juce::String& queryTitle,
                                 const juce::String& queryArtist)
{
    int score = 0;

    const auto titleNorm = normalizeForMatch(r.title);
    const auto channelNorm = normalizeForMatch(r.artist);
    const auto titleTokens = queryTokens(normalizeForMatch(queryTitle));
    const auto artistTokens = queryTokens(normalizeForMatch(queryArtist));

    if (!titleTokens.isEmpty())
    {
        int covered = 0;
        for (const auto& t : titleTokens)
            if (titleNorm.contains(t))
                ++covered;
        if (covered == titleTokens.size())
        {
            score += 40;
        }
        else
        {
            // Jaccard entre tokens del query y tokens del título del resultado.
            const auto resultTokens = queryTokens(titleNorm);
            const int inter = [&]() {
                int n = 0;
                for (const auto& t : titleTokens)
                    if (titleNorm.contains(t))
                        ++n;
                return n;
            }();
            const int unionSize = static_cast<int>(titleTokens.size())
                                + juce::jmax(1, resultTokens.size()) - inter;
            if (unionSize > 0 && static_cast<double>(inter) / unionSize >= 0.6)
                score += 20;
        }
    }

    if (!artistTokens.isEmpty())
    {
        int covered = 0;
        for (const auto& t : artistTokens)
            if (titleNorm.contains(t) || channelNorm.contains(t))
                ++covered;
        if (covered == artistTokens.size())
            score += 30;
        else if (covered > 0)
            score += 10;
    }

    if (r.durationSeconds < 60)
        score -= 50;
    else if (r.durationSeconds > 12 * 60)
        score -= 30;

    if (channelNorm.contains("topic") || channelNorm.contains(normalizeForMatch(queryArtist)))
        score += 15;
    else if (channelNorm.contains("vevo"))
        score += 10;

    if (r.viewCount > 1)
        score += juce::jmin(10, static_cast<int>(std::log10(static_cast<double>(r.viewCount))));

    return score;
}

juce::String QrCodeDjService::normalizeForMatch(const juce::String& text)
{
    auto t = stripAccents(text);

    // Quita paréntesis/corchetes y su contenido ("(Official Video)", "[HD]").
    for (;;)
    {
        const int open = t.indexOfAnyOf("([");
        if (open < 0)
            break;
        const juce::juce_wchar openCh = t[open];
        const juce::juce_wchar closeCh = openCh == '(' ? ')' : ']';
        const int close = t.indexOfChar(open + 1, closeCh);
        if (close < 0)
            break;
        t = t.substring(0, open) + " " + t.substring(close + 1);
    }

    // Palabras de relleno que ensucian el match.
    static const char* filler[] = { "feat.", "feat", "ft.", "ft", "official", "audio",
                                    "video", "lyrics", "lyric", "remastered", "remaster",
                                    "hd", "hq", "explicit", "clean", "radio edit" };
    for (const auto* f : filler)
        t = t.replace(juce::String(" ") + f, " ").replace(juce::String(f) + " ", " ");

    return t.trim();
}

juce::String QrCodeDjService::songKey(const juce::String& title, const juce::String& artist)
{
    return normalizeForMatch(title) + "\u0000" + normalizeForMatch(artist);
}
