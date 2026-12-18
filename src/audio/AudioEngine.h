#pragma once

#include <juce_audio_devices/juce_audio_devices.h>
#include <juce_audio_formats/juce_audio_formats.h>
#include <array>
#include "DeckPlayer.h"
#include "DjMixer.h"
#include "AudioRecorder.h"
#include "BroadcastService.h"
#include "SamplerBank.h"
#include "MicChannel.h"
#include "MasterLimiter.h"

class AudioEngine : public juce::AudioIODeviceCallback,
                    public juce::ChangeListener,
                    public juce::AsyncUpdater
{
public:
    AudioEngine();
    ~AudioEngine() override;

    bool initialise();
    void shutdown();

    // AudioIODeviceCallback interface
    void audioDeviceAboutToStart(juce::AudioIODevice* device) override;
    void audioDeviceStopped() override;
    void audioDeviceIOCallbackWithContext(const float* const* inputChannelData,
                                          int numInputChannels,
                                          float* const* outputChannelData,
                                          int numOutputChannels,
                                          int numSamples,
                                          const juce::AudioIODeviceCallbackContext& context) override;

    // ChangeListener & AsyncUpdater interfaces
    void changeListenerCallback(juce::ChangeBroadcaster* source) override;
    void handleAsyncUpdate() override;

    // Audio device resilience & auto-recovery
    bool ensureAudioDeviceRunning();

    // Deck & Mixer access
    DeckPlayer& getDeck(int deckIndex) { return deckIndex == 0 ? deck1 : deck2; }
    // P45 (Notion #21): previsualización para el GridEditor sin bandeja.
    DeckPlayer& getPreviewDeck()      { return previewDeck; }
    void setPreviewActive(bool active) { previewActive.store(active); }
    DjMixer& getMixer()                { return djMixer; }
    SamplerBank& getSampler()          { return samplerBank; }
    juce::AudioDeviceManager& getDeviceManager() { return deviceManager; }
    juce::AudioFormatManager& getFormatManager() { return formatManager; }
    AudioRecorder& getRecorder()       { return audioRecorder; }
    BroadcastService& getBroadcastService() { return broadcastService; }
    MicChannel& getMicChannel()        { return micChannel; }
    bool isMicAvailable() const        { return micAvailable.load(std::memory_order_relaxed); }
    MasterLimiter& getMasterLimiter()  { return masterLimiter; }

    // Micrófono: setters con persistencia en settings.json (patrón loadLock).
    void setMicEnabled(bool on);
    void setMicDuckEnabled(bool on);
    void setMicGainDb(float db);
    void setMicDuckDepthDb(float db);

    // Limiter master: techo en dBFS (persistido en settings.json).
    void setMasterCeilingDb(float db);

    // Recording convenience methods
    bool toggleRecording(juce::String& outFilePath);
    bool isRecording() const { return audioRecorder.isRecording(); }
    double getRecordingDuration() const { return audioRecorder.getRecordingDurationSeconds(); }
    juce::File getRecordingDirectory() const;
    void setRecordingDirectory(const juce::File& dir);
    juce::File getDefaultRecordingDirectory() const;
    static juce::File getSettingsFile();

    // Tempo Blend & Crossfader
    void setTempoBlend(bool active);
    bool isTempoBlendActive() const { return tempoBlendActive.load(); }

    // Load Lock: impide cargar en una bandeja que esta reproduciendo.
    // Persistido en settings.json (misma clave/patron que tempoBlend).
    void setLoadLockEnabled(bool enabled);
    bool isLoadLockEnabled() const { return loadLockEnabled.load(); }

    // Autoplay al cargar: reproduce la pista al cargarla en la bandeja.
    // Persistido en settings.json; por defecto activado (true).
    // ReplayGain 2 por pista (desactivado por defecto, settings.json "replayGain").
    void setReplayGainEnabled(bool enabled);
    bool isReplayGainEnabled() const { return replayGainEnabled.load(); }
    void setAutoplayOnLoadEnabled(bool enabled);
    bool isAutoplayOnLoadEnabled() const { return autoplayOnLoadEnabled.load(); }
    // One-shot pitch match: deckIndex takes the current BPM of the other deck.
    // Returns false when the sync is not applicable (other deck unloaded / invalid BPM).
    bool syncDeckTo(int deckIndex);
    void releaseSyncLock();
    // Estado del enganche para la UI. El enganche se pinta en el ESCLAVO: el
    // master es la referencia y no recibe pitch, asi que la bandeja master no
    // debe verse enganchada.
    bool isSyncLocked() const noexcept { return syncLockActive.load (std::memory_order_acquire); }
    int syncLockMasterIndex() const noexcept { return syncLockMaster.load (std::memory_order_acquire); }
    void setCrossfader(float val);
    void applyTempoBlend(float crossfaderVal);

    // P3-bis / P3-ter: matematicas puras de alineacion de fase (estaticas y testeables)
    // Error con signo entre dos fases dentro del mismo grid de beat, en [-I/2, +I/2).
    // Positivo = el master va por delante del slave (hay que acelerar el slave).
    static double wrappedPhaseError(double masterPhaseSec, double slavePhaseSec, double interval);

    // Salto minimo SIEMPRE hacia delante que deja la fase del slave sobre la del
    // master: delta = error + (error < 0 ? I : 0). Nunca negativo ni nulo.
    static double quantizedSeekDelta(double errorSec, double interval);

    // Marca el cruce de zona como pendiente; el controlador por bloque lo consume
    // y decide nudge / re-anclaje. masterDeckIndex: 0 = deck1, 1 = deck2.
    void armPhaseAlign(int masterDeckIndex);

    static double normalizeBpmTo(double bpm, double referenceBpm);

    double getSampleRate() const { return currentSampleRate; }
    int getBlockSize() const     { return currentBlockSize; }

    // Audio Output Channel Routing (0 = Ch 1-2, 1 = Ch 3-4)
    void setMasterChannelPair(int pair) { masterChannelPair.store(pair); }
    int getMasterChannelPair() const    { return masterChannelPair.load(); }
    void setCueChannelPair(int pair)    { cueChannelPair.store(pair); }
    int getCueChannelPair() const       { return cueChannelPair.load(); }
    int getNumActiveOutputChannels() const { return currentNumOutputChannels.load(); }
    bool is4ChannelOutputAvailable() const { return currentNumOutputChannels.load() >= 4; }

    // Pitch / Tempo Range
    void setPitchRange(float range) {
        deck1.setPitchRange(range);
        deck2.setPitchRange(range);
    }
    float getPitchRange() const { return deck1.getPitchRange(); }

private:
    juce::AudioDeviceManager deviceManager;
    juce::TimeSliceThread diskReaderThread { "DJ Disk Streaming Thread" };
    juce::AudioFormatManager formatManager;

    DeckPlayer deck1;
    DeckPlayer deck2;
    // P45 (Notion #21): deck de previsualización para editar el beat grid sin
    // cargar la pista en una bandeja. Miembro por valor como deck1/deck2: el
    // callback de audio lo consulta por flag atómico, sin punteros cruzando
    // hilos. No pasa por crossfader/EQ/recorder: monitoreo directo al master.
    DeckPlayer previewDeck;
    DjMixer djMixer;
    SamplerBank samplerBank;
    std::array<juce::uint32, 2> samplerSeekSerial {};
    AudioRecorder audioRecorder;
    BroadcastService broadcastService;
    MicChannel micChannel;
    MasterLimiter masterLimiter;
    std::atomic<bool> micAvailable { false };

    // Preallocated buffers for real-time safety (no malloc in audio callback)
    juce::AudioBuffer<float> deck1Buffer;
    juce::AudioBuffer<float> deck2Buffer;
    juce::AudioBuffer<float> masterBuffer;
    juce::AudioBuffer<float> cueBuffer;
    juce::AudioBuffer<float> previewBuffer;

    double currentSampleRate { 44100.0 };
    int currentBlockSize { 512 };
    std::atomic<int> currentNumOutputChannels { 2 };
    std::atomic<int> masterChannelPair { 0 }; // Pair 0 = Ch 1-2 (Master RCA on DDJ-SB2)
    std::atomic<int> cueChannelPair { 1 };    // Pair 1 = Ch 3-4 (Headphones on DDJ-SB2)

    std::atomic<bool> tempoBlendActive { false };
    std::atomic<bool> previewActive { false }; // P45: deck de previsualización
    std::atomic<bool> loadLockEnabled { false };
    std::atomic<bool> autoplayOnLoadEnabled { true };
    std::atomic<bool> replayGainEnabled { false };
    std::atomic<float> currentCrossfaderVal { 0.0f };
    enum class CrossfaderZone { Deck1, Center, Deck2 };
    CrossfaderZone lastCrossfaderZone { CrossfaderZone::Center };
    mutable juce::File customRecordDir;

    // P3-ter: controlador de fase por bloque (audio thread). Sin allocs ni locks nuevos.
    // Todo este bloque lo escribe UNICAMENTE processPhaseAlign() (hilo de audio).
    // El hilo de mensajes no lo toca: publica su intencion en phaseCmd y el
    // controlador la consume al entrar. Asi no hay carrera entre hilos.
    enum class PhaseAlignState { Idle, Settle, Measure };
    PhaseAlignState phaseAlignState { PhaseAlignState::Idle };
    int phaseAlignMasterIndexVal { 0 };
    int phaseAlignSettleBlocks { 0 };
    int phaseAlignSeekCount { 0 };
    static constexpr int phaseAlignSettleBlocksCount = 2;
    static constexpr int phaseAlignMaxSeeks = 8;
    static constexpr double phaseAlignDriftRearmSec = 0.025; // ~25 ms para auto re-armado

    bool phaseAlignArmedFlag { false };
    bool phaseNudgeActiveFlag { false };
    float phaseAppliedNudgeVal { 0.0f }; // ultimo bend escrito por el controlador

    // Intencion del hilo de mensajes hacia el controlador de fase. Un solo
    // atómico codifica el comando y el master para que el orden se preserve:
    // 0 = nada, 1 = soltar, 2 = armar con master 0, 3 = armar con master 1.
    static constexpr int phaseCmdNone = 0;
    static constexpr int phaseCmdRelease = 1;
    static constexpr int phaseCmdArmMaster0 = 2;
    static constexpr int phaseCmdArmMaster1 = 3;
    std::atomic<int> phaseCmd { phaseCmdNone };

    // Un seek manual manda: desarma la alineacion hasta el proximo armPhaseAlign
    // (cruce del crossfader al centro) o hasta reactivar Tempo Blend. Sin esto el
    // rearme por deriva volvia a alinear y arrastraba la otra bandeja al seek.
    std::atomic<bool> phaseUserOverride { false };

    // SYNC continuo (como VDJ): mantiene la fase de la bandeja enganchada
    // al master hasta que el usuario hace un seek manual.
    std::atomic<bool> syncLockActive { false };
    std::atomic<int> syncLockMaster { 1 };
    // Ultimo pitchPercent que escribio el controlador de SYNC (detecta si el
    // usuario mueve el fader del esclavo y suelta el enganche).
    std::atomic<float> syncAppliedPitchPercent { 0.0f };
    juce::uint32 lastUserSeek1 { 0 };
    juce::uint32 lastUserSeek2 { 0 };

    void processPhaseAlign();
    // Los tres helpers de abajo solo tocan atomicos (cualquier hilo) salvo
    // releasePhaseState(), que es exclusivo del hilo de audio.
    void dropSyncLockAtomics();
    void releasePhaseState();
    void releaseSyncLockNow();

    // Abre el dispositivo por defecto intentando 2 entradas + 4 salidas (mic);
    // si el dispositivo no tiene entradas, cae a solo salida. Actualiza
    // currentNumOutputChannels y micAvailable.
    bool openDefaultAudioDevice();

    std::atomic<bool> isShuttingDown { false };
    std::atomic<bool> isRecoveringDevice { false };

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR(AudioEngine)
};
