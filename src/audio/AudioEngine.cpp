#include "AudioEngine.h"
#if JUCE_WINDOWS
#include "MediaFoundationAudioFormat_win.h"
#endif
#if JUCE_MAC
#include <CoreAudio/CoreAudio.h>
#endif
#include <cmath>

namespace
{
#if JUCE_MAC
// JUCE 8.0.6 crea un AudioIODeviceCombiner cuando los device IDs por defecto de
// entrada y salida difieren (caso típico: casco Bluetooth, entrada 16 kHz mono y
// salida 44.1 kHz estéreo). El combinador dimensiona sus temp buffers con el
// bufferSize de un dispositivo, pero el callback del otro entrega más samples y
// escribe más allá del buffer: corrompe el heap y la app aborta después en
// cualquier malloc. Sin canales de entrada JUCE no construye el combinador.
bool defaultInputAndOutputShareDevice()
{
    AudioDeviceID inputId = 0, outputId = 0;
    UInt32 size = sizeof(AudioDeviceID);
    const AudioObjectPropertyAddress inputAddress { kAudioHardwarePropertyDefaultInputDevice,
                                                    kAudioObjectPropertyScopeGlobal,
                                                    kAudioObjectPropertyElementMain };
    const AudioObjectPropertyAddress outputAddress { kAudioHardwarePropertyDefaultOutputDevice,
                                                     kAudioObjectPropertyScopeGlobal,
                                                     kAudioObjectPropertyElementMain };

    if (AudioObjectGetPropertyData(kAudioObjectSystemObject, &inputAddress, 0, nullptr, &size, &inputId) != noErr)
        return false;

    size = sizeof(AudioDeviceID);
    if (AudioObjectGetPropertyData(kAudioObjectSystemObject, &outputAddress, 0, nullptr, &size, &outputId) != noErr)
        return false;

    return inputId == outputId;
}
#endif
// P3-ter: umbrales del controlador de fase
constexpr double phaseDeadbandSec     = 0.001; // 1 ms -> nudge liberado (convergido)
constexpr double phaseReanchorSec     = 0.015; // 15 ms -> por encima, re-anclaje al beat
constexpr double phaseMaxNudge        = 0.01;  // +/-1 % de pitchBend
constexpr double phaseDriftRearmSec   = 0.025; // ~25 ms para auto re-armado estando enclavado
constexpr double phaseAbortNudgeTol   = 1e-5;
// Crossfader constante-potencia: a |x|>=0.9 el otro deck esta a ~-22 dB, o sea
// inaudible. Solo ahi se permite un seek de alineacion (ver processPhaseAlign).
constexpr float  phaseSilentXf        = 0.9f;

// Grid del master: la alineacion significa que el beat del slave caiga donde cae
// el del master. Con tempos iguales (caso del Tempo Blend) ambas medidas coinciden;
// con tempos muy distintos la alineacion es transitoria por diseno y el controlador
// la re-evalua cada bloque.
double deckBeatInterval(const DeckPlayer& deck)
{
    double bpm = deck.getBpm();
    if (bpm <= 0.0) bpm = 120.0;
    const double interval = 60.0 / bpm;
    return interval > 0.0 ? interval : 0.5;
}

double deckPhaseSeconds(const DeckPlayer& deck)
{
    // La posicion esta en tiempo de fichero: la fraccion de beat se mide con el
    // BPM original (grid del fichero) y se pasa a segundos reales con el BPM
    // actual (el que incluye el pitch). Antes se hacia fmod(pos-offset, 60/getBpm)
    // mezclando tiempo de fichero con tiempo real: con pitch != 0 la fase salia
    // mal y el sync no cuadraba.
    const double orig = deck.getOriginalBpm();
    const double cur  = deck.getBpm();
    if (orig <= 0.0 || cur <= 0.0) return 0.0;
    double beats = (deck.getPosition() - deck.getFirstBeatOffset()) * orig / 60.0;
    beats -= std::floor (beats);
    return beats * (60.0 / cur);
}

// Nudge proporcional al error, saturado a +/-1 % de pitch (aditivo).
float phaseNudgeFor(double errorSec, double interval)
{
    const double half = interval * 0.5;
    if (half <= 0.0) return 0.0f;
    const double nudge = (errorSec / half) * phaseMaxNudge;
    return static_cast<float>(juce::jlimit(-phaseMaxNudge, phaseMaxNudge, nudge));
}
} // namespace

namespace
{
    constexpr const char* tempoBlendProperty = "tempoBlend";
    constexpr const char* loadLockProperty = "loadLock";
    constexpr const char* autoplayOnLoadProperty = "autoplayOnLoad";
    constexpr const char* replayGainProperty = "replayGain";
    constexpr const char* micEnabledProperty = "mic.enabled";
    constexpr const char* micDuckEnabledProperty = "mic.duckEnabled";
    constexpr const char* micGainProperty = "mic.gainDb";
    constexpr const char* micDuckDepthProperty = "mic.duckDepthDb";
    constexpr const char* masterCeilingProperty = "master.ceilingDb";

    // Merge sobre el settings.json existente: se respetan las demas claves
    // (p. ej. recordingDirectory) y solo se toca la propiedad propia.
    // defaultValue se devuelve cuando el fichero o la clave no existen
    // (tempoBlend/loadLock: false; autoplayOnLoad: true, activado de fabrica).
    bool readBoolSetting(const char* property, bool defaultValue = false)
    {
        auto file = AudioEngine::getSettingsFile();
        if (!file.existsAsFile())
            return defaultValue;

        auto json = juce::JSON::parse(file);
        if (!json.isObject() || !json.hasProperty(property))
            return defaultValue;

        return json[property];
    }

    void writeBoolSetting(const char* property, bool value)
    {
        auto file = AudioEngine::getSettingsFile();
        juce::var json;
        if (file.existsAsFile())
            json = juce::JSON::parse(file);
        if (!json.isObject())
            json = juce::var(new juce::DynamicObject());

        if (auto* obj = json.getDynamicObject())
            obj->setProperty(property, value);

        file.replaceWithText(juce::JSON::toString(json));
    }

    float readFloatSetting(const char* property, float defaultValue)
    {
        auto file = AudioEngine::getSettingsFile();
        if (!file.existsAsFile())
            return defaultValue;

        auto json = juce::JSON::parse(file);
        if (!json.isObject() || !json.hasProperty(property))
            return defaultValue;

        return (float) (double) json[property];
    }

    void writeFloatSetting(const char* property, float value)
    {
        auto file = AudioEngine::getSettingsFile();
        juce::var json;
        if (file.existsAsFile())
            json = juce::JSON::parse(file);
        if (!json.isObject())
            json = juce::var(new juce::DynamicObject());

        if (auto* obj = json.getDynamicObject())
            obj->setProperty(property, (double) value);

        file.replaceWithText(juce::JSON::toString(json));
    }
}

AudioEngine::AudioEngine()
    : deck1(formatManager, diskReaderThread),
      deck2(formatManager, diskReaderThread),
      previewDeck(formatManager, diskReaderThread) // P45: preview para GridEditor
{
    // Register audio formats (WAV, AIFF, FLAC, OGG, and CoreAudio MP3/AAC/M4A on macOS are all in basic formats)
    formatManager.registerBasicFormats();
#if JUCE_WINDOWS
    formatManager.registerFormat(new MediaFoundationAudioFormat(), false);
#endif

    // Tempo Blend: desactivado de fabrica (opt-in del DJ). Solo se activa si el
    // usuario lo dejo encendido en los ajustes.
    tempoBlendActive.store(readBoolSetting(tempoBlendProperty, false));

    // Load Lock: con la clave ausente queda desactivado (comportamiento historico).
    loadLockEnabled.store(readBoolSetting(loadLockProperty));

    // Autoplay al cargar: activado de fabrica (default ON) y persistido.
    autoplayOnLoadEnabled.store(readBoolSetting(autoplayOnLoadProperty, true));
    replayGainEnabled.store(readBoolSetting(replayGainProperty, false));

    // Microfono: restaurar lo persistido (disabled de fabrica; duck -12 dB).
    micChannel.enabled.store(readBoolSetting(micEnabledProperty, false));
    micChannel.duckEnabled.store(readBoolSetting(micDuckEnabledProperty, true));
    micChannel.gainDb.store(readFloatSetting(micGainProperty, 0.0f));
    micChannel.duckDepthDb.store(juce::jlimit(-60.0f, 0.0f,
                                              readFloatSetting(micDuckDepthProperty, -12.0f)));

    // Limiter master: techo restaurado (default -0.3 dBFS).
    masterLimiter.ceilingDb.store(juce::jlimit(-12.0f, 0.0f,
                                               readFloatSetting(masterCeilingProperty, -0.3f)));
}

AudioEngine::~AudioEngine()
{
    shutdown();
}

bool AudioEngine::openDefaultAudioDevice()
{
    // 2 entradas + 4 salidas (mic + Master Ch 1-2 / Phones Ch 3-4). Si el
    // dispositivo no tiene entradas (o no se pueden activar), caer a solo salida.
    int numInputs = 2;
   #if JUCE_MAC
    if (!defaultInputAndOutputShareDevice())
        numInputs = 0;
   #endif
    auto err = deviceManager.initialiseWithDefaultDevices(numInputs, 4);

    bool hasInputs = false;
    if (err.isEmpty())
    {
        if (auto* dev = deviceManager.getCurrentAudioDevice())
            hasInputs = dev->getActiveInputChannels().countNumberOfSetBits() > 0;
    }

    if (!err.isEmpty() || !hasInputs)
    {
        if (!err.isEmpty())
            DBG("Audio device error (con entradas): " << err);

        deviceManager.closeAudioDevice();
        err = deviceManager.initialiseWithDefaultDevices(0, 4);
        if (!err.isEmpty())
        {
            DBG("Audio device error: " << err);
            micAvailable.store(false);
            return false;
        }
    }

    // Ensure all available physical output channels (up to 4) are activated
    auto setup = deviceManager.getAudioDeviceSetup();
    if (auto* currentDev = deviceManager.getCurrentAudioDevice())
    {
        auto outNames = currentDev->getOutputChannelNames();
        int numAvail = outNames.size();
        currentNumOutputChannels.store(numAvail);
        setup.outputChannels.setRange(0, juce::jmin(4, numAvail), true);
        deviceManager.setAudioDeviceSetup(setup, true);

        // Re-verificar tras el cambio de setup (la reconfiguracion puede cerrar entradas).
        hasInputs = currentDev->getActiveInputChannels().countNumberOfSetBits() > 0;
    }
    micAvailable.store(hasInputs);
    return true;
}

bool AudioEngine::initialise()
{
    isShuttingDown.store(false);

    // Start background disk streaming thread (priority normal for smooth file prefetching)
    diskReaderThread.startThread(juce::Thread::Priority::normal);

    if (!openDefaultAudioDevice())
        return false;

    deviceManager.addAudioCallback(this);
    deviceManager.addChangeListener(this);
    return true;
}

void AudioEngine::shutdown()
{
    isShuttingDown.store(true);
    cancelPendingUpdate();
    broadcastService.stopBroadcast();
    audioRecorder.stopRecording();
    deviceManager.removeChangeListener(this);
    deviceManager.removeAudioCallback(this);
    deviceManager.closeAudioDevice();
    diskReaderThread.stopThread(2000);
}

juce::File AudioEngine::getSettingsFile()
{
    auto appData = juce::File::getSpecialLocation(juce::File::userApplicationDataDirectory)
                       .getChildFile("DiscNativePro");
    if (!appData.exists())
        appData.createDirectory();
    return appData.getChildFile("settings.json");
}

juce::File AudioEngine::getDefaultRecordingDirectory() const
{
    return juce::File::getSpecialLocation(juce::File::userMusicDirectory).getChildFile("DiscPro_Recordings");
}

juce::File AudioEngine::getRecordingDirectory() const
{
    if (customRecordDir.isDirectory())
        return customRecordDir;

    auto file = getSettingsFile();
    if (file.existsAsFile())
    {
        auto json = juce::JSON::parse(file);
        if (json.isObject() && json.hasProperty("recordingDirectory"))
        {
            auto path = json["recordingDirectory"].toString().trim();
            if (path.isNotEmpty())
            {
                juce::File dir(path);
                if (dir.isDirectory() || dir.exists())
                {
                    customRecordDir = dir;
                    return customRecordDir;
                }
            }
        }
    }
    return getDefaultRecordingDirectory();
}

void AudioEngine::setRecordingDirectory(const juce::File& dir)
{
    customRecordDir = dir;
    auto file = getSettingsFile();
    juce::var json;
    if (file.existsAsFile())
        json = juce::JSON::parse(file);
    if (!json.isObject())
        json = juce::var(new juce::DynamicObject());

    if (auto* obj = json.getDynamicObject())
    {
        if (dir == getDefaultRecordingDirectory() || !dir.exists())
            obj->removeProperty("recordingDirectory");
        else
            obj->setProperty("recordingDirectory", dir.getFullPathName());
    }
    file.replaceWithText(juce::JSON::toString(json));
}

bool AudioEngine::toggleRecording(juce::String& outFilePath)
{
    if (audioRecorder.isRecording())
    {
        outFilePath = audioRecorder.getCurrentFile().getFullPathName();
        audioRecorder.stopRecording();
        return false; // Stopped
    }

    auto recDir = getRecordingDirectory();
    if (!recDir.exists())
        recDir.createDirectory();

    auto timestamp = juce::Time::getCurrentTime().formatted("%Y-%m-%d_%H%M%S");
    auto recFile = recDir.getChildFile("DiscPro_Mix_" + timestamp + ".wav");

    bool success = audioRecorder.startRecording(recFile, currentSampleRate, 2);
    if (success)
    {
        outFilePath = recFile.getFullPathName();
        return true; // Started
    }

    return false;
}

void AudioEngine::audioDeviceAboutToStart(juce::AudioIODevice* device)
{
    if (device == nullptr)
        return;

    currentSampleRate = device->getCurrentSampleRate();
    currentBlockSize = device->getCurrentBufferSizeSamples();
    currentNumOutputChannels.store(device->getActiveOutputChannels().countNumberOfSetBits());
    micAvailable.store(device->getActiveInputChannels().countNumberOfSetBits() > 0);
    micChannel.prepare(currentSampleRate, currentBlockSize);
    masterLimiter.prepare(currentSampleRate, currentBlockSize);

    // Preallocate buffers for zero runtime heap allocation (real-time safe)
    deck1Buffer.setSize(2, currentBlockSize, false, true, true);
    deck2Buffer.setSize(2, currentBlockSize, false, true, true);
    masterBuffer.setSize(2, currentBlockSize, false, true, true);
    cueBuffer.setSize(2, currentBlockSize, false, true, true);
    previewBuffer.setSize(2, currentBlockSize, false, true, true); // P45

    deck1.prepareToPlay(currentBlockSize, currentSampleRate);
    deck2.prepareToPlay(currentBlockSize, currentSampleRate);
    previewDeck.prepareToPlay(currentBlockSize, currentSampleRate); // P45
    djMixer.prepare(currentSampleRate, currentBlockSize);
}

void AudioEngine::audioDeviceStopped()
{
    audioRecorder.stopRecording();
    deck1.releaseResources();
    deck2.releaseResources();
    previewDeck.releaseResources(); // P45
    djMixer.reset();

    // Si el dispositivo se detuvo inesperadamente (ej. WebKit o CoreAudio),
    // programar recuperacion asincrona en el hilo de mensajes
    if (!isShuttingDown.load())
    {
        triggerAsyncUpdate();
    }
}

void AudioEngine::changeListenerCallback(juce::ChangeBroadcaster* source)
{
    if (source == &deviceManager && !isShuttingDown.load())
    {
        ensureAudioDeviceRunning();
    }
}

void AudioEngine::handleAsyncUpdate()
{
    if (!isShuttingDown.load())
    {
        ensureAudioDeviceRunning();
    }
}

bool AudioEngine::ensureAudioDeviceRunning()
{
    if (isShuttingDown.load())
        return false;

    auto* dev = deviceManager.getCurrentAudioDevice();
    if (dev != nullptr && dev->isPlaying())
        return true;

    bool expected = false;
    if (!isRecoveringDevice.compare_exchange_strong(expected, true))
        return false;

    DBG("[AudioEngine] Audio device is not running (dev=" << (dev != nullptr ? dev->getName() : "null")
        << ", playing=" << (dev != nullptr && dev->isPlaying()) << "). Recovering...");

    // 1. Si hay un dispositivo existente detenido, cerrarlo explicitamente primero
    // para que restartLastAudioDevice no sea un no-op en JUCE.
    deviceManager.closeAudioDevice();
    deviceManager.restartLastAudioDevice();

    dev = deviceManager.getCurrentAudioDevice();
    if (dev != nullptr && dev->isPlaying())
    {
        DBG("[AudioEngine] Restored audio device successfully via restartLastAudioDevice");
        isRecoveringDevice.store(false);
        return true;
    }

    // 2. Si restartLastAudioDevice fallo, re-inicializar con dispositivos predeterminados
    if (!openDefaultAudioDevice())
    {
        DBG("[AudioEngine] Error restoring audio device");
        isRecoveringDevice.store(false);
        return false;
    }

    deviceManager.addAudioCallback(this);
    DBG("[AudioEngine] Restored audio device successfully via initialiseWithDefaultDevices");
    isRecoveringDevice.store(false);
    return true;
}

void AudioEngine::audioDeviceIOCallbackWithContext(const float* const* inputChannelData,
                                                  int numInputChannels,
                                                  float* const* outputChannelData,
                                                  int numOutputChannels,
                                                  int numSamples,
                                                  const juce::AudioIODeviceCallbackContext& /*context*/)
{
    if (outputChannelData == nullptr || numOutputChannels == 0 || numSamples <= 0)
        return;

    // Los IIR del EQ y el limiter dejan denormales en pasajes silenciosos; en x86
    // eso multiplica el coste de un bloque por 10-100x. Los filtros de color ya
    // hacen snapToZero, pero el resto del camino no.
    const juce::ScopedNoDenormals noDenormals;

    // Ensure our internal buffers match current block samples
    deck1Buffer.clear(0, numSamples);
    deck2Buffer.clear(0, numSamples);
    cueBuffer.clear(0, numSamples);

    // 0. Controlador de fase (P3-bis): una sola evaluacion por bloque, sin allocs.
    //    Escribe pitchBend (aditivo) o publica un seek; los decks ya lo consumen abajo.
    processPhaseAlign();

    const auto samplerTiming = [](const DeckPlayer& deck) {
        SamplerBank::DeckTiming timing;
        const double gridBpm = deck.isLoaded() ? deck.getOriginalBpm() : 0.0;
        const double speed = (double)juce::jlimit(0.2f, 2.0f,
            1.0f + deck.getPitchPercent() / 100.0f + deck.getPitchBend());
        const double keyRate = deck.isKeylock() ? 1.0
            : std::pow(2.0, (double)deck.getKeyShiftSemitones() / 12.0);
        timing.bpm = gridBpm * speed * keyRate;
        timing.beatPosition = (deck.getPosition() - deck.getFirstBeatOffset()) * gridBpm / 60.0;
        timing.playing = deck.isPlaying() && !deck.isScratching();
        timing.seekSerial = deck.getUserSeekSerial();
        timing.loopLengthBeats = deck.isLooping() ? deck.getLoopLength() * gridBpm / 60.0 : 0.0;
        return timing;
    };
    std::array<SamplerBank::DeckTiming, 2> samplerDecks { samplerTiming(deck1), samplerTiming(deck2) };

    // 1. Fetch audio from streaming deck sources
    juce::AudioSourceChannelInfo d1Info(&deck1Buffer, 0, numSamples);
    deck1.getNextAudioBlock(d1Info);

    juce::AudioSourceChannelInfo d2Info(&deck2Buffer, 0, numSamples);
    deck2.getNextAudioBlock(d2Info);

    // ReplayGain 2 por pista (solo si el usuario lo activa en Ajustes): se aplica a la
    // salida de cada bandeja antes del mezclador.
    if (replayGainEnabled.load())
    {
        const int gainSamples = juce::jmin(numSamples, deck1Buffer.getNumSamples());
        const float g1 = deck1.getReplayGainLinear();
        if (std::abs(g1 - 1.0f) > 1.0e-6f) deck1Buffer.applyGain(0, gainSamples, g1);
        const int gainSamples2 = juce::jmin(numSamples, deck2Buffer.getNumSamples());
        const float g2 = deck2.getReplayGainLinear();
        if (std::abs(g2 - 1.0f) > 1.0e-6f) deck2Buffer.applyGain(0, gainSamples2, g2);
    }
    // F7: relevo. Un deck que se detuvo en su borde de sección arranca al otro
    // si quedó armado (Shift+PLAY); mismos atómicos que usa la UI.
    if (deck1.boundaryStopFired.exchange(false) && deck2.startAtBoundary.exchange(false))
    {
        if (deck2.isLoaded() && ! deck2.isPlaying())
            deck2.play();
    }
    if (deck2.boundaryStopFired.exchange(false) && deck1.startAtBoundary.exchange(false))
    {
        if (deck1.isLoaded() && ! deck1.isPlaying())
            deck1.play();
    }

    for (size_t d = 0; d < samplerDecks.size(); ++d)
    {
        auto& timing = samplerDecks[d];
        const auto end = samplerTiming(d == 0 ? deck1 : deck2);
        const double advance = (double)numSamples * timing.bpm / (60.0 * currentSampleRate);
        const bool sought = timing.seekSerial != samplerSeekSerial[d];
        // Pending seeks are consumed by the deck during rendering, not when requested.
        if (timing.playing && end.playing
            && (sought || std::abs(end.beatPosition - timing.beatPosition - advance) > 0.25))
            timing.beatPosition = end.beatPosition - advance;
        samplerSeekSerial[d] = timing.seekSerial;
    }

    // 2. Process DSP: Channel EQ, Color Filters, Deck FX Chains, Channel Faders, Crossfader, Master Gain, Cue Preescucha & Meters
    djMixer.setDeckBpm(0, static_cast<float>(deck1.getBpm()));
    djMixer.setDeckBpm(1, static_cast<float>(deck2.getBpm()));
    djMixer.setDeckBeatPhase(0, deck1.getBeatPhase());
    djMixer.setDeckBeatPhase(1, deck2.getBeatPhase());
    djMixer.process(deck1Buffer, deck2Buffer, masterBuffer, cueBuffer, numSamples);

    // 2b. Sampler al master post-crossfader (entra a la grabación)
    samplerBank.process(masterBuffer, numSamples, currentSampleRate, samplerDecks);

    // 2c. Micrófono (talkover): duck de la música (auto) y suma de la voz al
    //     master post-mezcla, antes de recorder/broadcast para heredar ambos.
    const int numMicInputs = juce::jmin(2, numInputChannels);
    if (numMicInputs > 0 && inputChannelData != nullptr && micChannel.isEnabled())
    {
        const float duck = micChannel.getCurrentDuckGain();
        if (duck < 0.999f)
            masterBuffer.applyGain(0, numSamples, duck);

        micChannel.process(inputChannelData, numMicInputs, numSamples, masterBuffer);
    }

    // 2d. Limiter master (siempre activo): limita salida + grabación + emisión.
    masterLimiter.process(masterBuffer, numSamples);

    // 3. Push to master recorder + broadcast (lock-free, zero allocation)
    audioRecorder.pushAudioBlock(masterBuffer, numSamples);
    broadcastService.pushAudioBlock(masterBuffer, numSamples);

    // 4. Write to physical audio output (DAC / CoreAudio)
    int masterPair = masterChannelPair.load(); // 0 = Ch 1-2, 1 = Ch 3-4
    int cuePair = cueChannelPair.load();       // 0 = Ch 1-2, 1 = Ch 3-4

    if (numOutputChannels >= 4)
    {
        for (int ch = 0; ch < numOutputChannels; ++ch)
        {
            auto* out = outputChannelData[ch];
            if (ch == masterPair * 2)
            {
                std::memcpy(out, masterBuffer.getReadPointer(0), sizeof(float) * (size_t)numSamples);
            }
            else if (ch == masterPair * 2 + 1)
            {
                std::memcpy(out, masterBuffer.getReadPointer(1), sizeof(float) * (size_t)numSamples);
            }
            else if (ch == cuePair * 2)
            {
                std::memcpy(out, cueBuffer.getReadPointer(0), sizeof(float) * (size_t)numSamples);
            }
            else if (ch == cuePair * 2 + 1)
            {
                std::memcpy(out, cueBuffer.getReadPointer(1), sizeof(float) * (size_t)numSamples);
            }
            else
            {
                std::memset(out, 0, sizeof(float) * (size_t)numSamples);
            }
        }
    }
    else
    {
        for (int ch = 0; ch < numOutputChannels; ++ch)
        {
            if (ch < 2)
            {
                auto* out = outputChannelData[ch];
                const auto* src = masterBuffer.getReadPointer(ch);
                std::memcpy(out, src, sizeof(float) * (size_t)numSamples);
            }
            else
            {
                std::memset(outputChannelData[ch], 0, sizeof(float) * (size_t)numSamples);
            }
        }
    }

    // 4b. P45 (Notion #21): deck de previsualización (GridEditor sin bandeja).
    // Monitoreo directo al par master del output físico; no entra al
    // recorder/broadcast ni al crossfader/EQ. RT-safe: buffer preasignado y
    // flag atómico (sin allocs ni locks en el callback).
    if (previewActive.load(std::memory_order_relaxed))
    {
        previewBuffer.clear(0, numSamples);
        juce::AudioSourceChannelInfo pvInfo(&previewBuffer, 0, numSamples);
        previewDeck.getNextAudioBlock(pvInfo);
        for (int ch = 0; ch < 2; ++ch)
        {
            if (masterPair * 2 + ch < numOutputChannels)
                juce::FloatVectorOperations::add(outputChannelData[masterPair * 2 + ch],
                                                 previewBuffer.getReadPointer(ch),
                                                 numSamples);
        }
    }
}

void AudioEngine::setTempoBlend(bool active)
{
    tempoBlendActive.store(active);
    writeBoolSetting(tempoBlendProperty, active);

    if (active)
    {
        phaseUserOverride.store(false); // reactivar el blend devuelve el mando
        applyTempoBlend(currentCrossfaderVal.load());
    }
    else
    {
        // Apagar TEMPO BLEND suelta tambien el enganche del boton SYNC.
        releaseSyncLock();
    }
}

void AudioEngine::setLoadLockEnabled(bool enabled)
{
    loadLockEnabled.store(enabled);
    writeBoolSetting(loadLockProperty, enabled);
}

void AudioEngine::setReplayGainEnabled(bool enabled)
{
    replayGainEnabled.store(enabled);
    writeBoolSetting(replayGainProperty, enabled);
}

void AudioEngine::setAutoplayOnLoadEnabled(bool enabled)
{
    autoplayOnLoadEnabled.store(enabled);
    writeBoolSetting(autoplayOnLoadProperty, enabled);
}

void AudioEngine::setMicEnabled(bool on)
{
    micChannel.enabled.store(on);
    writeBoolSetting(micEnabledProperty, on);
}

void AudioEngine::setMicDuckEnabled(bool on)
{
    micChannel.duckEnabled.store(on);
    writeBoolSetting(micDuckEnabledProperty, on);
}

void AudioEngine::setMicGainDb(float db)
{
    micChannel.gainDb.store(juce::jlimit(-60.0f, 24.0f, db));
    writeFloatSetting(micGainProperty, micChannel.gainDb.load());
}

void AudioEngine::setMicDuckDepthDb(float db)
{
    micChannel.duckDepthDb.store(juce::jlimit(-60.0f, 0.0f, db));
    writeFloatSetting(micDuckDepthProperty, micChannel.duckDepthDb.load());
}

void AudioEngine::setMasterCeilingDb(float db)
{
    masterLimiter.ceilingDb.store(juce::jlimit(-12.0f, 0.0f, db));
    writeFloatSetting(masterCeilingProperty, masterLimiter.ceilingDb.load());
}

double AudioEngine::normalizeBpmTo(double bpm, double referenceBpm)
{
    if (bpm <= 0.0 || referenceBpm <= 0.0)
        return bpm;
    double best = bpm;
    double bestDiff = std::abs(best - referenceBpm);
    const double candidates[] = { bpm, bpm * 2.0, bpm / 2.0, bpm * 4.0, bpm / 4.0 };
    for (double cand : candidates)
    {
        if (cand < 30.0 || cand > 300.0) continue;
        double diff = std::abs(cand - referenceBpm);
        if (diff < bestDiff - 1e-9)
        {
            bestDiff = diff;
            best = cand;
        }
    }
    return best;
}

bool AudioEngine::syncDeckTo(int deckIndex)
{
    auto& self  = getDeck(deckIndex);
    auto& other = getDeck(deckIndex == 0 ? 1 : 0);

    if (!other.isLoaded() || other.getBpm() <= 0.0 || self.getOriginalBpm() <= 0.0)
        return false;

    const int otherIndex = (deckIndex == 0) ? 1 : 0;
    // Toggle: pulsar SYNC otra vez sobre la misma bandeja suelta el enganche.
    if (syncLockActive.load() && syncLockMaster.load() == otherIndex)
    {
        releaseSyncLock();
        return false;
    }

    double otherBpm = normalizeBpmTo(other.getBpm(), self.getOriginalBpm());
    self.setPitchPercent((float)(((otherBpm / self.getOriginalBpm()) - 1.0) * 100.0));
    syncAppliedPitchPercent.store(self.getPitchPercent());

    // SYNC = tempo Y beat: tras igualar el BPM, alinear la fase del grid del
    // deck sincronizado con el otro. Se hace en FRACCION DE BEAT (independiente
    // del pitch): con 60/getBpm() la fase salia mal cuando el pitch no es 0 y
    // el seek caia fuera del beat (por eso no cuadraba la mezcla).
    const double pOther = 60.0 / other.getOriginalBpm();
    const double pSelf  = 60.0 / self.getOriginalBpm();
    if (pOther > 0.0 && pSelf > 0.0)
    {
        auto beatFrac = [] (const DeckPlayer& d, double p) -> double
        {
            double b = (d.getPosition() - d.getFirstBeatOffset()) / p;
            b -= std::floor (b);
            return b;
        };
        double errBeats = beatFrac (other, pOther) - beatFrac (self, pSelf);
        if (errBeats > 0.5) errBeats -= 1.0;
        if (errBeats < -0.5) errBeats += 1.0;
        if (std::abs (errBeats) > 0.002)
            self.setPosition (self.getPosition() + errBeats * pSelf, false);
    }

    // Dejar la bandeja enganchada (como VDJ): el controlador de fase la
    // mantiene alineada a partir de ahora, aunque TEMPO BLEND este apagado.
    syncLockMaster.store (otherIndex);
    syncLockActive.store (true);
    armPhaseAlign (otherIndex);
    return true;
}

void AudioEngine::dropSyncLockAtomics()
{
    syncLockActive.store (false);
    phaseUserOverride.store (true);
    if (std::abs (deck1.getPitchBend()) > 1e-6f || std::abs (deck2.getPitchBend()) > 1e-6f)
    {
        deck1.setPitchBend (0.0f);
        deck2.setPitchBend (0.0f);
    }
}

void AudioEngine::releasePhaseState()
{
    phaseAlignState = PhaseAlignState::Idle;
    phaseAlignArmedFlag = false;
    phaseAlignSeekCount = 0;
    phaseNudgeActiveFlag = false;
    phaseAppliedNudgeVal = 0.0f;
}

void AudioEngine::releaseSyncLock()
{
    // Limpieza completa (la usan el toggle, TEMPO BLEND, la carga de pista, el
    // seek manual y la intervencion de pitch): no debe quedar una alineacion armada.
    // El estado de fase lo escribe solo el hilo de audio, asi que aca se pide y
    // processPhaseAlign() lo aplica en el siguiente bloque.
    dropSyncLockAtomics();
    phaseCmd.store (phaseCmdRelease, std::memory_order_release);
}

void AudioEngine::releaseSyncLockNow()
{
    // Misma limpieza desde el propio controlador de fase, que ya es el dueno del
    // estado: no hace falta pasar por phaseCmd.
    dropSyncLockAtomics();
    releasePhaseState();
}

void AudioEngine::setCrossfader(float val)
{
    val = juce::jlimit(-1.0f, 1.0f, val);
    currentCrossfaderVal.store(val);
    djMixer.setCrossfader(val);

    if (tempoBlendActive.load() && deck1.isLoaded() && deck2.isLoaded())
    {
        CrossfaderZone currentZone = (val <= -0.75f) ? CrossfaderZone::Deck1
                                   : (val >=  0.75f) ? CrossfaderZone::Deck2
                                                     : CrossfaderZone::Center;

        // Check for zone transition into center to align beat phase cleanly
        int masterToAlign = -1;
        if (lastCrossfaderZone == CrossfaderZone::Deck1 && currentZone == CrossfaderZone::Center
            && deck1.isPlaying() && deck2.isPlaying())
        {
            masterToAlign = 0;
        }
        else if (lastCrossfaderZone == CrossfaderZone::Deck2 && currentZone == CrossfaderZone::Center
                 && deck1.isPlaying() && deck2.isPlaying())
        {
            masterToAlign = 1;
        }
        lastCrossfaderZone = currentZone;

        // El blend primero: deja asentado el pitchPercent que sirve de referencia al
        // controlador para detectar una intervencion manual del pitch.
        applyTempoBlend(val);

        if (masterToAlign >= 0)
        {
            // P3-ter: el cruce de zona SOLO arma (armPhaseAlign).
            armPhaseAlign(masterToAlign);
        }
    }
}

void AudioEngine::applyTempoBlend(float val)
{
    if (!tempoBlendActive.load()) return;
    if (!deck1.isLoaded() || !deck2.isLoaded()) return;

    double b1 = deck1.getOriginalBpm();
    double b2 = deck2.getOriginalBpm();
    if (b1 <= 0.0 || b2 <= 0.0)
        return;

    // Normalize to avoid half/double-time jumps
    double b1n = normalizeBpmTo(b1, b2);
    double b2n = normalizeBpmTo(b2, b1n);
    b1 = b1n;
    b2 = b2n;

    // Normalized crossfader: 0.0 (Deck 1) to 1.0 (Deck 2)
    double t = juce::jlimit(0.0, 1.0, (val + 1.0) / 2.0);

    // Interpolated target BPM for the entire mix
    double targetBpm = b1 * (1.0 - t) + b2 * t;

    // Calculate required pitch percent offsets
    double pitchPercent1 = ((targetBpm / b1) - 1.0) * 100.0;
    double pitchPercent2 = ((targetBpm / b2) - 1.0) * 100.0;

    // SYNC tiene prioridad: mientras hay lock, TEMPO BLEND no escribe el pitch
    // del esclavo (si no, el detector de intervencion suelta el SYNC al mover el fader).
    const bool lockActive = syncLockActive.load();
    const int lockMaster = syncLockMaster.load();
    if (!(lockActive && lockMaster == 1))
        deck1.setPitchPercent((float)pitchPercent1);
    if (!(lockActive && lockMaster == 0))
        deck2.setPitchPercent((float)pitchPercent2);
}

// Helpers puros y testeables (P3-bis)
double AudioEngine::wrappedPhaseError(double masterPhaseSec, double slavePhaseSec, double interval)
{
    if (interval <= 0.0) return 0.0;
    double error = masterPhaseSec - slavePhaseSec;
    if (error > interval * 0.5) error -= interval;
    if (error < -interval * 0.5) error += interval;
    return error;
}

double AudioEngine::quantizedSeekDelta(double errorSec, double interval)
{
    if (interval <= 0.0) return 0.0;
    // error < 0 => slave adelantado: hay que saltar al siguiente ciclo del grid del master
    // para caer exactamente en la fase del master. Siempre hacia delante.
    double delta = errorSec + (errorSec < 0.0 ? interval : 0.0);
    if (delta < 0.0) delta = 0.0;
    return delta;
}

void AudioEngine::armPhaseAlign(int masterDeckIndex)
{
    // Solo publica la intencion: el estado de fase lo escribe processPhaseAlign().
    phaseCmd.store (masterDeckIndex == 0 ? phaseCmdArmMaster0 : phaseCmdArmMaster1,
                    std::memory_order_release);
    phaseUserOverride.store(false); // el cruce al centro vuelve a ceder el mando
}

void AudioEngine::processPhaseAlign()
{
    // Los pedidos del hilo de mensajes se consumen ANTES de cualquier guard: una
    // suelta pendiente tiene que aplicarse aunque las bandejas esten paradas o
    // sin cargar, y un armado no puede quedarse sin efecto por un return temprano.
    const int cmd = phaseCmd.exchange (phaseCmdNone, std::memory_order_acq_rel);
    if (cmd == phaseCmdRelease)
    {
        releasePhaseState();
    }
    else if (cmd != phaseCmdNone)
    {
        phaseAlignMasterIndexVal = cmd - phaseCmdArmMaster0;
        phaseAlignState = PhaseAlignState::Settle;
        phaseAlignSettleBlocks = 0;
        phaseAlignSeekCount = 0;
        phaseAlignArmedFlag = true;
        phaseNudgeActiveFlag = false;
        phaseAppliedNudgeVal = 0.0f;
    }

    // Lo arma TEMPO BLEND (al cruzar el fader) o el boton SYNC; con este
    // segundo sigue trabado aunque TEMPO BLEND este apagado.
    if (!tempoBlendActive.load() && !phaseAlignArmedFlag && !syncLockActive.load()) return;
    if (!deck1.isLoaded() || !deck2.isLoaded()) return;

    // P3 sobre P5: el BPM y el offset llegan del worker de analisis. Hasta que
    // ambos decks los tengan, el grid caeria al fallback de 120 BPM y el
    // controlador podria seekear/nudgear sobre un compas equivocado.
    if (deck1.getBpm() <= 0.0 || deck2.getBpm() <= 0.0) return;

    if (phaseAlignState == PhaseAlignState::Idle && phaseAlignArmedFlag)
    {
        phaseAlignState = PhaseAlignState::Settle;
        phaseAlignSettleBlocks = 0;
        phaseAlignSeekCount = 0;
    }

    // Opcion A: si el fader esta aparcado en un lado, el master es la bandeja
    // que suena. Asi el seek (cuando toque) cae siempre en la muteada.
    const float xf = currentCrossfaderVal.load();
    const int masterIdx = syncLockActive.load()
                              ? syncLockMaster.load()
                              : (tempoBlendActive.load() && std::abs(xf) >= phaseSilentXf
                                     ? ((xf < 0.0f) ? 0 : 1)
                                     : phaseAlignMasterIndexVal);
    const int slaveIdx = (masterIdx == 0) ? 1 : 0;
    auto& masterDeck = getDeck(masterIdx);
    auto& slaveDeck  = getDeck(slaveIdx);

    // Un seek solo es aceptable si la bandeja a mover NO se oye. Si suena, la
    // fase se corrige con nudge (bend <=1 %), nunca con un salto audible.
    const bool slaveInaudible = (slaveIdx == 0) ? (xf >= phaseSilentXf) : (xf <= -phaseSilentXf);

    // Intervencion manual del transporte: si el usuario mueve una bandeja (onda,
    // MIDI, jog), el controlador se desarma. Antes el rearme por deriva (>25 ms)
    // volvia a alinear y seekeaba la OTRA bandeja al mismo instante, asi que un
    // arrastre en la mitad izquierda movia las dos.
    const juce::uint32 s1 = deck1.getUserSeekSerial();
    const juce::uint32 s2 = deck2.getUserSeekSerial();
    if (s1 != lastUserSeek1 || s2 != lastUserSeek2)
    {
        lastUserSeek1 = s1;
        lastUserSeek2 = s2;
        if (phaseNudgeActiveFlag || std::abs(slaveDeck.getPitchBend()) > 1e-6f)
        {
            slaveDeck.setPitchBend(0.0f);
            phaseAppliedNudgeVal = 0.0f;
            phaseNudgeActiveFlag = false;
        }
        releaseSyncLockNow();
        return;
    }

    // Intervencion de pitch del esclavo: se comprueba ANTES del guard de
    // isPlaying (no toca audio) para detectarlo tambien con las bandejas paradas.
    if (syncLockActive.load())
    {
        const float applied = syncAppliedPitchPercent.load();
        const float actual = slaveDeck.getPitchPercent();
        if (std::abs (actual - applied) > 0.005f)
        {
            releaseSyncLockNow();
            return;
        }
    }

    if (!masterDeck.isPlaying() || !slaveDeck.isPlaying()) return;
    if (masterDeck.isScratching() || slaveDeck.isScratching()) return;

    // SYNC continuo: solo con las dos bandejas sonando. Si el master cambia de
    // tempo (slider de pitch), el esclavo lo sigue como en VDJ.
    if (syncLockActive.load() && masterDeck.getBpm() > 0.0 && slaveDeck.getOriginalBpm() > 0.0)
    {
        const double slaveOrig = slaveDeck.getOriginalBpm();
        const double target = normalizeBpmTo (masterDeck.getBpm(), slaveOrig);
        const double pct = (target / slaveOrig - 1.0) * 100.0;
        if (std::abs (pct - (double) slaveDeck.getPitchPercent()) > 0.0005)
        {
            slaveDeck.setPitchPercent ((float) pct);
            syncAppliedPitchPercent.store (slaveDeck.getPitchPercent());
        }
    }
    // Abortar por intervencion del usuario: comparar getPitchBend() con el ultimo nudge escrito por el controlador
    if (phaseNudgeActiveFlag)
    {
        const float pb = slaveDeck.getPitchBend();
        if (std::abs(pb - phaseAppliedNudgeVal) > phaseAbortNudgeTol)
        {
            slaveDeck.setPitchBend(0.0f);
            phaseAppliedNudgeVal = 0.0f;
            phaseNudgeActiveFlag = false;
            phaseAlignState = PhaseAlignState::Idle;
            phaseAlignArmedFlag = false;
            phaseAlignSeekCount = 0;
            return;
        }
    }

    const double beatInterval = deckBeatInterval(masterDeck);
    const double masterPhase  = deckPhaseSeconds(masterDeck);
    const double slavePhase   = deckPhaseSeconds(slaveDeck);
    const double error        = wrappedPhaseError(masterPhase, slavePhase, beatInterval);
    const double errorAbs     = std::abs(error);

    // Auto re-armado si la deriva supera ~25 ms estando enclavado (Idle).
    // Desactivado mientras el usuario mande (seek manual): su intervencion no
    // se revierte sola.
    if (phaseAlignState == PhaseAlignState::Idle && phaseAlignArmedFlag == false
        && !phaseUserOverride.load())
    {
        // P85: si el pitch quedó clampeado (diferencia de BPM fuera del rango),
        // la fase nunca converge y el re-armado en bucle seekearía la bandeja
        // muda eternamente (su onda salta sin parar). Sin pitch alcanzable no
        // hay alineación posible: no re-armar.
        const double rearmThreshold = syncLockActive.load() ? phaseDeadbandSec : phaseDriftRearmSec;
        if (errorAbs > rearmThreshold
            && !masterDeck.isPitchClamped() && !slaveDeck.isPitchClamped())
        {
            phaseAlignArmedFlag = true;
            phaseAlignState = PhaseAlignState::Settle;
            phaseAlignSettleBlocks = 0;
            phaseAlignSeekCount = 0;
        }
        else
        {
            return;
        }
    }

    if (phaseAlignState == PhaseAlignState::Settle)
    {
        if (phaseNudgeActiveFlag)
        {
            slaveDeck.setPitchBend(0.0f);
            phaseAppliedNudgeVal = 0.0f;
            phaseNudgeActiveFlag = false;
        }
        ++phaseAlignSettleBlocks;
        if (phaseAlignSettleBlocks >= phaseAlignSettleBlocksCount)
            phaseAlignState = PhaseAlignState::Measure;
        return;
    }

    if (phaseAlignState == PhaseAlignState::Measure)
    {
        // Convergido
        if (errorAbs < phaseDeadbandSec)
        {
            if (phaseNudgeActiveFlag || std::abs(slaveDeck.getPitchBend()) > 1e-6f)
            {
                slaveDeck.setPitchBend(0.0f);
                phaseAppliedNudgeVal = 0.0f;
                phaseNudgeActiveFlag = false;
            }
            if (!syncLockActive.load())
            {
                phaseAlignState = PhaseAlignState::Idle;
                phaseAlignArmedFlag = false;
                phaseAlignSeekCount = 0;
            }
            return;
        }

        // Desfase grande (>15 ms): UN seek por iteracion, SOLO si la bandeja
        // esta muteada (inaudible). Si suena, cae al nudge de abajo.
        // P85: con pitch clampeado el re-anclaje no converge; decae a nudge
        // en vez de saltar la bandeja muda en bucle.
        if (errorAbs > phaseReanchorSec && slaveInaudible
            && !masterDeck.isPitchClamped() && !slaveDeck.isPitchClamped())
        {
            if (phaseAlignSeekCount >= phaseAlignMaxSeeks)
            {
                if (phaseNudgeActiveFlag)
                {
                    slaveDeck.setPitchBend(0.0f);
                    phaseAppliedNudgeVal = 0.0f;
                    phaseNudgeActiveFlag = false;
                }
                phaseAlignState = PhaseAlignState::Idle;
                phaseAlignArmedFlag = false;
                phaseAlignSeekCount = 0;
                return;
            }
            if (phaseNudgeActiveFlag)
            {
                slaveDeck.setPitchBend(0.0f);
                phaseAppliedNudgeVal = 0.0f;
                phaseNudgeActiveFlag = false;
            }
            const double delta = quantizedSeekDelta(error, beatInterval);
            if (delta > 0.0)
                slaveDeck.seekRelative(delta, false); // seek del controlador, no del usuario
            ++phaseAlignSeekCount;
            phaseAlignState = PhaseAlignState::Settle;
            phaseAlignSettleBlocks = 0;
            return;
        }

        // Nudge aditivo <=1 %: correccion sin salto. Se aplica siempre que no
        // se haya seekeado, incluidos los desfases grandes de una bandeja que
        // suena (el seek ahi seria audible).
        float nudge = phaseNudgeFor(error, beatInterval);
        nudge = static_cast<float>(juce::jlimit(-phaseMaxNudge, phaseMaxNudge, (double)nudge));
        if (std::abs((double)nudge - (double)phaseAppliedNudgeVal) > 1e-7)
        {
            slaveDeck.setPitchBend(nudge);
            phaseAppliedNudgeVal = nudge;
        }
        phaseNudgeActiveFlag = std::abs((double)nudge) > 1e-7;
        // seguir midiendo - stay in Measure
        return;
    }
}
