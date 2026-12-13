#include "MainComponent.h"
#include "../audio/SamplerBank.h"
#include "MidiModalComponent.h"
#include "SettingsModalComponent.h"
#include "GridEditorComponent.h"
#include "WelcomeModalComponent.h"
#include "CoverArtGenerator.h"
#include "../services/LanguageManager.h"
#include "../services/AIService.h"
#include "../services/YouTubeService.h"
#include "../services/PlaylistStore.h"
#include "QrCodeDjNotificationComponent.h"
#include <juce_audio_utils/juce_audio_utils.h>
#include <algorithm>
#include <cmath>
#include "UiPalette.h"
#include "UiTypeScale.h"
#include "AppFonts.h"

class UpdateNotificationComponent final : public juce::Component,
                                          private LanguageManager::Listener
{
public:
    UpdateNotificationComponent()
    {
        setVisible(false);
        setInterceptsMouseClicks(true, true);
        setMouseClickGrabsKeyboardFocus(false);
        titleLabel.setFont(juce::Font(juce::FontOptions(AppFonts::sansBold()).withHeight(UiType::heading)));
        versionLabel.setFont(juce::Font(juce::FontOptions(AppFonts::sansRegular()).withHeight(UiType::body)));
        statusLabel.setFont(juce::Font(juce::FontOptions(AppFonts::sansRegular()).withHeight(UiType::caption)));
        for (auto* label : { &titleLabel, &versionLabel, &statusLabel })
        {
            label->setBorderSize(juce::BorderSize<int>(0));
            label->setColour(juce::Label::textColourId, juce::Colour::fromRGB(200, 205, 215));
            addAndMakeVisible(*label);
        }
        titleLabel.setColour(juce::Label::textColourId, juce::Colours::white);
        statusLabel.setColour(juce::Label::textColourId, UiPalette::accentBright);

        for (auto* button : { &downloadButton, &laterButton, &closeButton })
        {
            button->setCornerRadius(6.0f);
            button->setFontSize(UiType::caption);
            button->setWantsKeyboardFocus(true);
            button->setCustomColours(juce::Colour::fromRGB(24, 26, 34),
                                     juce::Colour::fromRGB(200, 205, 215),
                                     UiPalette::accentBright,
                                     juce::Colour::fromRGB(24, 26, 34));
            addAndMakeVisible(*button);
        }
        downloadButton.setCustomColours(UiPalette::accentDim, juce::Colours::white,
                                        UiPalette::accentBright, UiPalette::accentDim);
        closeButton.setText(juce::String::fromUTF8("×"));
        closeButton.setFontSize(20.0f);
        downloadButton.setExplicitFocusOrder(1);
        laterButton.setExplicitFocusOrder(2);
        closeButton.setExplicitFocusOrder(3);
        downloadButton.onClick = [this] { startDownload(); };
        laterButton.onClick = [this] { dismiss(); };
        closeButton.onClick = [this] { dismiss(); };
        LanguageManager::getInstance().addListener(this);
        languageChanged();
    }

    ~UpdateNotificationComponent() override
    {
        LanguageManager::getInstance().removeListener(this);
    }

    void presentUpdate(const UpdateInfo& info)
    {
        if (dismissed || downloading)
            return;

        const bool newer = info.latestVersion.isNotEmpty()
            && UpdateService::isNewerVersion(info.latestVersion, UpdateService::getCurrentVersion());
        setVisible(newer);
        if (!newer)
            return;

        release = info;
        downloadFailed = false;
        languageChanged();
        toFront(false);
    }

    void clearAvailability()
    {
        if (!downloading)
            setVisible(false);
    }

    void paint(juce::Graphics& g) override
    {
        auto bounds = getLocalBounds().toFloat().reduced(0.5f);
        g.setColour(juce::Colour::fromRGB(24, 26, 34));
        g.fillRoundedRectangle(bounds, 10.0f);
        g.setColour(UiPalette::accent.withAlpha(0.55f));
        g.drawRoundedRectangle(bounds, 10.0f, 1.0f);
    }

    void resized() override
    {
        titleLabel.setBounds(18, 16, getWidth() - 64, 20);
        closeButton.setBounds(getWidth() - 40, 10, 30, 30);
        versionLabel.setBounds(18, 42, getWidth() - 36, 20);
        statusLabel.setBounds(18, 66, getWidth() - 36, 24);
        auto actions = getLocalBounds().reduced(16).removeFromBottom(32);
        downloadButton.setBounds(actions.removeFromLeft(104));
        actions.removeFromLeft(8);
        laterButton.setBounds(actions);
    }

    bool keyPressed(const juce::KeyPress& key) override
    {
        if (key != juce::KeyPress::escapeKey)
            return false;
        dismiss();
        return true;
    }

private:
    class ActionButton final : public DjButton
    {
        void paintButton(juce::Graphics& g, bool highlighted, bool down) override
        {
            DjButton::paintButton(g, highlighted, down);
            if (hasKeyboardFocus(false))
            {
                g.setColour(UiPalette::accentBright);
                g.drawRoundedRectangle(getLocalBounds().toFloat().reduced(2.0f), 5.0f, 1.5f);
            }
        }
    };

    void dismiss()
    {
        dismissed = true;
        setVisible(false);
    }

    void languageChanged() override
    {
        const auto title = LanguageManager::trUtf8("Nueva versión disponible", "New version available");
        titleLabel.setText(title, juce::dontSendNotification);
        setTitle(title);
        versionLabel.setText("DiscNativePro " + release.latestVersion, juce::dontSendNotification);
        const auto download = downloadFailed ? LanguageManager::trUtf8("Reintentar", "Retry")
                                             : LanguageManager::trUtf8("Descargar", "Download");
        const auto later = LanguageManager::trUtf8("Recordar más tarde", "Remind me later");
        downloadButton.setText(download);
        downloadButton.setTitle(download);
        laterButton.setText(later);
        laterButton.setTitle(later);
        closeButton.setTitle(LanguageManager::trUtf8("Cerrar y recordar más tarde", "Close and remind me later"));
        closeButton.setTooltip(closeButton.getTitle());
        const bool hasLink = release.downloadUrl.isNotEmpty() || release.pageUrl.isNotEmpty();
        downloadButton.setEnabled(!downloading && hasLink);
        juce::String status;
        if (downloading)
        {
            status = LanguageManager::trUtf8("Descargando…", "Downloading…");
            if (progress >= 0.0f)
                status += " " + juce::String(juce::roundToInt(progress * 100.0f)) + "%";
        }
        else if (downloadFailed)
            status = LanguageManager::trUtf8("No se pudo descargar. Podés reintentar.", "Download failed. Please try again.");
        else if (!hasLink)
            status = LanguageManager::trUtf8("Descarga no disponible.", "Download unavailable.");
        statusLabel.setText(status, juce::dontSendNotification);
    }

    void startDownload()
    {
        if (downloading || dismissed || !downloadButton.isEnabled())
            return;
        downloading = true;
        downloadFailed = false;
        progress = -1.0f;
        statusLabel.setTooltip({});
        languageChanged();
        juce::Component::SafePointer<UpdateNotificationComponent> safeThis(this);
        UpdateService::downloadAndOpenReleaseAsset(
            release.downloadUrl.isNotEmpty() ? release.downloadUrl : release.pageUrl,
            release.assetName,
            [safeThis](float value, const juce::String&)
            {
                if (safeThis == nullptr)
                    return;
                safeThis->progress = value;
                safeThis->languageChanged();
            },
            [safeThis](bool success, const juce::String& error, const juce::File& file)
            {
#if JUCE_WINDOWS
                if (success && file != juce::File()
                    && UpdateService::getInstallContext() == InstallContext::Kind::WinSetup)
                    UpdateService::setPendingInstallOnQuit(file.getFullPathName());
#else
                juce::ignoreUnused(file);
#endif
                if (safeThis == nullptr)
                    return;
                safeThis->downloading = false;
                if (success)
                {
                    safeThis->dismiss();
                    return;
                }
                safeThis->downloadFailed = true;
                safeThis->statusLabel.setTooltip(error);
                safeThis->languageChanged();
            });
    }

    juce::Label titleLabel, versionLabel, statusLabel;
    ActionButton downloadButton, laterButton, closeButton;
    UpdateInfo release;
    bool dismissed { false };
    bool downloading { false };
    bool downloadFailed { false };
    float progress { -1.0f };
};

namespace
{
// F12: alto de la fila decks+mixer en modo ONDA. Una sola constante porque
// libHeight y el recorte de la franja deben usar la misma base: si divergen,
// la fila KEY/BEAT GRID se come el déficit.
constexpr int kWaveDeckRowHeight = 300;

// P82: normaliza nombres para emparejar controladora MIDI ↔ dispositivo de audio
// sin depender de mayúsculas, espacios ni guiones ("DDJ-SB2" -> "ddjsb2").
juce::String normalizeDeviceToken(const juce::String& name)
{
    return name.toLowerCase().retainCharacters("abcdefghijklmnopqrstuvwxyz0123456789");
}
}

MainComponent::MainComponent()
    : midiManager(audioEngine),
      fxPanel(audioEngine.getMixer()),
      samplerPanel(audioEngine.getSampler(), audioEngine.getFormatManager(),
                   [this]() { return audioEngine.getSampleRate(); }),
      deck1(0, audioEngine.getDeck(0), audioEngine, UiPalette::accentBright),
      deck2(1, audioEngine.getDeck(1), audioEngine, juce::Colour::fromRGB(148, 163, 184)),
      mixer(audioEngine),
      library(audioEngine.getFormatManager()),
      precisionWaves(audioEngine.getDeck(0), audioEngine.getDeck(1))
{
    tooltipWindow = std::make_unique<juce::TooltipWindow>(this, 700);
    // Inicialización pesada diferida a un tick del message loop: la ventana ya
    // está pintada cuando arranca el audio, así un dispositivo que tarde o se
    // cuelgue no deja la app sin ventana visible.
    juce::Component::SafePointer<MainComponent> safeThis(this);
    juce::Timer::callAfterDelay(0, [safeThis]() {
        if (safeThis == nullptr)
            return;

        // Start CoreAudio low-latency engine
        safeThis->audioEngine.initialise();

        // Start USB MIDI Manager
        safeThis->midiManager.initialise();

        // P82: aplicar también si ya había una controladora conectada al arrancar.
        safeThis->updateAudioOutputForController();

        // Migrar credenciales legacy (settings.json en claro) al almacén seguro del sistema
        AIService::migrateLegacySecrets();
        YouTubeService::migrateLegacySecret();
    });

    // Recording action (WAV export in ~/Music/DiscPro_Recordings/)
    topBar.onRecClicked = [this]() {
        juce::String outPath;
        bool isRec = audioEngine.toggleRecording(outPath);
        if (isRec)
        {
            topBar.setRecordingState(true, 0.0);
        }
        else
        {
            topBar.setRecordingState(false, 0.0);
            if (outPath.isNotEmpty())
            {
                juce::AlertWindow::showMessageBoxAsync(
                    juce::AlertWindow::InfoIcon,
                    LanguageManager::trUtf8("Grabación Guardada", "Recording Saved"),
                    LanguageManager::trUtf8("Sesión de mezcla guardada con éxito en:\n\n", "Mix session successfully saved to:\n\n") + outPath
                    + LanguageManager::trUtf8("\n\nPuedes abrir la carpeta desde Preferencias > General.", "\n\nYou can open the folder from Preferences > General."));
            }
        }
    };

    // FX Panel toggle
    topBar.onFxClicked = [this]() {
        isFxPanelVisible = !isFxPanelVisible;
        topBar.setFxActive(isFxPanelVisible);
        fxPanel.setVisible(isFxPanelVisible);
        resized();
    };

    // Sampler Panel toggle (8 pads one-shot)
    topBar.onSmpClicked = [this]() { toggleSamplerPanel(); };

    // P48: vista de ondas de precision full-width (mismo patron FX/SMP)
    topBar.onWavesClicked = [this]() {
        isWavesViewVisible = !isWavesViewVisible;
        topBar.setWavesActive(isWavesViewVisible);
        precisionWaves.setVisible(isWavesViewVisible);
        mixer.setOndaMode(isWavesViewVisible);
        deck1.setOndaMode(isWavesViewVisible);
        deck2.setOndaMode(isWavesViewVisible);
        resized();
    };

    // Fullscreen toggle: mismo comportamiento que F11 (modo kiosco, que es el
    // que tapa la barra de tareas). Antes el boton usaba DocumentWindow::
    // setFullScreen() y por eso no se comportaba igual que la tecla.
    topBar.onFullscreenClicked = [this]() { toggleFullScreenMode(); };

    // Preferences modal
    topBar.onSettingsClicked = [this]() {
        openSettings(0);
    };

    addChildComponent(fxPanel);
    fxPanel.setVisible(isFxPanelVisible);
    topBar.setFxActive(isFxPanelVisible);
    addChildComponent(samplerPanel);
    samplerPanel.setVisible(isSamplerPanelVisible);
    topBar.setSmpActive(isSamplerPanelVisible);
    addChildComponent(precisionWaves);
    precisionWaves.setVisible(isWavesViewVisible);
    topBar.setWavesActive(isWavesViewVisible);
    addAndMakeVisible(topBar);
    addAndMakeVisible(deck1);
    addAndMakeVisible(mixer);
    addAndMakeVisible(deck2);

    // Connect Library load to Decks
    library.onLoadTrack = [this](int deckIndex, const juce::File& file) {
        if (deckIndex == 0)
            deck1.loadAudioFile(file);
        else
            deck2.loadAudioFile(file);
    };

    // Synchronize detected Deck BPM/Key back to Library and Automix queue
    deck1.onFileLoaded = [this](const juce::File& file, double detectedBpm) {
        library.updateTrackBpm(file, detectedBpm);
        library.updateTrackKey(file, deck1.getTrackKey());
    };
    deck2.onFileLoaded = [this](const juce::File& file, double detectedBpm) {
        library.updateTrackBpm(file, detectedBpm);
        library.updateTrackKey(file, deck2.getTrackKey());
    };

    // P16: editor de beat grid por deck
    deck1.onEditGrid = [this](int deckIndex) { openGridEditor(deckIndex); };
    deck2.onEditGrid = [this](int deckIndex) { openGridEditor(deckIndex); };

    // P45 (Notion #21): clic derecho en biblioteca → editar BPM/beat grid
    // sin pasar por la bandeja (deck de previsualización del motor).
    library.onEditTrackGrid = [this](const juce::File& file) {
        // Ya cargada en una bandeja: editor de esa bandeja, sin recargar.
        if (deck1.getCurrentFile() == file)
        {
            openGridEditor(0);
            return;
        }
        if (deck2.getCurrentFile() == file)
        {
            openGridEditor(1);
            return;
        }
        // Sin cargar: deck de previsualización (no toca bandejas visibles).
        auto& pv = audioEngine.getPreviewDeck();
        if (!pv.loadFile(file))
            return; // loadFile ya reporta su propio error de formato/lectura
        audioEngine.setPreviewActive(true);
        openGridEditorWindow(pv, -1, [this]() {
            audioEngine.getPreviewDeck().stop();
            audioEngine.setPreviewActive(false);
        });
    };

    library.onLoadYouTubeTrack = [this](int deckIndex, const YouTubeSearchResult& video) {
        if (deckIndex == 0)
            deck1.loadYouTubeVideo(video);
        else
            deck2.loadYouTubeVideo(video);
        // P78: re-enfocar el buscador tras cada carga para la siguiente búsqueda.
        library.refocusYouTubeSearch();
    };

    // P79: el caché es global por videoId, así que prefetchear con un deck alcanza para ambos.
    library.onPrefetchYouTubeTrack = [this](const YouTubeSearchResult& video) {
        deck1.prefetchYouTubeAudio(video);
    };

    library.onStartAutomix = [this](const std::vector<TrackItem>& tracks) {
        startAutomix(tracks);
    };
    library.onStopAutomix = [this]() {
        stopAutomix();
    };
    library.onSmartAutomix = [this]() {
        startSmartAutomix();
    };
    library.onAutomixQueueChanged = [this](const std::vector<TrackItem>& newQueue) {
        if (!automixActive)
            return;
        automixPlaylist = newQueue;
        if (automixPlaylist.empty())
        {
            stopAutomix();
            return;
        }
        int freeDeck = (automixActiveDeck == 0) ? 1 : 0;
        int nextIndex = automixCurrentIndex + 1;
        if (nextIndex >= 0 && nextIndex < (int)automixPlaylist.size())
        {
            if (freeDeck == 0)
                deck1.loadAudioFile(automixPlaylist[static_cast<size_t>(nextIndex)].file, DeckComponent::LoadOrigin::Automix);
            else
                deck2.loadAudioFile(automixPlaylist[static_cast<size_t>(nextIndex)].file, DeckComponent::LoadOrigin::Automix);
        }
    };
    library.onOpenSettings = [this](int targetTab) {
        openSettings(targetTab);
    };

    // Connect MIDI hardware browser and deck loader
    // P82: cada (re)conexión MIDI decide qué salida de audio usar.
    midiManager.onDevicesChanged = [this]() { updateAudioOutputForController(); };
    midiManager.onToggleSampler = [this]() { toggleSamplerPanel(); };
    midiManager.onSamplerPad = [this](int slot) {
        if (slot >= 0 && slot < SamplerBank::numSlots)
            audioEngine.getSampler().trigger(slot);
    };
    midiManager.onBrowseRotate = [this](int delta) {
        library.navigateBrowser(delta);
    };
    midiManager.onBrowseClick = [this]() {
        library.handleBrowseClick();
    };
    midiManager.onLoadTrack = [this](int deckIndex) {
        library.loadSelectedTrack(deckIndex);
    };
    midiManager.onPlayPause = [this](int deckIndex) {
        if (deckIndex == 0)
            deck1.togglePlayPause();
        else
            deck2.togglePlayPause();
    };
    midiManager.onCue = [this](int deckIndex) {
        if (deckIndex == 0)
            deck1.triggerCue();
        else
            deck2.triggerCue();
    };
    // P27: feedback LED — el follower de MidiManager consulta este proveedor.
    midiManager.setLedStateProvider([this](const juce::String& actionId) {
        const int d = actionId.contains("_d2") ? 1 : 0;
        auto& deck = audioEngine.getDeck(d);
        if (actionId.startsWith("deck") && actionId.contains("_play"))
            return deck.isPlaying();
        if (actionId.startsWith("mixer_cue"))
            return audioEngine.getMixer().getChannel(d).isCue();
        if (actionId.contains("_range"))
            return deck.isKeylock();
        if (actionId.contains("_slip"))
            return deck.isSlipEnabled();
        if (actionId.contains("_hotcue"))
        {
            const int idx = actionId.fromFirstOccurrenceOf("hotcue", false, false)
                                 .upToFirstOccurrenceOf("_d", false, false).getIntValue() - 1;
            return deck.hasHotCue(juce::jlimit(0, DeckPlayer::numHotCues - 1, idx));
        }
        if (actionId.contains("_stems_active"))
            return deck.isStemsMasterActive();
        return false;
    });
    // P15: performance (beat jump / loop roll / slip) via los decks de UI,
    // así el MIDI usa el mismo size selector que la pantalla.
    midiManager.onPerformanceAction = [this](int deckIndex, const juce::String& action) {
        auto& dc = (deckIndex == 0) ? deck1 : deck2;
        if (action == "jump_back")          dc.beatJump(-1);
        else if (action == "jump_fwd")      dc.beatJump(1);
        else if (action == "roll_start")    dc.startRoll();
        else if (action == "roll_release")  dc.releaseRoll();
        else if (action == "slip")          dc.toggleSlip();
    };

    addAndMakeVisible(library);
    updateNotification = std::make_unique<UpdateNotificationComponent>();
    addChildComponent(*updateNotification);

    qrNotification = std::make_unique<QrCodeDjNotificationComponent>();
    addChildComponent(*qrNotification);

    QrCodeDjService::getInstance().setListener(
        [safeThis](const QrCodeDjService::Event& ev) {
            if (safeThis != nullptr)
                safeThis->handleQrCodeDjEvent(ev);
        });
    QrCodeDjService::getInstance().start();

    setWantsKeyboardFocus(true);
    startTimerHz(30); // 30Hz for smooth crossfader and video mixing
    setSize(1360, 860);

    scheduleUpdateCheck();

    // P36: aviso de bienvenida en el primer arranque. Es una ventana propia
    // (no modal bloqueante): la app se puede seguir usando mientras esta abierta.
    juce::Timer::callAfterDelay(900, [safeThis]() {
        if (safeThis == nullptr)
            return;
        if (WelcomeModalComponent::shouldShowOnStartup())
            safeThis->showWelcomeDialog();
    });
}

MainComponent::~MainComponent()
{
    QrCodeDjService::getInstance().setListener(nullptr);
    QrCodeDjService::getInstance().stop();
    stopTimer();
    audioEngine.shutdown();
    CoverArtGenerator::clearCache();
}

void MainComponent::handleQrCodeDjEvent(const QrCodeDjService::Event& ev)
{
    if (ev.type == QrCodeDjService::Event::Type::TokenRejected)
    {
        qrNotification->showTokenRejected();
        return;
    }

    if (ev.type == QrCodeDjService::Event::Type::StatusChanged)
    {
        if (ev.state == "failed")
        {
            qrNotification->showFailure(ev.title, ev.error);
            return;
        }
        juce::String title;
        if (ev.state == "queued")
            title = LanguageManager::trUtf8("Pedido recibido", "Request received");
        else if (ev.state == "searching")
            title = LanguageManager::trUtf8("Buscando la canción…", "Searching for the song…");
        else if (ev.state == "downloading")
            title = LanguageManager::trUtf8("Descargando…", "Downloading…");
        else if (ev.state == "added")
            title = LanguageManager::trUtf8("Pedido listo", "Request ready");
        else
            return;
        juce::String detail = ev.title;
        if (ev.state == "downloading" && ev.progress >= 0)
            detail += " — " + juce::String(ev.progress) + " %";
        qrNotification->showStatus(title, detail, ev.progress);
        return;
    }

    if (ev.type != QrCodeDjService::Event::Type::DownloadReady)
        return;

    // Integración en el hilo de mensajes: biblioteca → playlist → AutoMix.
    auto item = library.addTrack(ev.file, "Descargas",
                                 YouTubeService::getDownloadsFolder().getFullPathName(), false);
    if (item.file == juce::File())
    {
        for (const auto& t : library.allLocalTrackItems())
            if (t.file == ev.file)
            {
                item = t;
                break;
            }
    }

    bool ok = item.file != juce::File();
    juce::String error;
    if (!ok)
    {
        error = LanguageManager::trUtf8("El archivo no entró en la biblioteca",
                                        "The file could not be added to the library");
    }
    else
    {
        auto& store = PlaylistStore::getInstance();
        juce::String playlistId;
        for (const auto& p : store.getPlaylists())
        {
            if (p.name == "Pedidos QRCodeDj")
            {
                playlistId = p.id;
                break;
            }
        }
        if (playlistId.isEmpty())
        {
            store.createPlaylist("Pedidos QRCodeDj");
            for (const auto& p : store.getPlaylists())
            {
                if (p.name == "Pedidos QRCodeDj")
                {
                    playlistId = p.id;
                    break;
                }
            }
        }
        if (playlistId.isNotEmpty())
        {
            store.addTrack(playlistId, ev.file.getFullPathName());
            library.refreshPlaylists();
        }

        library.addToAutomixQueue({ item });

        // addToAutomixQueue no dispara onAutomixQueueChanged: se replica el
        // preload del deck libre para que la cola siga viva si AutoMix corre.
        if (automixActive)
        {
            automixPlaylist = library.getAutomixQueue();
            const int freeDeck = (automixActiveDeck == 0) ? 1 : 0;
            const int nextIndex = automixCurrentIndex + 1;
            if (nextIndex >= 0 && nextIndex < (int)automixPlaylist.size())
            {
                if (freeDeck == 0)
                    deck1.loadAudioFile(automixPlaylist[static_cast<size_t>(nextIndex)].file,
                                        DeckComponent::LoadOrigin::Automix);
                else
                    deck2.loadAudioFile(automixPlaylist[static_cast<size_t>(nextIndex)].file,
                                        DeckComponent::LoadOrigin::Automix);
            }
        }
    }

    QrCodeDjService::getInstance().notifyIntegrationDone(ev.requestId, ok, error);
    if (ok)
        qrNotification->showTrackReady(ev.title, ev.artist);
    else
        qrNotification->showFailure(ev.title, error);
}

void MainComponent::updateAudioOutputForController()
{
    auto& dm = audioEngine.getDeviceManager();

    // Restauración común a los dos caminos (toggle apagado / sin controladora).
    auto restorePreviousDevice = [this, &dm]() {
        if (audioDeviceBeforeController.isEmpty())
            return;

        auto setup = dm.getAudioDeviceSetup();
        setup.outputDeviceName = audioDeviceBeforeController;
        setup.sampleRate = audioRateBeforeController;
        setup.bufferSize = audioBufferBeforeController;
        dm.setAudioDeviceSetup(setup, true);
        juce::Logger::writeToLog("P82: salida de audio restaurada a " + audioDeviceBeforeController);
        audioDeviceBeforeController.clear();
    };

    // Toggle OFF (default): nunca se toma el dispositivo de la controladora.
    if (!YouTubeService::isFollowControllerAudioEnabled())
    {
        restorePreviousDevice();
        return;
    }

    const auto& devices = midiManager.getConnectedDevices();

    // Sin controladora: devolver el dispositivo que había antes.
    if (devices.isEmpty())
    {
        restorePreviousDevice();
        return;
    }

    // Primera conexión: instantánea del dispositivo en uso antes de cambiarlo.
    if (audioDeviceBeforeController.isEmpty())
    {
        const auto current = dm.getAudioDeviceSetup();
        audioDeviceBeforeController = current.outputDeviceName;
        audioRateBeforeController = current.sampleRate;
        audioBufferBeforeController = current.bufferSize;
    }

    // Emparejamiento por nombre normalizado: "DDJ-SB2" -> "ddjsb2" cabe en
    // "DDJ-SB2 Audio" -> "ddjsb2audio".
    for (const auto& midiName : devices)
    {
        const juce::String token = normalizeDeviceToken(midiName);
        if (token.isEmpty())
            continue;

        for (auto* type : dm.getAvailableDeviceTypes())
        {
            for (const auto& audioName : type->getDeviceNames(false))
            {
                if (!normalizeDeviceToken(audioName).contains(token))
                    continue;

                // Ya está activo (p.ej. el arranque vuelve a llamar tras el callback):
                // no reabrir el dispositivo ni perder la instantánea guardada.
                if (dm.getAudioDeviceSetup().outputDeviceName == audioName)
                {
                    juce::Logger::writeToLog("P82: salida de audio ya en " + audioName);
                    return;
                }

                auto setup = dm.getAudioDeviceSetup();
                setup.outputDeviceName = audioName;
                setup.sampleRate = audioRateBeforeController;
                setup.bufferSize = audioBufferBeforeController;
                // outputChannels se conserva del setup actual (p.ej. salidas 3-4 del DDJ).
                dm.setAudioDeviceSetup(setup, true);
                juce::Logger::writeToLog("P82: salida de audio -> " + audioName
                                         + " (MIDI: " + midiName + ")");
                return;
            }
        }
    }

    // Ningún dispositivo de audio coincide: no se aplicó ningún cambio, así que
    // se descarta la instantánea para no restaurar algo innecesario después.
    audioDeviceBeforeController.clear();
}

void MainComponent::timerCallback()
{
    if (audioEngine.isRecording())
    {
        topBar.setRecordingState(true, audioEngine.getRecordingDuration());
    }

    // Video volume mixing: sync channel faders and crossfader to YouTube video players
    if (deck1.isVideoModeActive())
    {
        float ch1Fader = audioEngine.getMixer().getChannel(0).volumeFader.load();
        float xfader = audioEngine.getMixer().getCrossfader();
        float xfaderGain1 = (xfader <= 0.0f) ? 1.0f : (1.0f - xfader);
        float masterVol = audioEngine.getMixer().getMasterVolume();
        deck1.setVideoVolume(juce::jlimit(0.0f, 1.0f, ch1Fader * xfaderGain1 * masterVol));
    }
    if (deck2.isVideoModeActive())
    {
        float ch2Fader = audioEngine.getMixer().getChannel(1).volumeFader.load();
        float xfader = audioEngine.getMixer().getCrossfader();
        float xfaderGain2 = (xfader >= 0.0f) ? 1.0f : (1.0f + xfader);
        float masterVol = audioEngine.getMixer().getMasterVolume();
        deck2.setVideoVolume(juce::jlimit(0.0f, 1.0f, ch2Fader * xfaderGain2 * masterVol));
    }

    // Periodically update active track context for AI Match (~0.5s interval)
    static int aiContextTick = 0;
    if (++aiContextTick >= 15)
    {
        aiContextTick = 0;
        CurrentTrackContext ctx;
        float xfader = audioEngine.getMixer().getCrossfader();
        bool d1Playing = deck1.isPlaying() || deck1.isVideoPlayingActive();
        bool d2Playing = deck2.isPlaying() || deck2.isVideoPlayingActive();

        int activeDeckIdx = 0;
        if (d2Playing && !d1Playing)
            activeDeckIdx = 1;
        else if (d1Playing && !d2Playing)
            activeDeckIdx = 0;
        else
            activeDeckIdx = (xfader > 0.0f) ? 1 : 0;

        auto& activeDeckComp = (activeDeckIdx == 0) ? deck1 : deck2;
        if (activeDeckComp.isLoaded())
        {
            ctx.activeDeck = activeDeckIdx;
            ctx.title = activeDeckComp.getTrackTitle();
            ctx.artist = activeDeckComp.getTrackArtist();
            ctx.bpm = activeDeckComp.getBpm();
            ctx.key = activeDeckComp.getTrackKey();
            ctx.isVideo = activeDeckComp.isVideoModeActive();
            ctx.videoId = activeDeckComp.getVideoId();
            library.updateActiveTrackContext(ctx);
        }
    }

    if (!automixActive)
        return;

    if (automixTransitioning)
    {
        // Animate crossfader gradually — each call to setCrossfader triggers
        // applyTempoBlend (BPM sync) and alignBeatPhase (kick alignment) automatically
        float current = audioEngine.getMixer().getCrossfader();
        current += automixCrossfaderStep;

        bool reachedTarget = (automixCrossfaderStep > 0.0f)
                                 ? (current >= automixCrossfaderTarget)
                                 : (current <= automixCrossfaderTarget);

        if (reachedTarget)
        {
            current = automixCrossfaderTarget;
            automixTransitioning = false;

            // Transition complete — the previous deck is now silent
            // Preload next track into the now-free deck
            int freeDeck = (automixActiveDeck == 0) ? 1 : 0;
            int nextIndex = automixCurrentIndex + 1;
            if (nextIndex < (int)automixPlaylist.size())
            {
                if (freeDeck == 0)
                    deck1.loadAudioFile(automixPlaylist[static_cast<size_t>(nextIndex)].file, DeckComponent::LoadOrigin::Automix);
                else
                    deck2.loadAudioFile(automixPlaylist[static_cast<size_t>(nextIndex)].file, DeckComponent::LoadOrigin::Automix);
            }
        }

        audioEngine.setCrossfader(current);
    }
    else
    {
        // Monitor active deck position — trigger advance when ≤15 seconds remain
        auto& activeDeckPlayer = audioEngine.getDeck(automixActiveDeck);
        if (activeDeckPlayer.isLoaded() && activeDeckPlayer.isPlaying())
        {
            double remaining = activeDeckPlayer.getLengthInSeconds() - activeDeckPlayer.getPosition();
            if (remaining <= 15.0 && remaining > 0.0)
            {
                automixAdvance();
            }
        }
        else if (activeDeckPlayer.isLoaded() && !activeDeckPlayer.isPlaying()
                 && activeDeckPlayer.getPosition() >= activeDeckPlayer.getLengthInSeconds() - 0.1)
        {
            // Track ended naturally without triggering advance (very short tracks)
            automixAdvance();
        }
    }
}

bool MainComponent::keyPressed(const juce::KeyPress& key)
{
    // Pantalla completa: F11 y el boton de la barra usan el mismo camino.
    if (key.getKeyCode() == juce::KeyPress::F11Key)
    {
        toggleFullScreenMode();
        return true;
    }

    if (key.getKeyCode() == juce::KeyPress::escapeKey)
    {
        if (juce::Desktop::getInstance().getKioskModeComponent() != nullptr)
        {
            juce::Desktop::getInstance().setKioskModeComponent (nullptr);
            return true;
        }
    }
    // Recording toggle shortcut: Cmd+R (macOS) / Ctrl+R (Windows/Linux)
    if (key.getModifiers().isCommandDown() && (key.getKeyCode() == 'r' || key.getKeyCode() == 'R'))
    {
        if (topBar.onRecClicked)
            topBar.onRecClicked();
        return true;
    }

    auto text = key.getTextDescription().toLowerCase();
    char c = (text.length() == 1) ? static_cast<char>(text[0]) : '\0';

    // Deck 1 Shortcuts
    if (c == 'q')
    {
        deck1.togglePlayPause();
        return true;
    }
    if (c == 'w')
    {
        deck1.triggerCue();
        return true;
    }

    // Deck 2 Shortcuts
    if (c == 'p')
    {
        deck2.togglePlayPause();
        return true;
    }
    if (c == 'o')
    {
        deck2.triggerCue();
        return true;
    }

    // Crossfader Shortcuts
    if (c == 'x') { audioEngine.setCrossfader(-1.0f); return true; }
    if (c == 'c') { audioEngine.setCrossfader(0.0f); return true; }
    if (c == 'v') { audioEngine.setCrossfader(1.0f); return true; }

    return false;
}

void MainComponent::paint(juce::Graphics& g)
{
    // DiscPro #0c0d10 dark theme
    g.fillAll(juce::Colour::fromRGB(12, 13, 16));
}

void MainComponent::resized()
{
    auto area = getLocalBounds();

    // 1. Top Bar header (40px)
    topBar.setBounds(area.removeFromTop(40));

    float totalRemainingHeight = static_cast<float>(area.getHeight());
    int libHeight = juce::jlimit(190, 480, static_cast<int>(totalRemainingHeight * (isFxPanelVisible ? 0.35f : 0.41f)));
    // P58: en modo ONDA la fila decks+mixer tiene altura fija (~300 px) y
    // todo lo demas va al browser (sin bajar de su minimo de 190 px).
    if (isWavesViewVisible)
    {
        const int bottomExtras = (isFxPanelVisible ? 54 : 0) + (isSamplerPanelVisible ? 76 : 0);
        // F12: la fila vuelve a 300 px (P75 la habia bajado a 260 para darle
        // 40 px al browser); con 260 el peor caso del deck (secciones + stems)
        // no cabe y la fila KEY/BEAT GRID quedaba en ~4 px.
        // ONDA: la franja de ondas se calcula UNA sola vez sobre el alto total
        // (tras la top bar) y se reutiliza al colocar precisionWaves más abajo.
        // Antes había dos cálculos (wavesH aquí y wavesHeight abajo sobre un
        // area ya reducido) y la diferencia quedaba como hueco ocioso entre
        // el sampler y las bandejas.
        wavesHeight = juce::jlimit(105, 150, static_cast<int>(area.getHeight()) * 3 / 10);
        libHeight = juce::jmax(190, static_cast<int>(area.getHeight()) - wavesHeight - 6
                                       - kWaveDeckRowHeight - bottomExtras - 8); // 8 = area.reduce(6,4)
    }
    library.setBounds(area.removeFromBottom(libHeight));

    // 3. Optional FX Strip (54px) directly below Decks/Mixer and above Library (djay Pro style)
    if (isFxPanelVisible)
    {
        fxPanel.setBounds(area.removeFromBottom(54).reduced(6, 2));
    }

    // 3b. Optional Sampler Strip (76px) above Library
    if (isSamplerPanelVisible)
    {
        samplerPanel.setBounds(area.removeFromBottom(76).reduced(6, 2));
    }

    // 4. Center workspace: Deck 1 (left), Center Mixer, Deck 2 (right)
    area.reduce(6, 4);

    // P48: franja de ondas full-width arriba del workspace; decks y mixer
    // quedan debajo con el alto restante (proporciones sujetas a iteracion
    // visual con el usuario).
    if (isWavesViewVisible)
    {
        precisionWaves.setBounds(area.removeFromTop(wavesHeight));
        area.removeFromTop(6);
        // F12: la fila decks+mixer usa kWaveDeckRowHeight (300 px), la misma
        // base que libHeight; el browser se queda con el resto.
        area = area.removeFromTop(juce::jmin(kWaveDeckRowHeight, area.getHeight()));
    }

    // P60: en ONDA el centro se comprime (180 px) y las bandejas crecen.
    int mixerWidth = isWavesViewVisible ? 372 : 508; // 96 + centro + 96
    int deckWidth = (area.getWidth() - mixerWidth - 12) / 2;

    deck1.setBounds(area.removeFromLeft(deckWidth));
    area.removeFromLeft(6);

    mixer.setBounds(area.removeFromLeft(mixerWidth));
    area.removeFromLeft(6);

    deck2.setBounds(area);

    auto notificationArea = getLocalBounds().reduced(16);
    const int notificationWidth = juce::jmin(340, notificationArea.getWidth());
    updateNotification->setBounds(notificationArea.getRight() - notificationWidth,
                                  notificationArea.getBottom() - 150, notificationWidth, 150);
    qrNotification->setBounds(notificationArea.getRight() - notificationWidth,
                              notificationArea.getBottom() - 150 - 6 - 96,
                              notificationWidth, 96);
}

void MainComponent::toggleSamplerPanel()
{
    isSamplerPanelVisible = !isSamplerPanelVisible;
    topBar.setSmpActive(isSamplerPanelVisible);
    samplerPanel.setVisible(isSamplerPanelVisible);
    resized();
}

void MainComponent::startAutomix(const std::vector<TrackItem>& tracks)
{
    if (tracks.empty())
        return;

    automixPlaylist = tracks;
    automixTransitioning = false;
    automixActive = true;

    // Activate Tempo Blend for automatic BPM synchronization
    audioEngine.setTempoBlend(true);

    bool d1Playing = deck1.isPlaying() || deck1.isVideoPlayingActive() || audioEngine.getDeck(0).isPlaying();
    bool d2Playing = deck2.isPlaying() || deck2.isVideoPlayingActive() || audioEngine.getDeck(1).isPlaying();

    if (d1Playing || d2Playing)
    {
        // A deck is already playing music: do not interrupt or wipe it!
        int playingDeck = 0;
        if (d2Playing && !d1Playing)
            playingDeck = 1;
        else if (d1Playing && !d2Playing)
            playingDeck = 0;
        else
            playingDeck = (audioEngine.getMixer().getCrossfader() > 0.0f) ? 1 : 0;

        int otherDeck = (playingDeck == 0) ? 1 : 0;

        // Ensure crossfader is fully open on the deck currently playing
        audioEngine.setCrossfader((playingDeck == 0) ? -1.0f : 1.0f);

        // Preload first automix track into the other (idle) deck in paused/cue state
        if (otherDeck == 0)
            deck1.loadAudioFile(automixPlaylist[0].file, DeckComponent::LoadOrigin::Automix);
        else
            deck2.loadAudioFile(automixPlaylist[0].file, DeckComponent::LoadOrigin::Automix);

        automixActiveDeck = playingDeck;
        automixCurrentIndex = -1; // Indicates current playing track is user's original song; next transition will play automixPlaylist[0]
        library.setAutomixPlayingIndex(-1);
    }
    else
    {
        // Cold start from silence: load track 0 in Deck 1 and start immediately
        automixActiveDeck = 0;
        automixCurrentIndex = 0;
        deck1.loadAudioFile(automixPlaylist[0].file, DeckComponent::LoadOrigin::Automix);
        audioEngine.getDeck(0).play();
        audioEngine.setCrossfader(-1.0f);

        if (automixPlaylist.size() >= 2)
        {
            deck2.loadAudioFile(automixPlaylist[1].file, DeckComponent::LoadOrigin::Automix);
        }

        library.setAutomixPlayingIndex(0);
    }

    library.setAutomixRunning(true);
}

void MainComponent::stopAutomix()
{
    automixActive = false;
    automixTransitioning = false;
    automixCurrentIndex = -1;
    automixPlaylist.clear();

    library.setAutomixRunning(false);
    library.setAutomixPlayingIndex(-1);
    library.clearAutomixQueue();
}

namespace
{
// Camelot Wheel harmonic compatibility:
// Same key, relative major/minor (e.g. 8A <-> 8B), or +/- 1 modulo 12 (e.g. 8A <-> 9A, 12A <-> 1A)
bool areCamelotKeysCompatible(const juce::String& k1, const juce::String& k2)
{
    if (k1.isEmpty() || k2.isEmpty() || k1 == "--" || k2 == "--" || k1 == "YT" || k2 == "YT")
        return false;

    auto s1 = k1.trim().toUpperCase();
    auto s2 = k2.trim().toUpperCase();
    if (s1 == s2)
        return true;

    int num1 = s1.retainCharacters("0123456789").getIntValue();
    int num2 = s2.retainCharacters("0123456789").getIntValue();
    juce::String let1 = s1.retainCharacters("AB");
    juce::String let2 = s2.retainCharacters("AB");

    if (num1 < 1 || num1 > 12 || num2 < 1 || num2 > 12 || let1.isEmpty() || let2.isEmpty())
        return false;

    // Same number, relative major/minor (e.g. 8A <-> 8B)
    if (num1 == num2 && let1 != let2)
        return true;

    // Same letter, +/- 1 modulo 12 (e.g. 12 <-> 1, 8 <-> 9)
    if (let1 == let2)
    {
        int diff = std::abs(num1 - num2);
        if (diff == 1 || diff == 11)
            return true;
    }

    return false;
}

// Scorer for local candidate tracks: prioritizes artist affinity, same folder/genre, BPM proximity, and harmonic key
int scoreTrackCandidate(const TrackItem& candidate,
                       const juce::String& currentTitle,
                       const juce::String& currentArtist,
                       double currentBpm,
                       const juce::String& currentKey,
                       const juce::String& currentFolder)
{
    juce::ignoreUnused(currentTitle);
    int score = 0;
    auto candArtist = candidate.artist.trim().toLowerCase();
    auto curArtist = currentArtist.trim().toLowerCase();

    // 1. Artist affinity
    if (curArtist.isNotEmpty() && candArtist.isNotEmpty())
    {
        if (candArtist == curArtist)
            score += 60;
        else if (candArtist.contains(curArtist) || curArtist.contains(candArtist))
            score += 45;
    }

    // 2. Folder / Genre affinity
    if (currentFolder.isNotEmpty() && candidate.folder.isNotEmpty() && candidate.folder != "Todas las Pistas")
    {
        if (candidate.folder.equalsIgnoreCase(currentFolder))
            score += 35;
    }

    // 3. BPM proximity with Half-Time / Double-Time modular compatibility
    if (currentBpm > 20.0 && candidate.bpm > 20.0)
    {
        double candNorm = AudioEngine::normalizeBpmTo(candidate.bpm, currentBpm);
        double diffDirect = std::abs(candNorm - currentBpm) / currentBpm;

        if (diffDirect <= 0.04)
            score += 25;
        else if (diffDirect <= 0.08)
            score += 18;
        else if (diffDirect <= 0.15)
            score += 8;
    }

    // 4. Harmonic Key (Camelot)
    if (areCamelotKeysCompatible(currentKey, candidate.key))
    {
        if (candidate.key.equalsIgnoreCase(currentKey))
            score += 20;
        else
            score += 15;
    }

    return score;
}

// Flexible matching between AI recommendation and candidate track item
bool trackMatchesRecommendation(const TrackItem& track,
                                const juce::String& recTitle,
                                const juce::String& recArtist)
{
    auto rTitle = recTitle.toLowerCase().trim();
    auto rArtist = recArtist.toLowerCase().trim();
    if (rTitle.isEmpty())
        return false;

    auto tTitle = track.title.toLowerCase().trim();
    auto tArtist = track.artist.toLowerCase().trim();
    auto fileName = track.file.getFileNameWithoutExtension().toLowerCase();

    // 1. Direct title contains or filename contains
    if (tTitle.isNotEmpty() && (tTitle.contains(rTitle) || rTitle.contains(tTitle)))
        return true;
    if (fileName.contains(rTitle))
        return true;

    // 2. Artist match + partial title
    if (rArtist.isNotEmpty() && (tArtist.contains(rArtist) || rArtist.contains(tArtist) || fileName.contains(rArtist)))
    {
        auto prefix = rTitle.substring(0, std::min(5, rTitle.length()));
        if (prefix.isNotEmpty() && (tTitle.contains(prefix) || fileName.contains(prefix)))
            return true;
    }

    return false;
}
} // namespace

void MainComponent::startSmartAutomix()
{
    if (smartAutomixBusy)
        return;

    // Deck activo (misma lógica del timer): el que suena manda.
    float xfader = audioEngine.getMixer().getCrossfader();
    bool d1Playing = deck1.isPlaying() || deck1.isVideoPlayingActive();
    bool d2Playing = deck2.isPlaying() || deck2.isVideoPlayingActive();
    int activeDeckIdx = 0;
    if (d2Playing && !d1Playing)
        activeDeckIdx = 1;
    else if (d1Playing && !d2Playing)
        activeDeckIdx = 0;
    else
        activeDeckIdx = (xfader > 0.0f) ? 1 : 0;

    auto& activeDeckComp = (activeDeckIdx == 0) ? deck1 : deck2;
    if (!activeDeckComp.isLoaded())
    {
        library.setQueueMessage(LanguageManager::trUtf8("Pon un tema a sonar y pulsa AutoMix IA",
                                                        "Play a track, then press Smart AutoMix"));
        return;
    }

    auto items = library.allLocalTrackItems();
    if (items.empty())
    {
        library.setQueueMessage(LanguageManager::trUtf8("Tu biblioteca local está vacía (PC o USB)",
                                                        "Your local library is empty (PC or USB)"));
        return;
    }

    const juce::File playingFile = audioEngine.getDeck(activeDeckIdx).getCurrentFile();
    auto currentTitle = activeDeckComp.getTrackTitle();
    auto currentArtist = activeDeckComp.getTrackArtist();
    double currentBpm = activeDeckComp.getBpm();
    auto currentKey = activeDeckComp.getTrackKey();

    // Detect folder of playing track
    juce::String currentFolder;
    for (const auto& it : items)
    {
        if (!playingFile.getFullPathName().isEmpty() && it.file == playingFile)
        {
            currentFolder = it.folder;
            if (currentArtist.isEmpty() || currentArtist == "Artista Local")
                currentArtist = it.artist;
            if (currentTitle.isEmpty())
                currentTitle = it.title;
            break;
        }
    }
    if (currentFolder.isEmpty() && playingFile.exists())
    {
        currentFolder = playingFile.getParentDirectory().getFileName();
    }

    std::vector<TrackItem> validCandidates;
    validCandidates.reserve(items.size());
    for (const auto& item : items)
    {
        if (!playingFile.getFullPathName().isEmpty() && item.file == playingFile)
            continue;

        // Ignorar audios de menos de 1 minuto (60 segundos) para excluir samples, loops y jingles
        double dur = item.duration;
        if (dur <= 0.0 && item.file.existsAsFile())
        {
            if (auto r = std::unique_ptr<juce::AudioFormatReader>(audioEngine.getFormatManager().createReaderFor(item.file)))
                dur = (double)r->lengthInSamples / r->sampleRate;
        }
        if (dur > 0.0 && dur < 60.0)
            continue;

        validCandidates.push_back(item);
    }

    if (validCandidates.empty())
    {
        library.setQueueMessage(LanguageManager::trUtf8("No hay más pistas en tu biblioteca para continuar el AutoMix",
                                                        "No more tracks in your library to continue AutoMix"));
        return;
    }

    // Score and rank all candidate tracks
    struct ScoredTrack {
        int score;
        int originalIndex;
        TrackItem item;
    };
    std::vector<ScoredTrack> scored;
    scored.reserve(validCandidates.size());
    for (size_t i = 0; i < validCandidates.size(); ++i)
    {
        int s = scoreTrackCandidate(validCandidates[i], currentTitle, currentArtist, currentBpm, currentKey, currentFolder);
        scored.push_back({ s, (int)i, validCandidates[i] });
    }

    std::stable_sort(scored.begin(), scored.end(), [](const ScoredTrack& a, const ScoredTrack& b) {
        return a.score > b.score;
    });

    std::vector<TrackItem> fallbackCandidates;
    fallbackCandidates.reserve(10);
    for (size_t i = 0; i < std::min((size_t)10, scored.size()); ++i)
        fallbackCandidates.push_back(scored[i].item);

    // If AI is not configured or disabled, start local harmonic automix immediately
    if (!AIService::isEnabled() || !AIService::isConfigured())
    {
        library.setAutomixQueue(fallbackCandidates);
        library.setQueueMessage(
            LanguageManager::trUtf8("AutoMix Local (IA no configurada): armada por afinidad y armonía",
                                    "Local AutoMix (AI not configured): built by affinity & harmony"));
        startAutomix(fallbackCandidates);
        return;
    }

    CurrentTrackContext ctx;
    ctx.activeDeck = activeDeckIdx;
    ctx.title = currentTitle;
    ctx.artist = currentArtist;
    ctx.bpm = currentBpm;
    ctx.key = currentKey;
    ctx.isVideo = activeDeckComp.isVideoModeActive();
    ctx.videoId = activeDeckComp.getVideoId();

    // Populate top ~30 library candidates for AI
    size_t numToPass = std::min((size_t)30, scored.size());
    ctx.libraryCandidates.reserve(numToPass);
    for (size_t i = 0; i < numToPass; ++i)
    {
        CandidateTrackInfo info;
        info.index = (int)(i + 1);
        info.title = scored[i].item.title;
        info.artist = scored[i].item.artist;
        info.bpm = scored[i].item.bpm;
        info.key = scored[i].item.key;
        info.folder = scored[i].item.folder;
        ctx.libraryCandidates.push_back(std::move(info));
    }

    smartAutomixBusy = true;
    library.setSmartBusy(true);

    juce::Component::SafePointer<MainComponent> safeThis(this);
    AIService::requestRecommendationsAsync(ctx, [safeThis, fallback = std::move(fallbackCandidates), allCandidates = std::move(validCandidates)](
            const std::vector<AIRecommendation>& recs, const juce::String& errorMsg) {
        if (safeThis == nullptr)
            return;
        safeThis->smartAutomixBusy = false;
        safeThis->library.setSmartBusy(false);

        std::vector<TrackItem> matched;

        // If AI succeeded with recommendations, match them against candidates
        if (errorMsg.isEmpty() && !recs.empty())
        {
            for (const auto& r : recs)
            {
                if ((int)matched.size() >= 10)
                    break;

                for (const auto& cand : allCandidates)
                {
                    bool alreadyIn = false;
                    for (const auto& m : matched)
                    {
                        if (m.file == cand.file)
                        {
                            alreadyIn = true;
                            break;
                        }
                    }
                    if (alreadyIn)
                        continue;

                    if (trackMatchesRecommendation(cand, r.title, r.artist))
                    {
                        matched.push_back(cand);
                        break;
                    }
                }
            }
        }

        // Fallback: If AI returned 0 matches, errored or timed out, use top local candidates
        if (matched.empty())
        {
            matched = fallback;
            safeThis->library.setAutomixQueue(matched);
            safeThis->library.setQueueMessage(
                LanguageManager::trUtf8("AutoMix Local: Selección por afinidad, tempo y tonalidad (",
                                        "Local AutoMix: Selected by affinity, tempo & key (")
                + juce::String((int)matched.size())
                + LanguageManager::trUtf8(" pistas)", " tracks)"));
            safeThis->startAutomix(matched);
            return;
        }

        // If AI returned fewer than 10 tracks, complete with top local fallback candidates
        if ((int)matched.size() < 10 && !fallback.empty())
        {
            for (const auto& fb : fallback)
            {
                if ((int)matched.size() >= 10)
                    break;
                bool alreadyIn = false;
                for (const auto& m : matched)
                {
                    if (m.file == fb.file)
                    {
                        alreadyIn = true;
                        break;
                    }
                }
                if (!alreadyIn)
                    matched.push_back(fb);
            }
        }

        safeThis->library.setAutomixQueue(matched);
        safeThis->library.setQueueMessage(
            LanguageManager::trUtf8("AutoMix IA: ", "Smart AutoMix: ")
            + juce::String((int)matched.size())
            + LanguageManager::trUtf8(" pistas seleccionadas", " tracks selected"));
        safeThis->startAutomix(matched);
    });
}

void MainComponent::automixAdvance()
{
    if (!automixActive)
        return;

    // Check if there's a next track to transition to
    int nextTrackIndex = automixCurrentIndex + 1;
    if (nextTrackIndex >= (int)automixPlaylist.size())
    {
        // No more tracks — let the last one finish naturally, then stop
        automixActive = false;
        automixTransitioning = false;

        // Wait for current track to end, then clean up
        juce::Timer::callAfterDelay(1000, [this]() {
            library.setAutomixRunning(false);
            library.setAutomixPlayingIndex(-1);
            library.clearAutomixQueue();
        });
        return;
    }

    // Determine which deck to transition TO
    int nextDeck = (automixActiveDeck == 0) ? 1 : 0;

    // The next track should already be preloaded in nextDeck — start playing it
    audioEngine.getDeck(nextDeck).play();

    // Configure crossfader animation:
    // ~8 seconds at 10Hz = 80 steps, crossfader range is 2.0 (-1 to +1) so step ≈ 0.025
    if (automixActiveDeck == 0)
    {
        // Transitioning from Deck 1 (-1.0) to Deck 2 (+1.0)
        automixCrossfaderTarget = 1.0f;
        automixCrossfaderStep = 0.025f;
    }
    else
    {
        // Transitioning from Deck 2 (+1.0) to Deck 1 (-1.0)
        automixCrossfaderTarget = -1.0f;
        automixCrossfaderStep = -0.025f;
    }

    automixTransitioning = true;
    automixActiveDeck = nextDeck;
    automixCurrentIndex = nextTrackIndex;
    library.setAutomixPlayingIndex(automixCurrentIndex);
}

void MainComponent::openSettings(int targetTab)
{
    if (settingsWindow != nullptr)
    {
        if (auto* content = dynamic_cast<SettingsModalComponent*>(settingsWindow->getContentComponent()))
            content->setActiveTab(targetTab);

        settingsWindow->toFront(true);
        return;
    }

    auto* modal = new SettingsModalComponent(audioEngine, midiManager, targetTab);
    juce::DialogWindow::LaunchOptions opt;
    opt.dialogTitle = LanguageManager::trUtf8("Preferencias de DiscNativePro", "DiscNativePro Preferences");
    opt.dialogBackgroundColour = juce::Colour::fromRGB(26, 29, 38);
    opt.content.setOwned(modal);
    opt.resizable = false;
    opt.useNativeTitleBar = true;
    opt.escapeKeyTriggersCloseButton = true;
    settingsWindow = opt.launchAsync();

    modal->onDownloadsFolderChanged = [this]() {
        library.scanDownloadsFolder();
    };

    juce::Component::SafePointer<MainComponent> safeThis(this);
    modal->onUpdateAvailabilityChanged = [safeThis](bool available) {
        if (safeThis != nullptr && !available)
            safeThis->updateNotification->clearAvailability();
    };

    // P36: el aviso de bienvenida se puede reabrir desde Preferencias > General.
    modal->onShowWelcome = [this]() {
        showWelcomeDialog();
    };

    modal->onClose = [this]() {
        if (settingsWindow != nullptr)
        {
            settingsWindow->closeButtonPressed();
        }
    };
}

void MainComponent::showWelcomeDialog()
{
    if (welcomeWindow != nullptr)
    {
        welcomeWindow->toFront(true);
        return;
    }

    auto* modal = new WelcomeModalComponent();
    juce::DialogWindow::LaunchOptions opt;
    opt.dialogTitle = LanguageManager::trUtf8("Bienvenido a DiscNativePro", "Welcome to DiscNativePro");
    opt.dialogBackgroundColour = juce::Colour::fromRGB(26, 29, 38);
    opt.content.setOwned(modal);
    opt.resizable = false;
    opt.useNativeTitleBar = true;
    opt.escapeKeyTriggersCloseButton = true;
    welcomeWindow = opt.launchAsync();

    modal->onDismiss = [this]() {
        if (welcomeWindow != nullptr)
            welcomeWindow->closeButtonPressed();
    };
}

void MainComponent::openGridEditor(int deckIndex)
{
    openGridEditorWindow(audioEngine.getDeck(deckIndex), deckIndex, {});
}

// P45 (Notion #21): editor de beat grid sobre cualquier DeckPlayer — bandeja
// real (deckNumber 0/1) o deck de previsualización (deckNumber -1, título sin
// número). extraCleanup libera recursos del preview al cerrar la ventana.
void MainComponent::openGridEditorWindow(DeckPlayer& deck, int deckNumber,
                                         std::function<void()> extraCleanup)
{
    if (gridWindow != nullptr)
    {
        gridWindow->toFront(true);
        return;
    }

    auto* modal = new GridEditorComponent(deck, audioEngine, deckNumber);
    modal->setSize(720, 440);
    juce::DialogWindow::LaunchOptions opt;
    opt.dialogTitle = deckNumber >= 0
        ? LanguageManager::trUtf8("Editor de Beat Grid — Deck ", "Beat Grid Editor — Deck ")
          + juce::String(deckNumber + 1)
        : LanguageManager::trUtf8("Editor de Beat Grid", "Beat Grid Editor");
    opt.dialogBackgroundColour = juce::Colour::fromRGB(20, 22, 30);
    opt.content.setOwned(modal);
    opt.resizable = false;
    opt.useNativeTitleBar = true;
    opt.escapeKeyTriggersCloseButton = true;
    gridWindow = opt.launchAsync();

    modal->onClosed = [this, cleanup = std::move(extraCleanup)]() {
        if (cleanup)
            cleanup();
        if (gridWindow != nullptr)
            gridWindow->closeButtonPressed();
    };
}

void MainComponent::scheduleUpdateCheck()
{
    if (!UpdateService::isInternalUpdaterActive())
        return;

    // Diferido para no competir con el arranque del motor de audio.
    juce::Component::SafePointer<MainComponent> safeThis(this);
    juce::Timer::callAfterDelay(3000, [safeThis]() {
        if (safeThis == nullptr)
            return;
        UpdateService::checkForUpdatesAsync([safeThis](const UpdateInfo& info) {
            if (safeThis != nullptr)
                safeThis->updateNotification->presentUpdate(info);
        });
    });
}

void MainComponent::toggleFullScreenMode()
{
    // Debounce: F11 con auto-repeticion (o doble clic rapido en el boton)
    // encadenaba entradas/salidas de kiosco y dejaba la ventana en un estado
    // raro, ademas de disparar el tooltip "Cerrar" de Windows al cambiar la
    // ventana bajo el cursor.
    static juce::uint32 lastToggleMs = 0;
    const juce::uint32 now = juce::Time::getMillisecondCounter();
    if (lastToggleMs != 0 && now - lastToggleMs < 500)
        return;
    lastToggleMs = now;

    auto& desktop = juce::Desktop::getInstance();

    if (desktop.getKioskModeComponent() == nullptr)
        desktop.setKioskModeComponent (getTopLevelComponent(), false);
    else
        desktop.setKioskModeComponent (nullptr);
}

void MainComponent::parentHierarchyChanged()
{
    // Sin esto el componente no tomaba el foco de teclado y keyPressed() no
    // recibia nada: ni F11 ni los atajos q/w/p/o/x/c/v.
    if (isShowing())
        grabKeyboardFocus();
}
