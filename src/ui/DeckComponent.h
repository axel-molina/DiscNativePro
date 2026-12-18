#pragma once

#include <juce_gui_basics/juce_gui_basics.h>
#include <juce_gui_extra/juce_gui_extra.h>
#include "../audio/DeckPlayer.h"
#include "JogWheel.h"
#include "OverviewWaveform.h"
#include "SectionPanelComponent.h"
#include "MarqueeLabel.h"
#include "DjLookAndFeel.h"
#include "CoverArtGenerator.h"
#include "DjButton.h"
#include "../services/LanguageManager.h"
#include <array>

class AudioEngine;

class DeckComponent : public juce::Component,
                      public juce::FileDragAndDropTarget,
                      public juce::DragAndDropTarget,
                      public juce::Button::Listener,
                      public juce::Timer,
                      public LanguageManager::Listener
{
public:
    DeckComponent(int deckNumber, DeckPlayer& player, AudioEngine& engine, juce::Colour accentColour);
    ~DeckComponent() override;

    void paint(juce::Graphics& g) override;
    void paintOverChildren(juce::Graphics& g) override;
    void resized() override;
    void timerCallback() override;
    void languageChanged() override;
    void buttonStateChanged(juce::Button*) override;
    void buttonClicked(juce::Button*) override {}
    void mouseDown(const juce::MouseEvent& e) override; // reset Key Shift al clicar su label

    // P15: acciones de performance (UI y MIDI comparten estas entradas)
    void beatJump(int direction);   // -1 atras, +1 adelante (usa el size selector)
    void startRoll();               // hold: loop roll momentaneo
    void releaseRoll();
    void toggleSlip();
    double getJumpBeats() const { return jumpSizes[static_cast<size_t>(jumpSizeIdx)]; }
    double getRollBeats() const  { return rollSizes[static_cast<size_t>(rollSizeIdx)]; }

    // File drag & drop from macOS Finder
    bool isInterestedInFileDrag(const juce::StringArray& files) override;
    void fileDragEnter(const juce::StringArray& files, int x, int y) override;
    void fileDragExit(const juce::StringArray& files) override;
    void filesDropped(const juce::StringArray& files, int x, int y) override;

    // Internal app drag & drop from Library
    bool isInterestedInDragSource(const SourceDetails& dragSourceDetails) override;
    void itemDragEnter(const SourceDetails& dragSourceDetails) override;
    void itemDragExit(const SourceDetails& dragSourceDetails) override;
    void itemDropped(const SourceDetails& dragSourceDetails) override;

    // P6: origen explicito de la carga. AutoMix queda exento del Load Lock.
    enum class LoadOrigin { User, Automix };

    void loadAudioFile(const juce::File& file, LoadOrigin origin = LoadOrigin::User);
    void loadYouTubeVideo(const struct YouTubeSearchResult& result, LoadOrigin origin = LoadOrigin::User);
    // P79: precarga el audio en la caché global por videoId (beneficia ambos
    // decks). No toca el deck ni el estado visible y deduplica con isDownloading.
    void prefetchYouTubeAudio(const struct YouTubeSearchResult& result);
    bool isVideoModeActive() const { return isVideoMode; }
    bool isVideoPlayingActive() const { return isVideoPlaying; }
    // P55: en modo ONDA el disco (jog wheel) se oculta; el resto del deck sigue.
    void setOndaMode(bool active);
    void setVideoVolume(float effectiveVolume);
    void playVideo();
    void pauseVideo();
    void togglePlayPause();
    void triggerCue();
    bool isPlaying() const;
    double getVideoPosition() const { return videoPositionSeconds; }
    double getVideoDuration() const { return videoDurationSeconds; }
    void seekVideo(double seconds);

    double getOriginalBpm() const { return deck.getOriginalBpm(); }
    double getBpm() const { return deck.getBpm(); }
    juce::String getTrackTitle() const { return titleLabel.getText(); }
    juce::String getTrackArtist() const { return artistLabel.getText(); }
    // F2: la biblioteca y el automix necesitan la clave de ENTRADA de la pista,
    // no la del tramo que el badge muestra ahora mismo.
    juce::String getTrackKey() const { return isVideoMode ? keyBadge.getText() : deck.getTrackKey(); }
    juce::String getVideoId() const { return loadedVideoId; }
    bool isLoaded() const { return deck.isLoaded() || isVideoMode; }
    // P45 (Notion #21): archivo cargado en esta bandeja (comparación para el
    // clic derecho → editar grid de una pista ya cargada).
    const juce::File& getCurrentFile() const { return deck.getCurrentFile(); }

    static juce::String sanitizeTrackString(const juce::String& text);
    static juce::String stripTrackNumberPrefix(const juce::String& filename);
    static bool splitArtistTitle(const juce::String& in, juce::String& outArtist, juce::String& outTitle);

    std::function<void(const juce::File& file, double detectedBpm)> onFileLoaded;
    // P16: abre el editor de beat grid de este deck (MainComponent lo aloja).
    std::function<void(int deckIndex)> onEditGrid;

private:
    // P6: guarda centralizada del Load Lock + carga real separada de la publica.
    bool shouldBlockLoad(LoadOrigin origin) const;
    void showLoadLockWarning(std::function<void(DeckComponent&)> forcedLoad);
    bool loadAudioFileNow(const juce::File& file, LoadOrigin origin);
    void loadHybridAudio(const juce::File& file, LoadOrigin origin);
    void updateVideoPlaybackState();
    void cancelHybridAudioHandoff();
    void loadYouTubeVideoNow(const struct YouTubeSearchResult& result, LoadOrigin origin);
    // P79: loadAudioFileNow() limpia el estado de video al cargar el audio;
    // en modo híbrido hay que volver a izar imagen, labels y progreso.
    void restoreHybridVideoUi(const juce::String& videoId,
                              const juce::String& title,
                              const juce::String& artist,
                              double durationSeconds,
                              const juce::String& durationText);

    void refreshJogWheelVisibility();
    void updateLabels();
    void updateKeyLockButton();
    void updateSyncButton(bool force = false);
    void updateKeyShiftDisplay();
    // F2: pinta el badge con la tonalidad del tramo actual y el estado de
    // modulación. force = true tras una carga (hay que repintar colores).
    void refreshKeyBadge(bool force = false);
    void formatTime(double seconds, char* buffer, size_t bufferSize);
    // Resuelve título/autor reales cuando solo tenemos el ID (drag yt:ID).
    // No bloquea: carga inmediata + actualización async si el video sigue cargado.
    void resolveVideoMetadataAsync(const juce::String& videoId);

    int deckIndex;
    DeckPlayer& deck;
    AudioEngine& engine;
    juce::Colour accent;
    bool isDragOver { false };
    bool isVideoMode { false };
    bool ondaMode { false };
    bool isVideoPlaying { false };
    // P79: true = audio del video en el deck y WebView muda (cue/PFL/crossfader
    // gobiernan el sonido); false = stopgap mientras se descarga, el video
    // suena por sistema y el deck no interviene.
    bool videoAudioThroughMixer { false };
    bool hybridAudioSwapInProgress { false }; // P79: transición stopgap→deck, no detener el iframe
    bool hybridHandoffPending { false };
    bool hybridHandoffShouldPlay { false };
    juce::String videoDisplayTitle;
    juce::String videoDisplayArtist;
    juce::String videoDurationText;
    bool videoStateQueryPending { false };
    int videoLoadGeneration { 0 };
    int videoTransportRevision { 0 };
    juce::uint32 hybridHandoffStartedMs { 0 };
    juce::uint32 videoStateQueryMs { 0 };
    bool isExtractingAudio { false };
    float extractionProgress { 0.0f };
    juce::String extractionStatus;
    // P26: banner de error persistente (fallo de carga/descarga) hasta la
    // próxima carga — antes el error se escribía tras apagar el banner y
    // nadie lo veía.
    bool loadErrorVisible { false };
    juce::String loadedVideoId;
    std::unique_ptr<class YouTubeVideoComponent> videoPlayer;
    double videoPositionSeconds { 0.0 };
    double videoDurationSeconds { 0.0 };
    double videoFramePositionSeconds { 0.0 };
    int videoResyncTick { 0 }; // P79: resincronización con el deck (~1 s), no cada frame

    // Header elements (Matching DiscPro DeckHeader.tsx)
    MarqueeLabel titleLabel;
    MarqueeLabel artistLabel;
    juce::Label timeRemainingLabel;
    juce::Label keyBadge;
    juce::Label bpmLabel;

    // Overview Waveform
    OverviewWaveform overviewWaveform;
    SectionPanelComponent sectionPanel;

    // Center Platter Turntable
    JogWheel jogWheel;

    // Pitch Section (Side edge)
    DjButton syncButton { "SYNC" };
    // Ultimo estado del enganche pintado, para no repintar en cada tick del timer.
    bool syncShownLocked { false };
    // Flash ambar en curso (sync no aplicable). Manda sobre el estado del engine.
    bool syncFlashActive { false };
    DjButton keyLockButton { "KEY" };
    DjButton keyShiftDownButton; // P20: Key Shift -1 st
    DjButton keyShiftUpButton;   // P20: Key Shift +1 st
    juce::Label keyShiftLabel;   // muestra "+N"/"0" (clic = reset)
    DjButton gridButton { "GRID" };
    juce::Label pitchBpmLabel;
    juce::Label pitchDeltaLabel;
    juce::Slider pitchSlider;
    DjButton pitchBendDownButton;
    DjButton pitchBendUpButton;
    // P5: el BPM se detecta en segundo plano; caché para refrescar el jog wheel
    // una sola vez por pista (setTrackInfo regenera la portada).
    double jogWheelBpmShown { -1.0 };
    // Ultimo BPM guardado en la cache desde este deck (evita reescrituras).
    double lastPersistedBpm { -1.0 };

    // Lower Transport Controls Bar (3 clean groups matching screenshot)
    DjButton playButton;
    DjButton cueButton;
    DjButton loopPrevButton;
    DjButton loopBeatsButton;
    DjButton loopNextButton;

    // Hot Cue row (F1: 8 pads por deck, color de paleta por índice)
    juce::Label hotCueRowLabel;
    std::array<DjButton, DeckPlayer::numHotCues> hotCueButtons;
    DjButton magicCuesButton { "MAG" }; // F6: on/off del preset Magic Cues
    // cached (enabled,active) to avoid 60Hz repaint spam
    std::array<int, DeckPlayer::numHotCues> hotCueButtonShown { -1, -1, -1, -1, -1, -1, -1, -1 };
    std::array<juce::String, DeckPlayer::numHotCues> hotCueTextShown;
    int magicCuesShown { -1 };
    void refreshHotCueButtons();
    void persistHotCues(); // P27: guarda los hotcues en la caché de biblioteca
    // F7: Shift+clic en un stem aplica el cambio al terminar la sección actual.
    void queueStemChangeAtBoundary(int stemIndex);
    std::array<float, 4> stemQueuedTarget { -1.0f, -1.0f, -1.0f, -1.0f };
    // L3: DeckPlayer::clearPendingActions() vacía la cola de F7, pero el estado
    // visual de «programado» vive aquí y hay que reiniciarlo al cambiar de pista.
    void resetStemQueueState();

    int currentLoopBeats { 4 };

    // P15: fila de performance bajo los hot cues
    DjButton jumpBackButton;    // ‹ salto cuantizado atras
    DjButton jumpSizeButton;    // cicla 1/2→1→2→4→8→16 beats
    DjButton jumpFwdButton;     // › salto cuantizado adelante
    DjButton phraseLoopButton { "SEC" };  // F5: loop de la sección actual
    DjButton phraseJumpButton { "JMP" };  // F5: salta a la sección siguiente
    DjButton rollPadButton;     // ROLL (hold)
    DjButton rollSizeButton;    // cicla 1/16→1/8→1/4→1/2→1→2 beats
    DjButton slipToggleButton;  // SLIP on/off
    static constexpr double jumpSizes[] = { 0.5, 1.0, 2.0, 4.0, 8.0, 16.0 };
    static constexpr double rollSizes[] = { 1.0 / 16.0, 1.0 / 8.0, 0.25, 0.5, 1.0, 2.0 };
    int jumpSizeIdx { 1 }; // 1 beat
    int rollSizeIdx { 2 }; // 1/4 beat
    bool rollHeld { false };
    int rollPadShown { -1 }; // cache (looping) para no repintar a 60 Hz
    int slipShown { -1 };    // cache (slip on)
    int phraseLoopShown { -1 }; // F5: cache (loop de sección activo)
    juce::String jumpSizeLabel(int idx) const;
    juce::String rollSizeLabel(int idx) const;
    void refreshPerformanceButtons();

    // P22: stems (solo visibles con stems listos para la pista actual)
    DjButton stemsMasterButton;                  // STEMS on/off
    std::array<DjButton, 4> stemButtons;         // VOC / DRM / BAS / OTH
    int stemsMasterShown { -1 };                 // cache (0 off, 1 listo, 2 activo)
    std::array<int, 4> stemButtonShown { -1, -1, -1, -1 }; // cache (gain > 0.5)
    bool stemsRowShown { false };                // cache de visibilidad (evita resized() por tick)
    bool stems2ModeShown { false };              // P25: modo VOC/INST vs VOC/DRM/BAS/OTH
    int stemsPollTick { 0 };                     // P23f: throttle 1 s del chequeo de adopción de stems
    void refreshStemButtons();
    // Tooltip compuesto: refreshTooltips() no lo re-traduce, hay que rebuildarlo.
    void updateStemButtonTooltips();

    juce::Image coverArtImage;
    DjLookAndFeel djLookAndFeel;

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR(DeckComponent)
};
