#include "DeckComponent.h"
#include "BpmFormat.h"
#include "LucideIcons.h"
#include "UiPalette.h"
#include "YouTubeVideoComponent.h"
#include "../services/YouTubeService.h"
#include "../services/YouTubeAudioDownloader.h"
#include "../services/ThumbnailCache.h"
#include "../audio/AudioEngine.h"
#include "../services/LibraryCacheManager.h"
#include <cstdio>
#include <cmath>
#include <thread>

namespace
{
// El rótulo del pad (VOC/DRM/BAS/OTH) es técnico; el tooltip usa el nombre
// legible en el idioma activo de la interfaz.
juce::String stemLabelLocalized(int index, bool twoStem)
{
    switch (index)
    {
        case 0:  return LanguageManager::trUtf8("voz", "vocals");
        case 1:  return twoStem ? LanguageManager::trUtf8("instrumental", "instrumental")
                                : LanguageManager::trUtf8("batería", "drums");
        case 2:  return LanguageManager::trUtf8("bajo", "bass");
        default: return LanguageManager::trUtf8("otros", "other");
    }
}
} // namespace

DeckComponent::DeckComponent(int deckNum, DeckPlayer& player, AudioEngine& audioEngine, juce::Colour accentColour)
    : deckIndex(deckNum), deck(player), engine(audioEngine), accent(accentColour),
      overviewWaveform(player, accentColour, deckNum),
      sectionPanel(player), jogWheel(player, accentColour)
{
    pitchSlider.setLookAndFeel(&djLookAndFeel);

    juce::String initialTitle = LanguageManager::trUtf8("Bandeja ", "Deck ") + juce::String(deckIndex + 1);
    juce::String initialArtist = LanguageManager::trUtf8("Sin pista cargada", "No track loaded");
    double initialBpm = 0.0;

    coverArtImage = CoverArtGenerator::getCoverForTrack(initialTitle, 256);
    jogWheel.setTrackInfo(initialTitle, initialBpm, accent);

    // Track Title & Artist
    titleLabel.setText(initialTitle, juce::dontSendNotification);
    titleLabel.setFont(juce::FontOptions(13.5f, juce::Font::bold));
    titleLabel.setColour(juce::Label::textColourId, juce::Colours::white);
    addAndMakeVisible(titleLabel);

    artistLabel.setText(initialArtist, juce::dontSendNotification);
    artistLabel.setFont(juce::FontOptions(11.0f));
    artistLabel.setColour(juce::Label::textColourId, juce::Colour::fromRGB(142, 149, 165));
    addAndMakeVisible(artistLabel);

    // Right Header Metadata: Time Remaining, Key Badge, BPM
    timeRemainingLabel.setText("00:00.0", juce::dontSendNotification);
    timeRemainingLabel.setFont(juce::FontOptions(13.5f, juce::Font::bold));
    timeRemainingLabel.setColour(juce::Label::textColourId, juce::Colours::white);
    timeRemainingLabel.setJustificationType(juce::Justification::centredRight);
    addAndMakeVisible(timeRemainingLabel);

    keyBadge.setText("--", juce::dontSendNotification);
    keyBadge.setFont(juce::FontOptions(10.5f, juce::Font::bold));
    keyBadge.setColour(juce::Label::textColourId, juce::Colour::fromRGB(142, 149, 165));
    keyBadge.setColour(juce::Label::backgroundColourId, juce::Colour::fromRGB(142, 149, 165).withAlpha(0.12f));
    keyBadge.setColour(juce::Label::outlineColourId, juce::Colour::fromRGB(142, 149, 165).withAlpha(0.25f));
    keyBadge.setJustificationType(juce::Justification::centred);
    addAndMakeVisible(keyBadge);

    bpmLabel.setText("--", juce::dontSendNotification);
    bpmLabel.setFont(juce::FontOptions(13.5f, juce::Font::bold));
    bpmLabel.setColour(juce::Label::textColourId, juce::Colours::white);
    bpmLabel.setJustificationType(juce::Justification::centredRight);
    addAndMakeVisible(bpmLabel);

    // Overview Waveform
    addAndMakeVisible(overviewWaveform);
    overviewWaveform.onVideoSeek = [this](double seconds) { seekVideo(seconds); };
    addChildComponent(sectionPanel);

    // Pitch Section Controls
    syncButton.setText("SYNC");
    syncButton.setFontSize(10.0f);
    syncButton.setCornerRadius(3.0f);
    syncButton.setCustomColours(juce::Colour::fromRGB(24, 27, 36),
                                juce::Colour::fromRGB(142, 149, 165),
                                juce::Colour::fromRGB(142, 149, 165),
                                juce::Colour::fromRGB(38, 43, 56));
    syncButton.setClickingTogglesState(true);
    syncButton.setToggleState(false, juce::dontSendNotification);
    syncButton.onClick = [this]() {
        // El enganche se pinta en el ESCLAVO: el master es la referencia y no
        // recibe pitch, asi que no debe verse enganchado.
        const bool wasLocked = engine.isSyncLocked() && engine.syncLockMasterIndex() != deckIndex;
        const bool applied = engine.syncDeckTo(deckIndex);
        const bool lockedNow = engine.isSyncLocked() && engine.syncLockMasterIndex() != deckIndex;

        // Un clic nuevo manda sobre cualquier flash anterior.
        syncFlashActive = false;

        // syncDeckTo devuelve false tanto si el sync no era aplicable (otra bandeja
        // vacia / BPM invalido) como si acaba de soltar un enganche por toggle.
        // Soltar es la unica causa sin error: estaba enganchado y ahora no lo esta.
        if (!applied && !(wasLocked && !lockedNow))
        {
            syncShownLocked = lockedNow;
            syncFlashActive = true;
            syncButton.setToggleState(lockedNow, juce::dontSendNotification);
            syncButton.setCustomColours(juce::Colour::fromRGB(180, 118, 20), juce::Colours::white,
                                        juce::Colours::white, juce::Colour::fromRGB(217, 155, 40));

            juce::Component::SafePointer<DeckComponent> safe (this);
            juce::Timer::callAfterDelay(800, [safe]() {
                if (safe == nullptr) return;
                safe->syncFlashActive = false;
                safe->updateSyncButton(true);
            });
            return;
        }

        updateSyncButton();
    };
    addAndMakeVisible(syncButton);
    updateSyncButton();

    // Key Lock / Master Tempo toggle (default ON)
    keyLockButton.setText("KEY");
    keyLockButton.setFontSize(10.0f);
    keyLockButton.setCornerRadius(3.0f);
    keyLockButton.setClickingTogglesState(true);
    keyLockButton.setToggleState(deck.isKeylock(), juce::dontSendNotification);
    updateKeyLockButton();
    keyLockButton.onClick = [this]() {
        deck.setKeylock(keyLockButton.getToggleState());
        updateKeyLockButton();
    };
    keyLockButton.setTooltip(LanguageManager::trUtf8("Key Lock: el pitch no desafina", "Key Lock: pitch keeps key"));
    addAndMakeVisible(keyLockButton);

    // P20: Key Shift — transpone ±1 semitono por clic (±6 máx., mezcla armónica)
    auto ksNeutral = [](DjButton& b) {
        b.setFontSize(10.0f);
        b.setCornerRadius(3.0f);
        b.setCustomColours(juce::Colour::fromRGB(24, 27, 36),
                           juce::Colours::white,
                           juce::Colour::fromRGB(142, 149, 165),
                           juce::Colour::fromRGB(38, 43, 56));
    };
    ksNeutral(keyShiftDownButton);
    ksNeutral(keyShiftUpButton);
    keyShiftDownButton.setIcon(LucideIcons::IconType::ChevronDown, 12.0f);
    keyShiftUpButton.setIcon(LucideIcons::IconType::ChevronUp, 12.0f);
    keyShiftDownButton.onClick = [this]() {
        deck.setKeyShiftSemitones(deck.getKeyShiftSemitones() - 1);
        updateKeyShiftDisplay();
    };
    keyShiftUpButton.onClick = [this]() {
        deck.setKeyShiftSemitones(deck.getKeyShiftSemitones() + 1);
        updateKeyShiftDisplay();
    };
    keyShiftDownButton.setTooltip(LanguageManager::trUtf8("Key Shift: baja 1 semitono (±6 máx.)", "Key Shift: down 1 semitone (±6 max)"));
    keyShiftUpButton.setTooltip(LanguageManager::trUtf8("Key Shift: sube 1 semitono (±6 máx.)", "Key Shift: up 1 semitone (±6 max)"));
    addAndMakeVisible(keyShiftDownButton);
    addAndMakeVisible(keyShiftUpButton);

    keyShiftLabel.setFont(juce::FontOptions(9.0f, juce::Font::bold));
    keyShiftLabel.setJustificationType(juce::Justification::centred);
    keyShiftLabel.setColour(juce::Label::textColourId, juce::Colour::fromRGB(142, 149, 165));
    keyShiftLabel.setInterceptsMouseClicks(true, false);
    keyShiftLabel.setTooltip(LanguageManager::trUtf8("Key Shift activo (clic para resetear a 0)", "Active Key Shift (click to reset to 0)"));
    addAndMakeVisible(keyShiftLabel);
    updateKeyShiftDisplay();

    // P16: abre el editor de beat grid. P74: texto visible para que no sea un
    // botón mudo hasta que aparece el tooltip; se ajusta por modo en resized().
    gridButton.setText(LanguageManager::trUtf8("BEAT GRID", "BEAT GRID"));
    gridButton.setFontSize(10.0f);
    gridButton.setCornerRadius(3.0f);
    gridButton.setCustomColours(juce::Colour::fromRGB(24, 27, 36),
                                juce::Colour::fromRGB(142, 149, 165),
                                juce::Colour::fromRGB(142, 149, 165),
                                juce::Colour::fromRGB(38, 43, 56));
    gridButton.onClick = [this]() {
        if (!isVideoMode && deck.isLoaded() && onEditGrid)
            onEditGrid(deckIndex);
    };
    gridButton.setTooltip(LanguageManager::trUtf8("Editor de beat grid", "Beat grid editor"));
    addAndMakeVisible(gridButton);

    pitchBpmLabel.setText(juce::String(initialBpm, 1), juce::dontSendNotification);
    pitchBpmLabel.setFont(juce::FontOptions(12.0f, juce::Font::bold));
    pitchBpmLabel.setColour(juce::Label::textColourId, juce::Colours::white);
    pitchBpmLabel.setJustificationType(juce::Justification::centred);
    addAndMakeVisible(pitchBpmLabel);

    pitchDeltaLabel.setText("0.0%", juce::dontSendNotification);
    pitchDeltaLabel.setFont(juce::FontOptions(10.0f));
    pitchDeltaLabel.setColour(juce::Label::textColourId, juce::Colour::fromRGB(142, 149, 165));
    pitchDeltaLabel.setJustificationType(juce::Justification::centred);
    addAndMakeVisible(pitchDeltaLabel);

    pitchSlider.setSliderStyle(juce::Slider::LinearVertical);
    pitchSlider.setTextBoxStyle(juce::Slider::NoTextBox, false, 0, 0);
    pitchSlider.setRange(-10.0, 10.0, 0.05);
    pitchSlider.setValue(0.0);
    pitchSlider.setDoubleClickReturnValue(true, 0.0);
    pitchSlider.onValueChange = [this]() {
        float p = (float)pitchSlider.getValue();
        deck.setPitchPercent(p);
        pitchDeltaLabel.setText((p >= 0.0f ? "+" : "") + juce::String(p, 1) + "%", juce::dontSendNotification);
    };
    addAndMakeVisible(pitchSlider);

    pitchBendDownButton.setIcon(LucideIcons::IconType::Minus, 11.0f);
    pitchBendDownButton.setCornerRadius(3.0f);
    pitchBendDownButton.setCustomColours(juce::Colour::fromRGB(22, 24, 32),
                                         juce::Colour::fromRGB(142, 149, 165),
                                         juce::Colour::fromRGB(142, 149, 165),
                                         juce::Colour::fromRGB(38, 43, 56));
    // P32b: pitch bend al mantener pulsado (estandar CDJ/rekordbox/Serato/Traktor).
    // onStateChange se dispara al pulsar (isDown) y al soltar/salir; con Key Lock
    // ON solo nudgeo de tempo. El fader sigue siendo el unico control de pitch fijo.
    pitchBendDownButton.onStateChange = [this]() {
        deck.setPitchBend(pitchBendDownButton.isDown() ? -0.04f : 0.0f);
    };
    addAndMakeVisible(pitchBendDownButton);
    pitchBendDownButton.setTooltip(LanguageManager::trUtf8("Tempo momentáneo: baja 4% mientras lo mantienes", "Momentary tempo: -4% while held"));

    pitchBendUpButton.setIcon(LucideIcons::IconType::Plus, 11.0f);
    pitchBendUpButton.setCornerRadius(3.0f);
    pitchBendUpButton.setCustomColours(juce::Colour::fromRGB(22, 24, 32),
                                       juce::Colour::fromRGB(142, 149, 165),
                                       juce::Colour::fromRGB(142, 149, 165),
                                       juce::Colour::fromRGB(38, 43, 56));
    pitchBendUpButton.onStateChange = [this]() {
        deck.setPitchBend(pitchBendUpButton.isDown() ? 0.04f : 0.0f);
    };
    addAndMakeVisible(pitchBendUpButton);
    pitchBendUpButton.setTooltip(LanguageManager::trUtf8("Tempo momentáneo: sube 4% mientras lo mantienes", "Momentary tempo: +4% while held"));

    // Center Platter
    addAndMakeVisible(jogWheel);

    // Bottom Controls Bar (PLAY, CUE, Loop)
    playButton.setIcon(LucideIcons::IconType::Play, 13.0f);
    playButton.setText("PLAY");
    playButton.setFontSize(11.5f);
    playButton.setCornerRadius(3.0f);
    playButton.setCustomColours(juce::Colour::fromRGB(24, 27, 35),
                                juce::Colours::white,
                                juce::Colour::fromRGB(30, 215, 96),
                                juce::Colour::fromRGB(38, 43, 56));
    playButton.onClick = [this]() {
        // F7: Shift+PLAY arma el relevo (este deck se detiene en el próximo
        // borde de sección; el otro arranca en ese instante si está cargado).
        if (juce::ModifierKeys::getCurrentModifiers().isShiftDown())
        {
            if (deck.isLoaded())
            {
                const bool arm = ! deck.stopAtBoundary.load();
                deck.stopAtBoundary.store(arm);
                auto& other = engine.getDeck(1 - deckIndex);
                other.startAtBoundary.store(arm && other.isLoaded());
            }
            return;
        }
        togglePlayPause();
    };
    addAndMakeVisible(playButton);
    playButton.setTooltip(LanguageManager::trUtf8("Reproducir o pausar la pista", "Play or pause the track"));

    cueButton.setIcon(LucideIcons::IconType::Disc, 13.0f);
    cueButton.setText("CUE");
    cueButton.setFontSize(11.5f);
    cueButton.setCornerRadius(3.0f);
    cueButton.setCustomColours(juce::Colour::fromRGB(24, 27, 35),
                               juce::Colour::fromRGB(245, 158, 11),
                               juce::Colour::fromRGB(245, 158, 11),
                               juce::Colour::fromRGB(38, 43, 56));
    cueButton.onClick = [this]() {
        triggerCue();
    };
    addAndMakeVisible(cueButton);
    cueButton.setTooltip(LanguageManager::trUtf8("En pausa: pre-escucha desde el CUE · suena: vuelve al CUE", "Paused: preview from cue · playing: return to cue"));

    // Hot Cue pads (style matching STEMS/FX; session-RAM only, same store as MIDI pads)
    hotCueRowLabel.setText("HOT CUE", juce::dontSendNotification);
    hotCueRowLabel.setFont(juce::FontOptions(9.5f, juce::Font::bold));
    hotCueRowLabel.setColour(juce::Label::textColourId, juce::Colour::fromRGB(142, 149, 165));
    hotCueRowLabel.setJustificationType(juce::Justification::centredLeft);
    addAndMakeVisible(hotCueRowLabel);

    for (int i = 0; i < DeckPlayer::numHotCues; ++i)
    {
        auto& pad = hotCueButtons[static_cast<size_t>(i)];
        pad.setText(juce::String(i + 1));
        pad.setFontSize(10.5f);
        pad.setTooltip(LanguageManager::trUtf8("Hot cue: guarda o salta al punto · clic derecho: menú", "Hot cue: set or jump to point · right-click: menu"));
        pad.setCornerRadius(3.0f);
        pad.setCustomColours(juce::Colour::fromRGB(24, 26, 32),
                             DeckPlayer::hotCueColour(i),
                             DeckPlayer::hotCueColour(i),
                             juce::Colour::fromRGB(45, 50, 65));
        pad.onClick = [this, i]() {
            if (isVideoMode || !deck.isLoaded())
                return;
            if (deck.hasHotCue(i))
            {
                engine.ensureAudioDeviceRunning();
                deck.jumpToHotCue(i);
            }
            else
            {
                deck.setHotCue(i, deck.getPosition());
                persistHotCues();
            }
            refreshHotCueButtons();
        };
        // P27: el clic derecho (borrado) llega por el listener del componente
        pad.addMouseListener(this, false);
        addAndMakeVisible(pad);
    }

    // DjButton ignora el nombre del constructor: el texto hay que fijarlo.
    magicCuesButton.setText("MAG");
    magicCuesButton.setFontSize(9.0f);
    magicCuesButton.setCornerRadius(3.0f);
    magicCuesButton.setTooltip(LanguageManager::trUtf8("Magic Cues: preset automático en los 8 pads · clic para alternar",
                                                       "Magic Cues: automatic preset across the 8 pads · click to toggle"));
    magicCuesButton.setCustomColours(juce::Colour::fromRGB(20, 23, 30),
                                     juce::Colour::fromRGB(142, 149, 165),
                                     juce::Colour::fromRGB(142, 149, 165),
                                     juce::Colour::fromRGB(38, 43, 56));
    magicCuesButton.onClick = [this]() {
        if (isVideoMode || !deck.isLoaded())
            return;
        deck.setMagicCuesEnabled(!deck.isMagicCuesEnabled());
        refreshHotCueButtons();
    };
    addAndMakeVisible(magicCuesButton);
    refreshHotCueButtons();

    // Grouped Loop Controls
    loopPrevButton.setIcon(LucideIcons::IconType::ChevronLeft, 11.0f);
    loopPrevButton.setCornerRadius(3.0f);
    loopPrevButton.setCustomColours(juce::Colour::fromRGB(20, 23, 30),
                                    juce::Colour::fromRGB(142, 149, 165),
                                    juce::Colour::fromRGB(142, 149, 165),
                                    juce::Colour::fromRGB(38, 43, 56));
    loopPrevButton.onClick = [this]() {
        if (currentLoopBeats > 1) currentLoopBeats /= 2;
        loopBeatsButton.setText(juce::String(currentLoopBeats));
        if (deck.isLooping())
        {
            double beatSec = 60.0 / deck.getBpm();
            deck.setLoop(deck.getPosition(), currentLoopBeats * beatSec, true);
        }
    };
    addAndMakeVisible(loopPrevButton);
    loopPrevButton.setTooltip(LanguageManager::trUtf8("Mitad de beats para el loop", "Halve the loop length in beats"));

    loopBeatsButton.setIcon(LucideIcons::IconType::Repeat, 12.0f);
    loopBeatsButton.setText(juce::String(currentLoopBeats));
    loopBeatsButton.setFontSize(11.0f);
    loopBeatsButton.setCornerRadius(3.0f);
    loopBeatsButton.setCustomColours(juce::Colour::fromRGB(24, 27, 35),
                                     juce::Colours::white,
                                     juce::Colour::fromRGB(142, 149, 165),
                                     juce::Colour::fromRGB(38, 43, 56));
    loopBeatsButton.setClickingTogglesState(true);
    loopBeatsButton.onClick = [this]() {
        if (deck.isLooping())
        {
            deck.exitLoop();
            loopBeatsButton.setCustomColours(juce::Colour::fromRGB(24, 27, 35),
                                             juce::Colours::white,
                                             juce::Colour::fromRGB(142, 149, 165),
                                             juce::Colour::fromRGB(38, 43, 56));
        }
        else
        {
            double beatSec = 60.0 / deck.getBpm();
            deck.setLoop(deck.getPosition(), currentLoopBeats * beatSec, true);
            loopBeatsButton.setCustomColours(juce::Colour::fromRGB(37, 99, 235),
                                             juce::Colours::white,
                                             juce::Colours::white,
                                             juce::Colour::fromRGB(59, 130, 246));
        }
    };
    addAndMakeVisible(loopBeatsButton);
    loopBeatsButton.setTooltip(LanguageManager::trUtf8("Activa o desactiva el loop del tamaño indicado", "Toggle the loop of the shown size"));

    loopNextButton.setIcon(LucideIcons::IconType::ChevronRight, 11.0f);
    loopNextButton.setCornerRadius(3.0f);
    loopNextButton.setCustomColours(juce::Colour::fromRGB(20, 23, 30),
                                    juce::Colour::fromRGB(142, 149, 165),
                                    juce::Colour::fromRGB(142, 149, 165),
                                    juce::Colour::fromRGB(38, 43, 56));
    loopNextButton.onClick = [this]() {
        if (currentLoopBeats < 32) currentLoopBeats *= 2;
        loopBeatsButton.setText(juce::String(currentLoopBeats));
        if (deck.isLooping())
        {
            double beatSec = 60.0 / deck.getBpm();
            deck.setLoop(deck.getPosition(), currentLoopBeats * beatSec, true);
        }
    };
    addAndMakeVisible(loopNextButton);
    loopNextButton.setTooltip(LanguageManager::trUtf8("Doble de beats para el loop", "Double the loop length in beats"));

    // P15: Performance row (beat jump cuantizado, loop roll, slip)
    jumpBackButton.setIcon(LucideIcons::IconType::ChevronLeft, 11.0f);
    jumpBackButton.setCornerRadius(3.0f);
    jumpBackButton.setCustomColours(juce::Colour::fromRGB(20, 23, 30),
                                    juce::Colour::fromRGB(142, 149, 165),
                                    juce::Colour::fromRGB(142, 149, 165),
                                    juce::Colour::fromRGB(38, 43, 56));
    jumpBackButton.onClick = [this]() { beatJump(-1); };
    jumpBackButton.setTooltip(LanguageManager::trUtf8("Beat jump atrás", "Beat jump back"));
    addAndMakeVisible(jumpBackButton);

    jumpSizeButton.setText(jumpSizeLabel(jumpSizeIdx));
    jumpSizeButton.setFontSize(9.0f);
    jumpSizeButton.setCornerRadius(3.0f);
    jumpSizeButton.setCustomColours(juce::Colour::fromRGB(20, 23, 30),
                                    juce::Colours::white,
                                    juce::Colour::fromRGB(142, 149, 165),
                                    juce::Colour::fromRGB(38, 43, 56));
    jumpSizeButton.onClick = [this]() {
        jumpSizeIdx = (jumpSizeIdx + 1) % 6;
        jumpSizeButton.setText(jumpSizeLabel(jumpSizeIdx));
    };
    jumpSizeButton.setTooltip(LanguageManager::trUtf8("Tamaño del beat jump", "Beat jump size"));
    addAndMakeVisible(jumpSizeButton);

    jumpFwdButton.setIcon(LucideIcons::IconType::ChevronRight, 11.0f);
    jumpFwdButton.setCornerRadius(3.0f);
    jumpFwdButton.setCustomColours(juce::Colour::fromRGB(20, 23, 30),
                                   juce::Colour::fromRGB(142, 149, 165),
                                   juce::Colour::fromRGB(142, 149, 165),
                                   juce::Colour::fromRGB(38, 43, 56));
    jumpFwdButton.onClick = [this]() { beatJump(1); };
    jumpFwdButton.setTooltip(LanguageManager::trUtf8("Beat jump adelante", "Beat jump forward"));
    addAndMakeVisible(jumpFwdButton);

    // F5: frase — SEC arma/suelta un loop sobre la sección detectada y JMP
    // salta al inicio de la sección siguiente.
    phraseLoopButton.setText("SEC");
    phraseLoopButton.setFontSize(9.0f);
    phraseLoopButton.setCornerRadius(3.0f);
    phraseLoopButton.setCustomColours(juce::Colour::fromRGB(20, 23, 30),
                                      juce::Colour::fromRGB(142, 149, 165),
                                      juce::Colour::fromRGB(142, 149, 165),
                                      juce::Colour::fromRGB(38, 43, 56));
    phraseLoopButton.onClick = [this]() {
        deck.phraseLoop();
        refreshPerformanceButtons();
    };
    phraseLoopButton.setTooltip(LanguageManager::trUtf8("Loop de la sección actual (pulsar de nuevo para soltar)",
                                                        "Loop current section (press again to release)"));
    addAndMakeVisible(phraseLoopButton);

    phraseJumpButton.setText("JMP");
    phraseJumpButton.setFontSize(9.0f);
    phraseJumpButton.setCornerRadius(3.0f);
    phraseJumpButton.setCustomColours(juce::Colour::fromRGB(20, 23, 30),
                                      juce::Colour::fromRGB(142, 149, 165),
                                      juce::Colour::fromRGB(142, 149, 165),
                                      juce::Colour::fromRGB(38, 43, 56));
    phraseJumpButton.onClick = [this]() { deck.phraseJump(1); };
    phraseJumpButton.setTooltip(LanguageManager::trUtf8("Saltar al inicio de la sección siguiente",
                                                        "Jump to the next section start"));
    addAndMakeVisible(phraseJumpButton);

    rollPadButton.setText("ROLL");
    rollPadButton.setFontSize(9.5f);
    rollPadButton.setCornerRadius(3.0f);
    rollPadButton.setCustomColours(juce::Colour::fromRGB(20, 23, 30),
                                   juce::Colour::fromRGB(142, 149, 165),
                                   juce::Colour::fromRGB(142, 149, 165),
                                   juce::Colour::fromRGB(38, 43, 56));
    rollPadButton.setTooltip(LanguageManager::trUtf8("Loop roll momentáneo (mantener)", "Momentary loop roll (hold)"));
    addAndMakeVisible(rollPadButton); // hold via buttonStateChanged

    rollSizeButton.setText(rollSizeLabel(rollSizeIdx));
    rollSizeButton.setFontSize(8.5f);
    rollSizeButton.setCornerRadius(3.0f);
    rollSizeButton.setCustomColours(juce::Colour::fromRGB(20, 23, 30),
                                    juce::Colours::white,
                                    juce::Colour::fromRGB(142, 149, 165),
                                    juce::Colour::fromRGB(38, 43, 56));
    rollSizeButton.onClick = [this]() {
        rollSizeIdx = (rollSizeIdx + 1) % 6;
        rollSizeButton.setText(rollSizeLabel(rollSizeIdx));
    };
    rollSizeButton.setTooltip(LanguageManager::trUtf8("Tamaño del loop roll", "Loop roll size"));
    addAndMakeVisible(rollSizeButton);

    slipToggleButton.setText("SLIP");
    slipToggleButton.setFontSize(9.5f);
    slipToggleButton.setCornerRadius(3.0f);
    slipToggleButton.setClickingTogglesState(true);
    slipToggleButton.setToggleState(deck.isSlipEnabled(), juce::dontSendNotification);
    slipToggleButton.onClick = [this]() {
        deck.setSlipEnabled(slipToggleButton.getToggleState());
        refreshPerformanceButtons();
    };
    slipToggleButton.setTooltip(LanguageManager::trUtf8("Slip mode: al soltar loop/scratch retoma donde iba", "Slip mode: resumes where it would be"));
    addAndMakeVisible(slipToggleButton);
    refreshPerformanceButtons();

    // P25: stems — master toggle + VOC/INST (2-stem) o VOC/DRM/BAS/OTH (4-stem).
    stemsMasterButton.setText("STEMS");
    stemsMasterButton.setFontSize(9.5f);
    stemsMasterButton.setCornerRadius(3.0f);
    stemsMasterButton.onClick = [this]() {
        deck.toggleStemsMaster();
        refreshStemButtons();
    };
    stemsMasterButton.setTooltip(LanguageManager::trUtf8(
        "Modo stems: reproduce la suma de stems (original muteado)",
        "Stems mode: plays the stem sum (original muted)"));
    addAndMakeVisible(stemsMasterButton);

    for (int i = 0; i < 4; ++i)
    {
        juce::String lbl;
        switch (i)
        {
            case 0: lbl = "VOC"; break;
            case 1: lbl = "DRM"; break;
            case 2: lbl = "BAS"; break;
            default: lbl = "OTH"; break;
        }
        stemButtons[(size_t)i].setText(lbl);
        stemButtons[(size_t)i].setFontSize(9.5f);
        stemButtons[(size_t)i].setCornerRadius(3.0f);
        const int idx = i; // captura estable
        stemButtons[(size_t)i].onClick = [this, idx]() {
            // F7: Shift+clic difiere el cambio al borde de la sección actual.
            if (juce::ModifierKeys::getCurrentModifiers().isShiftDown())
            {
                queueStemChangeAtBoundary(idx);
                return;
            }
            const float g = deck.getStemGain(idx);
            deck.setStemGain(idx, g > 0.5f ? 0.0f : 1.0f);
            refreshStemButtons();
        };
        addAndMakeVisible(stemButtons[(size_t)i]);
    }
    updateStemButtonTooltips();
    refreshStemButtons();

    LanguageManager::getInstance().addListener(this);
    startTimerHz(60);
}

DeckComponent::~DeckComponent()
{
    LanguageManager::getInstance().removeListener(this);
    stopTimer();
    pitchSlider.setLookAndFeel(nullptr);
}

void DeckComponent::setOndaMode(bool active)
{
    ondaMode = active;
    refreshJogWheelVisibility();
    resized();
}

void DeckComponent::refreshJogWheelVisibility()
{
    // P55: en modo ONDA el disco no se muestra; video y drag&drop siguen
    // ocultándolo igual que antes. Fuente única para todos los call sites.
    jogWheel.setVisible(!ondaMode && !isVideoMode && !isDragOver);
}

void DeckComponent::languageChanged()
{
    if (!isLoaded())
    {
        juce::String initialTitle = LanguageManager::trUtf8("Bandeja ", "Deck ") + juce::String(deckIndex + 1);
        juce::String initialArtist = LanguageManager::trUtf8("Sin pista cargada", "No track loaded");
        titleLabel.setText(initialTitle, juce::dontSendNotification);
        artistLabel.setText(initialArtist, juce::dontSendNotification);
        jogWheel.setTrackInfo(initialTitle, 0.0, accent);
    }
    // refreshTooltips() solo cambia tooltips de coincidencia exacta; los
    // compuestos hay que reconstruirlos.
    updateStemButtonTooltips();
    refreshKeyBadge(true);
    repaint();
}

bool DeckComponent::shouldBlockLoad(LoadOrigin origin) const
{
    // AutoMix siempre carga en la bandeja libre: exento.
    // Solo se bloquea si la bandeja de audio esta sonando ahora mismo (en pausa se carga).
    return origin == LoadOrigin::User
        && engine.isLoadLockEnabled()
        && deck.isPlaying();
}

void DeckComponent::showLoadLockWarning(std::function<void(DeckComponent&)> forcedLoad)
{
    auto message = LanguageManager::trUtf8("La bandeja ", "Deck ")
                 + juce::String(deckIndex + 1)
                 + LanguageManager::trUtf8(" está reproduciendo. ¿Cargar de todos modos?",
                                           " is playing. Load anyway?");

    // AlertWindow manual: el LookAndFeel asigna Return al boton primario, asi que solo
    // "Cancelar" declara atajos (Return y Escape). Enter jamas fuerza la carga.
    auto* alert = new juce::AlertWindow(LanguageManager::trUtf8("Protección de carga", "Load Lock"),
                                       message,
                                       juce::MessageBoxIconType::WarningIcon,
                                       this);
    alert->addButton(LanguageManager::trUtf8("Forzar carga", "Force load"), 1);
    alert->addButton(LanguageManager::trUtf8("Cancelar", "Cancel"), 0,
                     juce::KeyPress(juce::KeyPress::returnKey),
                     juce::KeyPress(juce::KeyPress::escapeKey));

    // El AlertWindow da foco al primer boton: sin foco de teclado, "Forzar carga" solo responde al raton.
    alert->getButton(0)->setWantsKeyboardFocus(false);

    alert->enterModalState(true,
                           juce::ModalCallbackFunction::create(
                               [safe = juce::Component::SafePointer<DeckComponent>(this), forcedLoad](int result) {
                                   if (safe != nullptr && result == 1)
                                       forcedLoad(*safe);
                               }),
                           true);
}

void DeckComponent::loadAudioFile(const juce::File& file, LoadOrigin origin)
{
    if (shouldBlockLoad(origin))
    {
        // P7: la carga forzada es una accion del usuario, asi que reproduce.
        showLoadLockWarning([file](DeckComponent& self) { self.loadAudioFileNow(file, LoadOrigin::User); });
        return;
    }

    loadAudioFileNow(file, origin);
}

bool DeckComponent::loadAudioFileNow(const juce::File& file, LoadOrigin origin)
{
    loadErrorVisible = false;
    lastPersistedBpm = -1.0;
    if (deck.loadFile(file))
    {
        engine.releaseSyncLock();
        isVideoMode = false;
        isVideoPlaying = false;
        videoAudioThroughMixer = false;
        isExtractingAudio = false;
        extractionProgress = 0.0f;
        loadedVideoId.clear();
        videoPositionSeconds = 0.0;
        videoDurationSeconds = 0.0;
        videoResyncTick = 0;
        overviewWaveform.setVideoMode(false);
        overviewWaveform.setVideoProgress(0.0, 0.0);
        if (!hybridAudioSwapInProgress)
        {
            ++videoLoadGeneration;
            hybridHandoffPending = false;
            videoStateQueryPending = false;
            if (videoPlayer != nullptr)
            {
                videoPlayer->stop();
                videoPlayer->setVisible(false);
            }
            deck.setExternalAudioActive(false);
        }
        refreshJogWheelVisibility();

        // L3: loadFile() vació la cola de F7; el estado visual de «programado»
        // vive en este componente y hay que reiniciarlo con la pista nueva.
        resetStemQueueState();

        // Garantizar que CoreAudio este activo para el streaming del deck
        engine.ensureAudioDeviceRunning();

        // P16: si esta pista tiene grid corregido y persistido, se aplica
        // sincrónicamente (el publish del análisis lo respeta vía override).
        // Va antes de los labels para que el BPM mostrado sea el corregido.
        deck.setReplayGainDb(0.0);
        CachedTrackMetadata meta;
        if (LibraryCacheManager::getInstance().getTrack(file, meta))
        {
            if (meta.gridBpm > 0.0)
            {
                deck.setGridBpm(meta.gridBpm);
                deck.setFirstBeatOffset(meta.gridFirstBeatOffset);
            }
            deck.setReplayGainDb(meta.replayGainDb);
        }

        auto cleanTitle = deck.getTrackTitle().replaceCharacter('_', ' ');
        auto trackArtist = deck.getTrackArtist();
        // ponytail: sin metadata, partir "Artista - Título" del filename antes que "Artista Local"
        juce::String splitArtist, splitTitle;
        if ((trackArtist.isEmpty() || trackArtist == "Artista Local" || trackArtist == "Local Artist")
            && splitArtistTitle(cleanTitle, splitArtist, splitTitle))
        {
            trackArtist = splitArtist;
            cleanTitle = splitTitle;
        }
        titleLabel.setText(cleanTitle, juce::dontSendNotification);
        artistLabel.setText(trackArtist, juce::dontSendNotification);
        double bpm = deck.getBpm();
        bpmLabel.setText(formatBpm(bpm), juce::dontSendNotification);
        pitchBpmLabel.setText(formatBpm(bpm), juce::dontSendNotification);
        refreshKeyBadge(true);
        pitchSlider.setValue(0.0);
        overviewWaveform.updateWaveform();

        coverArtImage = CoverArtGenerator::getCoverForTrack(cleanTitle, 256);
        jogWheelBpmShown = -1.0; // P5: el BPM real llega del worker de análisis
        jogWheel.setTrackInfo(cleanTitle, bpm, accent);
        refreshHotCueButtons();

        repaint();

        if (onFileLoaded)
            onFileLoaded(file, bpm);

        // P7: autoplay al cargar solo para cargas del usuario y fuera del modo video
        // de YouTube (ese modo usa YouTubeService::isVideoAutoplayEnabled()).
        // AutoMix carga con LoadOrigin::Automix: su precarga se queda en pausa.
        if (origin == LoadOrigin::User && !hybridAudioSwapInProgress && engine.isAutoplayOnLoadEnabled())
            deck.play();
        return true;
    }

    loadErrorVisible = true;
    extractionStatus = LanguageManager::trUtf8("No se pudo cargar la pista", "Could not load track");
    repaint();
    return false;
}

bool DeckComponent::isInterestedInFileDrag(const juce::StringArray& files)
{
    for (const auto& f : files)
    {
        juce::File file(f);
        auto ext = file.getFileExtension().toLowerCase();
        if (ext == ".wav" || ext == ".mp3" || ext == ".flac" || ext == ".aiff" ||
            ext == ".aif" || ext == ".m4a" || ext == ".ogg" || ext == ".aac")
            return true;
    }
    return false;
}

void DeckComponent::fileDragEnter(const juce::StringArray&, int, int)
{
    isDragOver = true;
    if (!isVideoMode)
        refreshJogWheelVisibility();
    repaint();
}

void DeckComponent::fileDragExit(const juce::StringArray&)
{
    isDragOver = false;
    if (!isVideoMode)
        refreshJogWheelVisibility();
    repaint();
}

void DeckComponent::filesDropped(const juce::StringArray& files, int /*x*/, int /*y*/)
{
    isDragOver = false;
    if (!isVideoMode)
        refreshJogWheelVisibility();
    for (const auto& f : files)
    {
        juce::File file(f);
        if (file.existsAsFile())
        {
            loadAudioFile(file);
            break;
        }
    }
    repaint();
}

bool DeckComponent::isInterestedInDragSource(const SourceDetails& dragSourceDetails)
{
    return dragSourceDetails.description.toString().isNotEmpty();
}

void DeckComponent::itemDragEnter(const SourceDetails&)
{
    isDragOver = true;
    if (!isVideoMode)
        refreshJogWheelVisibility();
    repaint();
}

void DeckComponent::itemDragExit(const SourceDetails&)
{
    isDragOver = false;
    if (!isVideoMode)
        refreshJogWheelVisibility();
    repaint();
}

void DeckComponent::itemDropped(const SourceDetails& dragSourceDetails)
{
    isDragOver = false;
    if (!isVideoMode)
        refreshJogWheelVisibility();
    juce::String desc = dragSourceDetails.description.toString();
    if (desc.startsWith("yt:"))
    {
        auto parts = juce::StringArray::fromTokens(desc.substring(3), "\t", "");
        YouTubeSearchResult res;
        res.id = parts.size() > 0 ? parts[0] : "";
        res.title = parts.size() > 1 && parts[1].isNotEmpty() ? parts[1] : ("YouTube (" + res.id + ")");
        res.artist = parts.size() > 2 && parts[2].isNotEmpty() ? parts[2] : "YouTube";
        res.thumbnailUrl = parts.size() > 3 ? parts[3] : "";
        res.durationSeconds = parts.size() > 4 ? parts[4].getIntValue() : 180;
        res.durationText = parts.size() > 5 ? parts[5] : "3:00";

        loadYouTubeVideo(res);
        repaint();
        return;
    }
    juce::File file(desc.upToFirstOccurrenceOf("\n", false, false).trim());
    if (file.existsAsFile())
    {
        loadAudioFile(file);
    }
    repaint();
}

void DeckComponent::loadYouTubeVideo(const YouTubeSearchResult& result, LoadOrigin origin)
{
    if (shouldBlockLoad(origin))
    {
        showLoadLockWarning([result](DeckComponent& self) { self.loadYouTubeVideoNow(result, LoadOrigin::User); });
        return;
    }

    loadYouTubeVideoNow(result, origin);
}

void DeckComponent::prefetchYouTubeAudio(const YouTubeSearchResult& result)
{
    // P79: el caché es global por videoId; un solo deck precarga para ambos.
    // Sin UI bloqueante, sin tocar el deck y sin cambiar estado visible.
    auto& downloader = YouTubeAudioDownloader::getInstance();
    if (result.id.isEmpty()
        || downloader.getCachedAudioFile(result.id).existsAsFile()
        || downloader.isDownloading(result.id))
        return;

    downloader.downloadAudioAsync(
        result.id, result.title, result.artist,
        [](float, const juce::String&) {},
        [](const juce::File&, bool, const juce::String&) {},
        true); // P80: prefetch automático → solo caché
}

void DeckComponent::loadYouTubeVideoNow(const YouTubeSearchResult& result, LoadOrigin origin)
{
    loadErrorVisible = false;
    const bool autoplay = YouTubeService::isVideoAutoplayEnabled();
    const bool audioMode = YouTubeService::isAudioPlaybackMode();
    const int generation = ++videoLoadGeneration;
    hybridHandoffPending = false;
    videoStateQueryPending = false;
    deck.pause();
    deck.setExternalAudioActive(!audioMode);

    if (!audioMode)
    {
        // P79: modo HÍBRIDO — WKWebView es solo la imagen; el audio sale por
        // DeckPlayer/mixer para que cue, PFL, crossfader y la controladora
        // manden. Sin audio en caché hay stopgap: el video suena por sistema
        // mientras se descarga el archivo que alimentará el deck.
        isVideoMode = true;
        videoAudioThroughMixer = false; // se activa en cuanto el audio esté en el deck
        isVideoPlaying = autoplay;
        isExtractingAudio = false;
        extractionProgress = 0.0f;
        loadedVideoId = result.id;
        videoPositionSeconds = 0.0;
        videoDurationSeconds = result.durationSeconds > 0 ? (double)result.durationSeconds : 0.0;
        videoFramePositionSeconds = 0.0;
        videoResyncTick = 0;
        overviewWaveform.setVideoMode(true);
        overviewWaveform.setVideoProgress(0.0, videoDurationSeconds);
        // NO deck.stop(): el deck pasa a ser el motor de audio del video.

        if (videoPlayer == nullptr)
        {
            videoPlayer = std::make_unique<YouTubeVideoComponent>(deckIndex);
            addAndMakeVisible(*videoPlayer);
        }

        videoPlayer->loadVideo(result.id, result.title, autoplay);
        videoPlayer->setVisible(true);
        refreshJogWheelVisibility();

        auto displayTitle = result.title.isNotEmpty() ? result.title : ("YouTube Video (" + result.id + ")");
        auto displayArtist = result.artist.isNotEmpty() ? result.artist : "YouTube DJ";
        juce::String splitArtist, splitTitle;
        if (splitArtistTitle(displayTitle, splitArtist, splitTitle)
            && (displayArtist == "YouTube DJ" || displayArtist == "YouTube" || displayArtist == "YouTube Creator"
                || displayArtist.isEmpty() || !splitArtist.equalsIgnoreCase(displayArtist)))
        {
            displayArtist = splitArtist;
            displayTitle = splitTitle;
        }

        videoDisplayTitle = displayTitle;
        videoDisplayArtist = displayArtist;
        videoDurationText = result.durationText;

        titleLabel.setText(displayTitle, juce::dontSendNotification);
        artistLabel.setText(displayArtist, juce::dontSendNotification);
        bpmLabel.setText(formatBpm(128.0), juce::dontSendNotification);
        pitchBpmLabel.setText(formatBpm(128.0), juce::dontSendNotification);
        timeRemainingLabel.setText(result.durationText.isNotEmpty() ? result.durationText : "--:--", juce::dontSendNotification);
        keyBadge.setText("YT", juce::dontSendNotification);

        if (displayTitle.startsWith("YouTube Video ("))
            resolveVideoMetadataAsync(result.id);

        refreshHotCueButtons();
        resized();
        repaint();

        auto cachedFile = YouTubeAudioDownloader::getInstance().getCachedAudioFile(result.id);
        if (cachedFile.existsAsFile())
        {
            loadHybridAudio(cachedFile, origin);
            return;
        }

        // Stopgap: audio por sistema hasta que el archivo esté listo para el deck.
        // Pausa (no stop) para que no suene la pista anterior junto al video.
        deck.pause();
        videoPlayer->setVolume(1.0f);
        isExtractingAudio = true;
        extractionProgress = 0.05f;
        extractionStatus = LanguageManager::trUtf8("Descargando audio de YouTube...", "Downloading YouTube audio...");

        YouTubeAudioDownloader::getInstance().downloadAudioAsync(
            result.id,
            displayTitle,
            displayArtist,
            [safe = juce::Component::SafePointer<DeckComponent>(this), generation](float progress, const juce::String& status) {
                if (safe == nullptr || safe->videoLoadGeneration != generation || !safe->isVideoMode)
                    return;
                safe->extractionProgress = progress;
                safe->extractionStatus = status;
                safe->repaint();
            },
            [safe = juce::Component::SafePointer<DeckComponent>(this), generation, origin]
            (const juce::File& file, bool success, const juce::String& error) {
                if (safe == nullptr || safe->videoLoadGeneration != generation || !safe->isVideoMode)
                    return;
                safe->isExtractingAudio = false;

                if (success && file.existsAsFile())
                {
                    safe->loadHybridAudio(file, origin);
                }
                else
                {
                    // Falló la extracción: el video sigue siendo la única fuente.
                    safe->cancelHybridAudioHandoff();
                    safe->loadErrorVisible = true;
                    safe->extractionStatus = error.isNotEmpty()
                        ? error
                        : LanguageManager::trUtf8("Fallo al descargar audio", "Download failed");
                }
                safe->repaint();
            }
        ,
        true); // P80: descarga automática (stopgap/audio para cue) → solo caché
        return;
    }

    // Modo Audio nativo: Jog Wheel, CoreAudio y extracción
    loadedVideoId = result.id;
    isVideoMode = false;
    isVideoPlaying = false;
    videoAudioThroughMixer = false;
    videoResyncTick = 0;
    if (videoPlayer != nullptr)
    {
        videoPlayer->stop();
        videoPlayer->setVisible(false);
    }
    refreshJogWheelVisibility();

    auto displayTitle = result.title.isNotEmpty() ? result.title : ("YouTube Video (" + result.id + ")");
    auto displayArtist = result.artist.isNotEmpty() ? result.artist : "YouTube DJ";
    juce::String splitArtist, splitTitle;
    if (splitArtistTitle(displayTitle, splitArtist, splitTitle)
        && (displayArtist == "YouTube DJ" || displayArtist == "YouTube" || displayArtist == "YouTube Creator"
            || displayArtist.isEmpty() || !splitArtist.equalsIgnoreCase(displayArtist)))
    {
        displayArtist = splitArtist;
        displayTitle = splitTitle;
    }

    // P26: título/artist solo cuando la carga se confirma (caché o descarga OK)
    timeRemainingLabel.setText(result.durationText.isNotEmpty() ? result.durationText : "--:--", juce::dontSendNotification);
    auto cachedFile = YouTubeAudioDownloader::getInstance().getCachedAudioFile(result.id);
    if (cachedFile.existsAsFile())
    {
        isExtractingAudio = false;
        extractionProgress = 0.0f;
        loadAudioFileNow(cachedFile, origin);

        // Keep clean YouTube title & artist
        titleLabel.setText(displayTitle, juce::dontSendNotification);
        artistLabel.setText(displayArtist, juce::dontSendNotification);
        jogWheel.setTrackInfo(displayTitle, deck.getBpm(), accent);

        // Asynchronously load thumbnail if not yet in memory
        auto thumb = ThumbnailCache::getInstance().getThumbnail(result.id, result.thumbnailUrl,
            [safe = juce::Component::SafePointer<DeckComponent>(this), vid = result.id](const juce::String& readyId) {
                if (safe == nullptr || safe->loadedVideoId != vid) return;
                auto img = ThumbnailCache::getInstance().getThumbnail(readyId, "");
                if (img.isValid())
                {
                    safe->coverArtImage = img;
                    safe->jogWheel.setCustomCoverArt(img);
                    safe->repaint();
                }
            });
        if (thumb.isValid())
        {
            coverArtImage = thumb;
            jogWheel.setCustomCoverArt(thumb);
        }

        if (autoplay)
            deck.play();

        resized();
        repaint();
        return;
    }

    // 2. Audio needs extraction: stop previous sound and show progress banner on deck
    deck.stop();
    isExtractingAudio = true;
    extractionProgress = 0.05f;
    extractionStatus = LanguageManager::trUtf8("Descargando audio de YouTube...", "Downloading YouTube audio...");
    overviewWaveform.setVideoMode(false);
    overviewWaveform.setVideoProgress(0.0, 0.0);
    jogWheel.setTrackInfo(displayTitle, 0.0, accent);

    // Prefetch thumbnail so it's ready when extraction finishes
    auto thumb = ThumbnailCache::getInstance().getThumbnail(result.id, result.thumbnailUrl,
        [safe = juce::Component::SafePointer<DeckComponent>(this), vid = result.id](const juce::String& readyId) {
            if (safe == nullptr || safe->loadedVideoId != vid) return;
            auto img = ThumbnailCache::getInstance().getThumbnail(readyId, "");
            if (img.isValid())
            {
                safe->coverArtImage = img;
                safe->jogWheel.setCustomCoverArt(img);
                safe->repaint();
            }
        });
    if (thumb.isValid())
    {
        coverArtImage = thumb;
        jogWheel.setCustomCoverArt(thumb);
    }

    if (displayTitle.startsWith("YouTube Video ("))
        resolveVideoMetadataAsync(result.id);

    resized();
    repaint();

    YouTubeAudioDownloader::getInstance().downloadAudioAsync(
        result.id,
        displayTitle,
        displayArtist,
        [safe = juce::Component::SafePointer<DeckComponent>(this), vid = result.id](float progress, const juce::String& status) {
            if (safe == nullptr || safe->loadedVideoId != vid) return;
            safe->extractionProgress = progress;
            safe->extractionStatus = status;
            safe->repaint();
        },
        [safe = juce::Component::SafePointer<DeckComponent>(this), vid = result.id, displayTitle, displayArtist, autoplay, origin](const juce::File& file, bool success, const juce::String& error) {
            if (safe == nullptr || safe->loadedVideoId != vid) return;
            safe->isExtractingAudio = false;

            if (success && file.existsAsFile())
            {
                safe->loadAudioFileNow(file, origin);
                safe->titleLabel.setText(displayTitle, juce::dontSendNotification);
                safe->artistLabel.setText(displayArtist, juce::dontSendNotification);
                safe->jogWheel.setTrackInfo(displayTitle, safe->deck.getBpm(), safe->accent);

                auto img = ThumbnailCache::getInstance().getThumbnail(vid, "");
                if (img.isValid())
                {
                    safe->coverArtImage = img;
                    safe->jogWheel.setCustomCoverArt(img);
                }

                if (autoplay)
                    safe->deck.play();
            }
            else
            {
                safe->loadErrorVisible = true;
                safe->titleLabel.setText("--", juce::dontSendNotification);
                safe->artistLabel.setText("--", juce::dontSendNotification);
                safe->jogWheel.setTrackInfo("--", 0.0, safe->accent);
                safe->extractionStatus = error.isNotEmpty() ? error : LanguageManager::trUtf8("Fallo al descargar audio", "Download failed");
            }
            safe->repaint();
        },
        true); // P80: descarga automática (audio para cue) → solo caché
}


void DeckComponent::restoreHybridVideoUi(const juce::String& videoId,
                                         const juce::String& title,
                                         const juce::String& artist,
                                         double durationSeconds,
                                         const juce::String& durationText)
{
    // loadAudioFileNow() apagó la imagen y repuso los labels de audio: volver
    // al estado de video sin tocar el deck (que ya tiene el audio cargado).
    isVideoMode = true;
    loadedVideoId = videoId;
    videoDurationSeconds = durationSeconds;
    overviewWaveform.setVideoMode(true);
    overviewWaveform.setVideoProgress(videoPositionSeconds, videoDurationSeconds);
    titleLabel.setText(title, juce::dontSendNotification);
    artistLabel.setText(artist, juce::dontSendNotification);
    bpmLabel.setText(formatBpm(128.0), juce::dontSendNotification);
    pitchBpmLabel.setText(formatBpm(128.0), juce::dontSendNotification);
    timeRemainingLabel.setText(durationText.isNotEmpty() ? durationText : "--:--", juce::dontSendNotification);
    keyBadge.setText("YT", juce::dontSendNotification);
    const auto ytGrey = juce::Colour::fromRGB(142, 149, 165);
    keyBadge.setColour(juce::Label::textColourId, ytGrey);
    keyBadge.setColour(juce::Label::backgroundColourId, ytGrey.withAlpha(0.12f));
    keyBadge.setColour(juce::Label::outlineColourId, ytGrey.withAlpha(0.25f));
    if (videoPlayer != nullptr)
        videoPlayer->setVisible(true);
    refreshJogWheelVisibility();
    refreshHotCueButtons();
    resized();
    repaint();
}

void DeckComponent::loadHybridAudio(const juce::File& file, LoadOrigin origin)
{
    if (!isVideoMode || videoPlayer == nullptr)
        return;

    const juce::String videoId = loadedVideoId;
    const bool resumePlaying = isVideoPlaying;
    const double resumeAt = videoPositionSeconds;

    hybridAudioSwapInProgress = true;
    const bool loaded = loadAudioFileNow(file, origin);
    hybridAudioSwapInProgress = false;
    restoreHybridVideoUi(videoId, videoDisplayTitle, videoDisplayArtist, videoDurationSeconds, videoDurationText);
    videoPositionSeconds = resumeAt;

    deck.pause();
    if (!loaded)
    {
        cancelHybridAudioHandoff();
        loadErrorVisible = true;
        return;
    }

    // El archivo queda cargado en pausa y mudo: solo toma el sonido cuando el
    // iframe confirma que ya no emite audio.
    deck.setExternalAudioActive(true);
    videoAudioThroughMixer = false;
    hybridHandoffShouldPlay = resumePlaying;
    hybridHandoffPending = true;
    hybridHandoffStartedMs = juce::Time::getMillisecondCounter();
    videoStateQueryMs = 0;
    videoPlayer->setVolume(0.0f);
    engine.ensureAudioDeviceRunning();
}

void DeckComponent::cancelHybridAudioHandoff()
{
    hybridHandoffPending = false;
    videoAudioThroughMixer = false;
    deck.pause();
    deck.setExternalAudioActive(true);
    if (videoPlayer != nullptr)
        videoPlayer->setVolume(1.0f);
}

void DeckComponent::updateVideoPlaybackState()
{
    if (!isVideoMode || videoPlayer == nullptr)
        return;

    const auto now = juce::Time::getMillisecondCounter();
    if (videoStateQueryPending)
    {
        // WebView sin respuesta (navegación, API aún cargando): no dejar el
        // estado colgado ni el deck mudo para siempre.
        if (now - videoStateQueryMs > 2000u)
        {
            videoStateQueryPending = false;
            if (hybridHandoffPending)
                cancelHybridAudioHandoff();
        }
        return;
    }
    if (now - videoStateQueryMs < (hybridHandoffPending ? 100u : 500u))
        return;
    videoStateQueryMs = now;
    videoStateQueryPending = true;

    videoPlayer->requestPlaybackState(hybridHandoffPending || videoAudioThroughMixer,
        [safe = juce::Component::SafePointer<DeckComponent>(this), generation = videoLoadGeneration]
        (const juce::var& state) {
            if (safe == nullptr || safe->videoLoadGeneration != generation)
                return;
            safe->videoStateQueryPending = false;

            if (!state.isObject())
            {
                // Sin telemetría (API del iframe aún cargando): seguir esperando
                // al tope antes de devolver el audio al video.
                if (safe->hybridHandoffPending
                    && juce::Time::getMillisecondCounter() - safe->hybridHandoffStartedMs > 3000u)
                    safe->cancelHybridAudioHandoff();
                return;
            }
            if (state["videoId"].toString() != safe->loadedVideoId)
                return;

            const double position = (double) state["position"];
            const bool muted = (bool) state["muted"];

            if (safe->hybridHandoffPending)
            {
                if (muted)
                {
                    safe->hybridHandoffPending = false;
                    safe->videoAudioThroughMixer = true;
                    safe->deck.setExternalAudioActive(false);
                    safe->deck.setPosition(position, false);
                    safe->videoPositionSeconds = position;
                    safe->isVideoPlaying = safe->hybridHandoffShouldPlay;
                    if (safe->hybridHandoffShouldPlay)
                    {
                        safe->engine.ensureAudioDeviceRunning();
                        safe->deck.play();
                        safe->videoPlayer->play();
                    }
                    else
                    {
                        safe->deck.pause();
                        safe->videoPlayer->pause();
                    }
                    safe->overviewWaveform.setVideoProgress(position, safe->videoDurationSeconds);
                }
                else if (juce::Time::getMillisecondCounter() - safe->hybridHandoffStartedMs > 3000u)
                {
                    safe->cancelHybridAudioHandoff();
                    safe->loadErrorVisible = true;
                    safe->extractionStatus = LanguageManager::trUtf8("No se pudo sincronizar el audio del video",
                                                                     "Could not sync video audio");
                }
                return;
            }

            if (safe->videoAudioThroughMixer)
            {
                safe->videoFramePositionSeconds = position;
                if (!muted && safe->videoPlayer != nullptr)
                    safe->videoPlayer->setVolume(0.0f);
                return;
            }

            safe->videoPositionSeconds = position;
            safe->isVideoPlaying = (int) state["state"] == 1;
            safe->overviewWaveform.setVideoProgress(position, safe->videoDurationSeconds);
        });
}

juce::String DeckComponent::sanitizeTrackString(const juce::String& text)
{
    auto s = text.trim();

    // 1. Prefijos comunes de convertidores y descargadores web
    static const char* webPrefixes[] = {
        "y2mate.is - ", "y2mate.com - ", "y2mate - ",
        "yt1s.com - ", "yt1s - ",
        "snaptube - ", "snaptube.com - ",
        "ytmp3 - ", "ytmp3.cc - ",
        "convert2mp3 - ",
        "[MP3] ", "(MP3) ", "MP3 - ",
        nullptr
    };
    for (int i = 0; webPrefixes[i] != nullptr; ++i)
    {
        if (s.startsWithIgnoreCase(webPrefixes[i]))
        {
            s = s.substring((int)strlen(webPrefixes[i])).trimStart();
            i = -1; // re-check in case multiple prefixes exist
        }
    }

    // 2. Coletillas y sufijos de calidad / ripeo
    static const char* suffixes[] = {
        " (Official Video)", " (Official Music Video)", " [Official Video]",
        " (Official Audio)", " (Lyric Video)", " (Lyrics)", " [Lyrics]", " (Visualizer)",
        " (Official HD Video)", " (Official Video HD)", " (HD)", " [Official Audio]",
        " (Official Lyric Video)", " (Remastered)", " (Remaster)",
        " (Live)", " (Official Live Video)",
        " [320kbps]", " (320kbps)", " [320 kbps]", " (320 kbps)",
        " [128kbps]", " (128kbps)", " [256kbps]",
        " [HQ]", " (HQ)", " [FLAC]", " (FLAC)",
        " (Audio Oficial)", " [Audio Oficial]", " (Video Oficial)", " [Video Oficial]",
        " (Videoclip Oficial)", " [Videoclip Oficial]",
        nullptr
    };
    for (int i = 0; suffixes[i] != nullptr; ++i)
    {
        auto suf = juce::String::fromUTF8(suffixes[i]);
        if (s.endsWithIgnoreCase(suf))
        {
            s = s.dropLastCharacters(suf.length()).trimEnd();
            i = -1; // re-check
        }
    }

    // 3. Quitar IDs de YouTube de 11 caracteres al final: [dQw4w9WgXcQ] o (dQw4w9WgXcQ)
    if (s.endsWith("]") || s.endsWith(")"))
    {
        auto openBracket = s.lastIndexOfChar('[');
        if (openBracket < 0) openBracket = s.lastIndexOfChar('(');
        if (openBracket >= 0)
        {
            auto inner = s.substring(openBracket + 1, s.length() - 1).trim();
            if (inner.length() == 11)
            {
                bool isYtId = true;
                for (int c = 0; c < inner.length(); ++c)
                {
                    auto ch = inner[c];
                    if (!juce::CharacterFunctions::isLetterOrDigit(ch) && ch != '_' && ch != '-')
                    {
                        isYtId = false;
                        break;
                    }
                }
                if (isYtId)
                {
                    s = s.substring(0, openBracket).trimEnd();
                }
            }
        }
    }

    return s.trim();
}

juce::String DeckComponent::stripTrackNumberPrefix(const juce::String& filename)
{
    auto s = sanitizeTrackString(filename).trimStart();
    int i = 0;
    while (i < s.length() && juce::CharacterFunctions::isDigit(s[i]))
        ++i;

    if (i > 0 && i < s.length())
    {
        auto rest = s.substring(i).trimStart();
        if (rest.startsWith("- ") || rest.startsWith(juce::String::fromUTF8("– ")) || rest.startsWith(juce::String::fromUTF8("— ")))
            return sanitizeTrackString(rest.substring(2).trimStart());
        if (rest.startsWith(". ") || rest.startsWith("._"))
            return sanitizeTrackString(rest.substring(2).trimStart());
        if (rest.startsWith(".") || rest.startsWith("-"))
            return sanitizeTrackString(rest.substring(1).trimStart());
        if (s[i] == ' ')
            return sanitizeTrackString(rest);
    }
    return s;
}

bool DeckComponent::splitArtistTitle(const juce::String& in, juce::String& outArtist, juce::String& outTitle)
{
    auto t = sanitizeTrackString(stripTrackNumberPrefix(in));

    // Separadores artista-título: guion, en-dash (–, típico de YouTube) y em-dash (—)
    int sep = t.indexOf(" - ");
    int sepLen = 3;
    if (sep < 0)
    {
        sep = t.indexOf(juce::String::fromUTF8(" – "));
        sepLen = 3;
    }
    if (sep < 0)
    {
        sep = t.indexOf(juce::String::fromUTF8(" — "));
        sepLen = 3;
    }
    if (sep <= 0)
        return false;

    outArtist = sanitizeTrackString(t.substring(0, sep));
    // Cola "| ..." en vivo: "Song | Live in X" -> "Song"
    outTitle = t.substring(sep + sepLen).trim();
    int pipe = outTitle.indexOf(" | ");
    if (pipe > 0 && outTitle.substring(pipe).toLowerCase().contains("live"))
        outTitle = outTitle.substring(0, pipe).trim();

    outTitle = sanitizeTrackString(outTitle);
    return outArtist.isNotEmpty() && outTitle.isNotEmpty();
}

void DeckComponent::resolveVideoMetadataAsync(const juce::String& videoId)
{
    if (videoId.isEmpty())
        return;

    juce::String idCopy = videoId;
    std::thread([this, idCopy]() {
        auto details = YouTubeService::getVideoDetails(idCopy);
        juce::MessageManager::callAsync([this, idCopy, details]() {
            if (!isVideoMode || loadedVideoId != idCopy)
                return; // el usuario ya cargó otra cosa

            auto title = details.title;
            auto artist = details.artist;
            juce::String splitArtist, splitTitle;
            if (splitArtistTitle(title, splitArtist, splitTitle)
                && (artist.isEmpty() || artist == "YouTube" || artist == "YouTube DJ" || artist == "YouTube Creator"
                    || !splitArtist.equalsIgnoreCase(artist)))
            {
                artist = splitArtist;
                title = splitTitle;
            }
            if (title.isNotEmpty() && !title.startsWith("YouTube Video ("))
                titleLabel.setText(title, juce::dontSendNotification);
            if (artist.isNotEmpty())
                artistLabel.setText(artist, juce::dontSendNotification);

            // Actualizar duración real del video y sincronizar la barra de progreso
            if (details.durationSeconds > 0)
            {
                videoDurationSeconds = (double)details.durationSeconds;
                overviewWaveform.setVideoProgress(videoPositionSeconds, videoDurationSeconds);
            }
            repaint();
        });
    }).detach();
}

void DeckComponent::setVideoVolume(float effectiveVolume)
{
    if (isVideoMode && videoPlayer != nullptr && !videoAudioThroughMixer && !hybridHandoffPending)
    {
        // P79: con audio en el deck el WebView ya está mudo; el fader/crossfader
        // gobiernan la ganancia del mixer, no el volumen del iframe.
        videoPlayer->setVolume(effectiveVolume);
    }
}

void DeckComponent::playVideo()
{
    if (isVideoMode && videoPlayer != nullptr)
    {
        if (videoAudioThroughMixer)
        {
            // P79: el deck manda y la imagen lo sigue (nunca video sin audio).
            engine.ensureAudioDeviceRunning();
            deck.play();
        }
        videoPlayer->play();
        isVideoPlaying = true;
        if (hybridHandoffPending)
            hybridHandoffShouldPlay = true;
    }
}

void DeckComponent::pauseVideo()
{
    if (isVideoMode && videoPlayer != nullptr)
    {
        // P79: nunca dejar el deck sonando sin imagen cuando el audio va por él.
        if (videoAudioThroughMixer)
            deck.pause();
        videoPlayer->pause();
        isVideoPlaying = false;
        if (hybridHandoffPending)
            hybridHandoffShouldPlay = false;
    }
}

void DeckComponent::togglePlayPause()
{
    if (isVideoMode && videoPlayer != nullptr)
    {
        if (videoAudioThroughMixer)
        {
            // playVideo()/pauseVideo() mueven deck e imagen a la vez.
            if (isVideoPlaying)
                pauseVideo();
            else
                playVideo();
        }
        else
        {
            // Stopgap: audio por sistema, el deck no debe sonar.
            if (deck.isPlaying())
                deck.pause();

            if (isVideoPlaying)
                pauseVideo();
            else
                playVideo();
        }
    }
    else
    {
        if (deck.isPlaying())
        {
            deck.pause();
        }
        else
        {
            engine.ensureAudioDeviceRunning();
            deck.play();
        }
    }
}

void DeckComponent::triggerCue()
{
    if (isVideoMode && videoPlayer != nullptr)
    {
        if (deck.isPlaying())
            deck.pause();

        videoPlayer->pause();
        isVideoPlaying = false;
        // P79: seekVideo() también lleva el audio del deck al inicio en modo híbrido.
        seekVideo(0.0);
    }
    else
    {
        engine.ensureAudioDeviceRunning();
        deck.triggerCue();
    }
}

juce::String DeckComponent::jumpSizeLabel(int idx) const
{
    switch (idx)
    {
        case 0:  return juce::String::fromUTF8("½");
        case 1:  return "1";
        case 2:  return "2";
        case 3:  return "4";
        case 4:  return "8";
        default: return "16";
    }
}

juce::String DeckComponent::rollSizeLabel(int idx) const
{
    switch (idx)
    {
        case 0:  return "1/16";
        case 1:  return "1/8";
        case 2:  return "1/4";
        case 3:  return "1/2";
        case 4:  return "1";
        default: return "2";
    }
}

void DeckComponent::beatJump(int direction)
{
    if (isVideoMode || !deck.isLoaded())
        return;
    engine.ensureAudioDeviceRunning();
    deck.jumpBeats(direction * jumpSizes[static_cast<size_t>(jumpSizeIdx)]);
}

void DeckComponent::startRoll()
{
    if (isVideoMode || !deck.isLoaded() || rollHeld)
        return;
    engine.ensureAudioDeviceRunning();
    rollHeld = true;
    deck.startLoopRoll(rollSizes[static_cast<size_t>(rollSizeIdx)]);
}

void DeckComponent::releaseRoll()
{
    if (!rollHeld)
        return;
    rollHeld = false;
    deck.releaseLoopRoll();
}

void DeckComponent::toggleSlip()
{
    deck.setSlipEnabled(!deck.isSlipEnabled());
    slipToggleButton.setToggleState(deck.isSlipEnabled(), juce::dontSendNotification);
    refreshPerformanceButtons();
}

void DeckComponent::buttonStateChanged(juce::Button* b)
{
    if (b == &rollPadButton)
    {
        if (b->isDown())
            startRoll();
        else
            releaseRoll();
    }
}

void DeckComponent::refreshPerformanceButtons()
{
    const int rollState = deck.isLooping() ? 1 : 0;
    if (rollState != rollPadShown)
    {
        rollPadShown = rollState;
        if (rollState)
            rollPadButton.setCustomColours(juce::Colour::fromRGB(37, 99, 235),
                                           juce::Colours::white,
                                           juce::Colours::white,
                                           juce::Colour::fromRGB(59, 130, 246));
        else
            rollPadButton.setCustomColours(juce::Colour::fromRGB(20, 23, 30),
                                           juce::Colour::fromRGB(142, 149, 165),
                                           juce::Colour::fromRGB(142, 149, 165),
                                           juce::Colour::fromRGB(38, 43, 56));
    }

    // F5: SEC se ilumina solo cuando el loop activo es el de la sección actual.
    const auto* section = deck.getCurrentSection();
    const int phraseState = (section != nullptr && deck.isLooping()
                             && std::abs(deck.getLoopStart() - section->startSec) < 0.01) ? 1 : 0;
    if (phraseState != phraseLoopShown)
    {
        phraseLoopShown = phraseState;
        if (phraseState)
            phraseLoopButton.setCustomColours(juce::Colour::fromRGB(37, 99, 235),
                                              juce::Colours::white,
                                              juce::Colours::white,
                                              juce::Colour::fromRGB(59, 130, 246));
        else
            phraseLoopButton.setCustomColours(juce::Colour::fromRGB(20, 23, 30),
                                              juce::Colour::fromRGB(142, 149, 165),
                                              juce::Colour::fromRGB(142, 149, 165),
                                              juce::Colour::fromRGB(38, 43, 56));
    }

    const int slipState = deck.isSlipEnabled() ? 1 : 0;
    if (slipState != slipShown)
    {
        slipShown = slipState;
        if (slipState)
            slipToggleButton.setCustomColours(UiPalette::accentDim,
                                              UiPalette::accentBright,
                                              UiPalette::accentBright,
                                              UiPalette::accent.withAlpha(0.5f));
        else
            slipToggleButton.setCustomColours(juce::Colour::fromRGB(20, 23, 30),
                                              juce::Colour::fromRGB(142, 149, 165),
                                              juce::Colour::fromRGB(142, 149, 165),
                                              juce::Colour::fromRGB(38, 43, 56));
    }
}

void DeckComponent::updateStemButtonTooltips()
{
    const bool twoStem = deck.isStems2Mode();
    for (int i = 0; i < 4; ++i)
    {
        stemButtons[(size_t)i].setTooltip(
            LanguageManager::trUtf8("Mutear/activar ", "Mute/unmute ")
            + stemLabelLocalized(i, twoStem)
            + LanguageManager::trUtf8(" · Shift+clic: aplicarlo al terminar la sección",
                                      " · Shift+click: apply at the end of the section"));
    }
}

void DeckComponent::refreshStemButtons()
{
    // P25: en modo 2-stem (streaming o caché) la fila es VOC/INST; el 4-stem
    // (P22) muestra VOC/DRM/BAS/OTH. El cambio de modo rotula y muestra/oculta.
    const bool twoStem = deck.isStems2Mode();
    if (twoStem != stems2ModeShown)
    {
        stems2ModeShown = twoStem;
        stemButtons[1].setText(twoStem ? "INST" : "DRM");
        for (int i = 0; i < 4; ++i)
            stemButtons[(size_t)i].setVisible(!twoStem || i < 2);
        updateStemButtonTooltips();
    }

    // Master: 0 = sin stems para esta pista (gris), 1 = listo (neutro), 2 = activo
    // (azul). S3: con arranque perezoso existe un tramo "activo pero todavía
    // separando" (3) — mismo color, tooltip distinto, sin inventar un badge.
    const bool warming = twoStem && !deck.isStems2Cached() && !deck.isStems2Covered();
    int masterState = 0;
    if (deck.isStemsMasterActive())
        masterState = warming ? 3 : 2;
    else if (deck.isStemsMasterAvailable())
        masterState = 1;
    if (masterState != stemsMasterShown)
    {
        stemsMasterShown = masterState;
        switch (masterState)
        {
        case 2:
        case 3:
            stemsMasterButton.setCustomColours(juce::Colour::fromRGB(37, 99, 235),
                                               juce::Colours::white,
                                               juce::Colours::white,
                                               juce::Colour::fromRGB(59, 130, 246));
            break;
        case 1:
            stemsMasterButton.setCustomColours(juce::Colour::fromRGB(30, 34, 44),
                                               juce::Colour::fromRGB(200, 206, 218),
                                               juce::Colour::fromRGB(200, 206, 218),
                                               juce::Colour::fromRGB(48, 54, 70));
            break;
        default:
            stemsMasterButton.setCustomColours(juce::Colour::fromRGB(20, 23, 30),
                                               juce::Colour::fromRGB(90, 96, 110),
                                               juce::Colour::fromRGB(90, 96, 110),
                                               juce::Colour::fromRGB(32, 36, 46));
            break;
        }
        stemsMasterButton.setTooltip(masterState == 3
            ? LanguageManager::trUtf8("Stems activos — separando la pista…",
                                      "Stems on — separating the track…")
            : LanguageManager::trUtf8("Modo stems: reproduce la suma de stems (original muteado)",
                                      "Stems mode: plays the stem sum (original muted)"));
    }

    // Por stem: encendido si la ganancia > 0.5 (muteo/activación binaria).
    // F7: borde azul mientras el cambio está diferido al próximo borde.
    for (int i = 0; i < 4; ++i)
    {
        const float gain = deck.getStemGain(i);
        const bool lit = gain > 0.5f;
        if (stemQueuedTarget[static_cast<size_t>(i)] >= 0.0f
            && std::abs(gain - stemQueuedTarget[static_cast<size_t>(i)]) <= 0.01f)
            stemQueuedTarget[static_cast<size_t>(i)] = -1.0f; // ya se aplicó
        const bool queued = stemQueuedTarget[static_cast<size_t>(i)] >= 0.0f;
        const int state = (lit ? 1 : 0) + (queued ? 2 : 0);
        if (state == stemButtonShown[static_cast<size_t>(i)])
            continue;
        stemButtonShown[static_cast<size_t>(i)] = state;
        auto& b = stemButtons[static_cast<size_t>(i)];

        // Color por stem: verde VOC, ambar DRM/INST, azul BAS, violeta OTH.
        // Encendido = bloque solido; apagado = mismo tono muy atenuado.
        static const juce::Colour stemCols[4] = {
            juce::Colour::fromRGB(34, 197, 94),
            juce::Colour::fromRGB(245, 158, 11),
            juce::Colour::fromRGB(59, 130, 246),
            juce::Colour::fromRGB(168, 85, 247)
        };
        const auto stemCol = stemCols[(size_t) juce::jlimit(0, 3, i)];

        // Azul y violeta llevan mas alpha en apagado: con 0,62 su contraste
        // quedaba por debajo del 3:1 (2,55 y 2,42).
        const float labelAlpha = (i == 2 || i == 3) ? 0.85f : 0.62f;

        if (lit)
            b.setCustomColours(stemCol,
                               juce::Colours::black,
                               juce::Colours::black,
                               queued ? juce::Colour::fromRGB(37, 99, 235) : stemCol.brighter(0.35f));
        else
            b.setCustomColours(juce::Colour::fromRGB(18, 20, 26).interpolatedWith(stemCol, 0.10f),
                               stemCol.withAlpha(labelAlpha),
                               stemCol.withAlpha(labelAlpha),
                               queued ? juce::Colour::fromRGB(37, 99, 235) : stemCol.withAlpha(0.22f));
    }
}

void DeckComponent::refreshHotCueButtons()
{
    // ponytail: pads are stateless triggers over DeckPlayer RAM store; no disk persist (YAGNI).
    // Disabled (grey) in YouTube video mode where hot cues don't apply.
    for (int i = 0; i < DeckPlayer::numHotCues; ++i)
    {
        auto& pad = hotCueButtons[static_cast<size_t>(i)];
        bool videoDisabled = isVideoMode;
        bool enabled = !videoDisabled && deck.isLoaded();
        bool active = !videoDisabled && deck.hasHotCue(i);
        int state = (enabled ? 2 : 0) + (active ? 1 : 0);
        // Etiqueta de Serato si existe (solo mientras el cue esta activo); si no, numero.
        const juce::String label = active ? deck.getHotCueLabel(i) : juce::String();
        const juce::String text = label.isNotEmpty() ? label : juce::String(i + 1);
        const bool textChanged = (text != hotCueTextShown[static_cast<size_t>(i)]);
        if (state == hotCueButtonShown[static_cast<size_t>(i)] && ! textChanged)
            continue;
        hotCueButtonShown[static_cast<size_t>(i)] = state;
        if (textChanged)
        {
            hotCueTextShown[static_cast<size_t>(i)] = text;
            pad.setText(text);
        }
        pad.setEnabled(enabled);
        if (active)
            pad.setCustomColours(DeckPlayer::hotCueColour(i),
                                 juce::Colours::black,
                                 juce::Colours::black,
                                 DeckPlayer::hotCueColour(i));
        else
            pad.setCustomColours(juce::Colour::fromRGB(24, 26, 32),
                                 DeckPlayer::hotCueColour(i),
                                 DeckPlayer::hotCueColour(i),
                                 juce::Colour::fromRGB(45, 50, 65));
    }

    // F6: MAG refleja el switch por pista; azul cuando el preset está activo.
    const int magicState = (isVideoMode || !deck.isLoaded()) ? 0 : (deck.isMagicCuesEnabled() ? 2 : 1);
    if (magicState != magicCuesShown)
    {
        magicCuesShown = magicState;
        const bool on = (magicState == 2);
        magicCuesButton.setEnabled(magicState != 0);
        magicCuesButton.setCustomColours(on ? juce::Colour::fromRGB(37, 99, 235) : juce::Colour::fromRGB(20, 23, 30),
                                         on ? juce::Colours::white : juce::Colour::fromRGB(142, 149, 165),
                                         on ? juce::Colours::white : juce::Colour::fromRGB(142, 149, 165),
                                         on ? juce::Colour::fromRGB(37, 99, 235) : juce::Colour::fromRGB(38, 43, 56));
    }
}

void DeckComponent::seekVideo(double seconds)
{
    if (!isVideoMode || videoPlayer == nullptr)
        return;

    double target = juce::jlimit(0.0, videoDurationSeconds > 0.0 ? videoDurationSeconds : seconds, seconds);
    videoPositionSeconds = target;
    videoFramePositionSeconds = target;
    videoPlayer->seekTo(target);
    // P79: imagen y audio no pueden separarse: la onda (o el CUE) mueve al deck.
    if (videoAudioThroughMixer && deck.isLoaded())
        deck.setPosition(target);
    overviewWaveform.setVideoProgress(videoPositionSeconds, videoDurationSeconds);
}

bool DeckComponent::isPlaying() const
{
    return isVideoMode ? isVideoPlaying : deck.isPlaying();
}

void DeckComponent::formatTime(double seconds, char* buffer, size_t bufferSize)
{
    if (seconds < 0.0) seconds = 0.0;
    int totalTenths = (int)(seconds * 10.0);
    int tenths = totalTenths % 10;
    int totalSecs = totalTenths / 10;
    int mins = totalSecs / 60;
    int secs = totalSecs % 60;
    std::snprintf(buffer, bufferSize, "%02d:%02d.%1d", mins, secs, tenths);
}

void DeckComponent::updateKeyLockButton()
{
    bool on = keyLockButton.getToggleState();
    // Verde = lock activo (no desafina), gris = pitch clásico
    keyLockButton.setCustomColours(on ? juce::Colour::fromRGB(20, 60, 45) : juce::Colour::fromRGB(24, 27, 36),
                                   on ? juce::Colour::fromRGB(74, 222, 128) : juce::Colour::fromRGB(142, 149, 165),
                                   on ? juce::Colour::fromRGB(74, 222, 128) : juce::Colour::fromRGB(142, 149, 165),
                                   on ? juce::Colour::fromRGB(34, 197, 94).withAlpha(0.5f) : juce::Colour::fromRGB(38, 43, 56));
}

void DeckComponent::updateSyncButton(bool force)
{
    // El flash ambar manda hasta que expire; despues el estado real del engine.
    if (syncFlashActive && !force) return;

    // El enganche se pinta en el esclavo: el master es la referencia.
    const bool locked = engine.isSyncLocked() && engine.syncLockMasterIndex() != deckIndex;
    if (!force && locked == syncShownLocked) return;

    syncShownLocked = locked;
    syncButton.setToggleState(locked, juce::dontSendNotification);
    // Azul = enganche activo, neutro = suelto (mismo patron que KEY).
    syncButton.setCustomColours(locked ? juce::Colour::fromRGB(37, 99, 235) : juce::Colour::fromRGB(24, 27, 36),
                                locked ? juce::Colours::white : juce::Colour::fromRGB(142, 149, 165),
                                locked ? juce::Colours::white : juce::Colour::fromRGB(142, 149, 165),
                                locked ? juce::Colour::fromRGB(59, 130, 246) : juce::Colour::fromRGB(38, 43, 56));
}

void DeckComponent::updateKeyShiftDisplay()
{
    const int st = deck.getKeyShiftSemitones();
    const bool active = st != 0;
    const auto txt = active ? ((st > 0 ? "+" : "") + juce::String(st)) : juce::String("0");

    // Solo toca el label si cambió (evita repintar 60 veces por segundo)
    if (keyShiftLabel.getText() != txt)
    {
        keyShiftLabel.setText(txt, juce::dontSendNotification);
        keyShiftLabel.setColour(juce::Label::textColourId,
                                active ? juce::Colour::fromRGB(245, 158, 11)
                                       : juce::Colour::fromRGB(142, 149, 165));
    }
}

void DeckComponent::refreshKeyBadge(bool force)
{
    // M1: en modo video el badge es la marca «YT», no la tonalidad. Sin esta
    // guarda, languageChanged() lo fuerza a la clave de audio (:585) y
    // getTrackKey() — que en modo video devuelve el texto del badge — termina
    // persistiendo "--" en la columna KEY de la biblioteca.
    if (isVideoMode)
        return;

    // F2: el badge muestra la tonalidad del tramo por el que va la reproducción.
    // Si difiere de la tonalidad dominante de la pista se antepone «Δ» y el
    // borde pasa al color de acento del deck.
    const juce::String displayKey = deck.getDisplayKey();
    const bool modulating = deck.isKeyModulating();
    const juce::String badgeText = modulating ? juce::String::fromUTF8("Δ") + displayKey : displayKey;
    if (!force && keyBadge.getText() == badgeText)
        return;

    keyBadge.setText(badgeText, juce::dontSendNotification);
    const auto keyCol = deck.getDisplayKeyColour();
    keyBadge.setColour(juce::Label::textColourId, keyCol);
    keyBadge.setColour(juce::Label::backgroundColourId, keyCol.withAlpha(0.15f));
    keyBadge.setColour(juce::Label::outlineColourId, modulating ? accent : keyCol.withAlpha(0.35f));
    keyBadge.setTooltip(modulating
        ? LanguageManager::trUtf8("Tonalidad dominante: ", "Dominant key: ") + deck.getDominantKey()
              + LanguageManager::trUtf8(" · tramo actual: ", " · current section: ") + displayKey
        : juce::String());
}

void DeckComponent::mouseDown(const juce::MouseEvent& e)
{
    if (e.eventComponent == &keyShiftLabel)
    {
        deck.setKeyShiftSemitones(0);
        updateKeyShiftDisplay();
        return;
    }

    // P27: clic derecho sobre un pad de hotcue → menú de borrado
    for (int i = 0; i < DeckPlayer::numHotCues; ++i)
    {
        if (e.eventComponent == &hotCueButtons[static_cast<size_t>(i)] && e.mods.isPopupMenu())
        {
            if (isVideoMode || !deck.isLoaded() || !deck.hasHotCue(i))
                return;

            juce::PopupMenu menu;
            menu.addItem(1, LanguageManager::trUtf8("Borrar Hot Cue ", "Delete Hot Cue ") + juce::String(i + 1));
            menu.showMenuAsync(juce::PopupMenu::Options().withMousePosition(), [this, i](int result) {
                if (result == 1)
                {
                    deck.clearHotCue(i);
                    persistHotCues();
                    refreshHotCueButtons();
                }
            });
            return;
        }
    }
}

void DeckComponent::queueStemChangeAtBoundary(int stemIndex)
{
    if (stemIndex < 0 || stemIndex >= 4 || !deck.isLoaded())
        return;
    // El borde es el fin de la sección actual (a capela en la próxima frase);
    // sin secciones cae al fin de la pista, que nunca llega antes del final.
    const auto* section = deck.getCurrentSection();
    const double boundary = section != nullptr ? section->endSec : deck.getLengthInSeconds();
    const float target = deck.getStemGain(stemIndex) > 0.5f ? 0.0f : 1.0f;
    deck.setStemGainDeferred(stemIndex, target, boundary);
    stemQueuedTarget[static_cast<size_t>(stemIndex)] = target;
    refreshStemButtons();
}

void DeckComponent::resetStemQueueState()
{
    // L3: DeckPlayer::loadFile() llama a clearPendingActions(), pero el estado
    // visual de «programado» vive en este componente. Sin este reinicio la pista
    // nueva hereda un fader marcado que nunca se limpia, porque el timer solo lo
    // borra cuando el gain coincide con el objetivo (:1738-1741) y esa acción ya
    // no existe.
    stemQueuedTarget.fill(-1.0f);
    refreshStemButtons();
}

void DeckComponent::persistHotCues()
{
    auto file = deck.getCurrentFile();
    if (!file.existsAsFile())
        return;

    std::array<double, DeckPlayer::numHotCues> cues {};
    for (int i = 0; i < DeckPlayer::numHotCues; ++i)
        if (deck.hasHotCue(i))
            cues[static_cast<size_t>(i)] = deck.getHotCue(i);

    LibraryCacheManager::getInstance().updateHotCues(file, cues);
}

void DeckComponent::updateLabels()
{
    if (deck.isLoaded() || isVideoMode)
    {
        double pos = isVideoMode ? videoPositionSeconds : deck.getPosition();
        double total = isVideoMode ? videoDurationSeconds : deck.getLengthInSeconds();
        double remaining = std::max(0.0, total - pos);

        char buf[32];
        formatTime(remaining, buf, sizeof(buf));
        timeRemainingLabel.setText("-" + juce::String(buf), juce::dontSendNotification);
    }
    else
    {
        timeRemainingLabel.setText("00:00.0", juce::dontSendNotification);
    }

    // Update Play/Cue glowing states
    bool playing = isVideoMode ? isVideoPlaying : deck.isPlaying();
    if (playing)
    {
        playButton.setIcon(LucideIcons::IconType::Pause, 13.0f);
        playButton.setText("PAUSE");
        playButton.setCustomColours(juce::Colour::fromRGB(30, 215, 96),
                                    juce::Colours::black,
                                    juce::Colours::black,
                                    juce::Colour::fromRGB(38, 230, 108));
    }
    else
    {
        playButton.setIcon(LucideIcons::IconType::Play, 13.0f);
        playButton.setText("PLAY");
        playButton.setCustomColours(juce::Colour::fromRGB(24, 27, 35),
                                    juce::Colours::white,
                                    juce::Colour::fromRGB(30, 215, 96),
                                    juce::Colour::fromRGB(38, 43, 56));
    }

    if (deck.isLooping())
    {
        loopBeatsButton.setCustomColours(juce::Colour::fromRGB(37, 99, 235),
                                         juce::Colours::white,
                                         juce::Colours::white,
                                         juce::Colour::fromRGB(59, 130, 246));
    }
    else
    {
        loopBeatsButton.setCustomColours(juce::Colour::fromRGB(24, 27, 35),
                                         juce::Colours::white,
                                         juce::Colour::fromRGB(142, 149, 165),
                                         juce::Colour::fromRGB(38, 43, 56));
    }

    // Dynamic BPM and pitch reflection (supports DDJ-SB2 MIDI, Tempo Blend and Pitch Bend in real-time)
    if (deck.isLoaded())
    {
        double curBpm = deck.getBpm();
        juce::String bpmText = formatBpm(curBpm);
        if (deck.isPitchClamped())
        {
            bpmText += " ! SYNC fuera de rango";
            bpmLabel.setColour(juce::Label::textColourId, juce::Colour::fromRGB(245, 158, 11));
            pitchBpmLabel.setColour(juce::Label::textColourId, juce::Colour::fromRGB(245, 158, 11));
        }
        else
        {
            bpmLabel.setColour(juce::Label::textColourId, juce::Colours::white);
            pitchBpmLabel.setColour(juce::Label::textColourId, juce::Colours::white);
        }
        bpmLabel.setText(bpmText, juce::dontSendNotification);
        pitchBpmLabel.setText(formatBpm(curBpm), juce::dontSendNotification);

        // F2: la tonalidad del tramo actual (y la marca de modulación) llegan en
        // segundo plano; el badge solo se repinta cuando el texto cambia.
        refreshKeyBadge();

        // P5: el jog wheel se pintó con bpm=0 al cargar (análisis pendiente);
        // se refresca una sola vez cuando llega el BPM detectado.
        const double detectedBpm = deck.getOriginalBpm();
        if (detectedBpm > 0.0 && std::abs(jogWheelBpmShown - detectedBpm) > 1e-9)
        {
            jogWheelBpmShown = detectedBpm;
            jogWheel.setTrackInfo(titleLabel.getText(), deck.getBpm(), accent);
        }

        // El análisis llega después de la carga; se publica el BPM base, no el ajustado por pitch.
        if (detectedBpm > 0.0 && std::abs (lastPersistedBpm - detectedBpm) > 0.01 && deck.isLoaded())
        {
            const auto fileNow = deck.getCurrentFile();
            if (fileNow.existsAsFile())
            {
                lastPersistedBpm = detectedBpm;
                LibraryCacheManager::getInstance().updateBpmAndKey (
                    fileNow, detectedBpm, deck.getTrackKey(), deck.getLengthInSeconds());
                if (onFileLoaded)
                    onFileLoaded(fileNow, detectedBpm);
            }
        }
    }
    else
    {
        bpmLabel.setColour(juce::Label::textColourId, juce::Colours::white);
        pitchBpmLabel.setColour(juce::Label::textColourId, juce::Colours::white);
        bpmLabel.setText(formatBpm(0.0), juce::dontSendNotification);
        pitchBpmLabel.setText(formatBpm(0.0), juce::dontSendNotification);
    }

    float currentRange = deck.getPitchRange();
    if (std::abs(pitchSlider.getMaximum() - (double)currentRange) > 0.01)
    {
        pitchSlider.setRange(-currentRange, currentRange, 0.05);
    }

    float currentPitchPercent = deck.getPitchPercent();
    if (!pitchSlider.isMouseButtonDown())
    {
        pitchSlider.setValue(currentPitchPercent, juce::dontSendNotification);
        pitchDeltaLabel.setText((currentPitchPercent >= 0.0f ? "+" : "") + juce::String(currentPitchPercent, 1) + "%", juce::dontSendNotification);
    }

    // P20: Key Shift puede cambiar por MIDI; el motor es la única verdad
    updateKeyShiftDisplay();
}

void DeckComponent::timerCallback()
{
    jogWheel.updateAngle();
    // El enganche puede soltarse por cuatro caminos silenciosos (carga de pista,
    // toggle, TEMPO BLEND y el propio controlador de fase): el estado se lee del
    // engine, no del boton.
    updateSyncButton();
    if (isVideoMode)
    {
        updateVideoPlaybackState();

        // P79: con audio por el deck, el transporte del deck manda: si algo
        // externo (MIDI, SYNC) lo movió, la imagen tiene que seguirlo.
        if (videoAudioThroughMixer && deck.isLoaded() && videoPlayer != nullptr)
        {
            const bool deckPlaying = deck.isPlaying();
            if (deckPlaying != isVideoPlaying)
            {
                if (deckPlaying)
                    videoPlayer->play();
                else
                    videoPlayer->pause();
                isVideoPlaying = deckPlaying;
            }

            const double deckPos = deck.getPosition();
            videoPositionSeconds = deckPos;
            overviewWaveform.setVideoProgress(deckPos, videoDurationSeconds);

            // La imagen deriva respecto del audio: resincronizar ~1 s y solo
            // si la desviación supera 1.5 s (nunca reparar cada frame).
            if (++videoResyncTick >= 60)
            {
                videoResyncTick = 0;
                if (std::fabs(videoFramePositionSeconds - deckPos) > 1.5)
                    videoPlayer->seekTo(deckPos);
            }
        }
        else
        {
            videoResyncTick = 0;
        }
    }
    updateLabels();
    if (sectionPanel.refresh(!isVideoMode || videoAudioThroughMixer)) resized();
    overviewWaveform.updateWaveform();
    refreshHotCueButtons();
    refreshPerformanceButtons();
    refreshStemButtons();
    // P23f: la separación puede terminar para la pista YA cargada — adjuntar
    // los stems al vuelo (chequeo liviano, hasta 1 vez por segundo) en vez de
    // exigir una re-carga manual de la pista.
    if (!deck.isStemsReady() && deck.isLoaded())
    {
        if (++stemsPollTick >= 60)
        {
            stemsPollTick = 0;
            deck.tryAttachStemsIfReady();
        }
    }
    else
    {
        stemsPollTick = 0;
    }
    // La fila aparece con 4-stem listo (P22) o cuando el 2-stem está disponible
    // (P25: streaming/caché). S3: con arranque perezoso hay que mostrarla por
    // CAPACIDAD, no por engagement — si no, nunca se vería el botón a pulsar.
    const bool stemsRowVisible = deck.isStemsReady() || deck.isStems2Mode();
    if (stemsRowVisible != stemsRowShown)
        resized();
}

void DeckComponent::paint(juce::Graphics& g)
{
    auto bounds = getLocalBounds().toFloat();

    // Dark deck panel background #0f1116
    g.setColour(juce::Colour::fromRGB(15, 17, 22));
    g.fillRoundedRectangle(bounds.reduced(2.0f), 3.0f);

    g.setColour(juce::Colour::fromRGB(30, 34, 44));
    g.drawRoundedRectangle(bounds.reduced(2.0f), 3.0f, 1.2f);

    // Album Artwork Box (40x40px with rounded corners)
    juce::Rectangle<float> artBox(12.0f, 10.0f, 40.0f, 40.0f);
    if (coverArtImage.isValid())
    {
        juce::Path clipPath;
        clipPath.addRoundedRectangle(artBox, 3.0f);
        juce::Graphics::ScopedSaveState state(g);
        g.reduceClipRegion(clipPath);
        g.drawImage(coverArtImage, artBox, juce::RectanglePlacement::centred | juce::RectanglePlacement::fillDestination);
    }
    else
    {
        juce::ColourGradient artGrad(accent, artBox.getX(), artBox.getY(),
                                     juce::Colour::fromRGB(20, 24, 34), artBox.getRight(), artBox.getBottom(), false);
        g.setGradientFill(artGrad);
        g.fillRoundedRectangle(artBox, 3.0f);
    }

    g.setColour(juce::Colour::fromRGB(48, 54, 70));
    g.drawRoundedRectangle(artBox, 3.0f, 1.0f);

}

void DeckComponent::paintOverChildren(juce::Graphics& g)
{
    // Visual Drag Over Indicator (drawn in foreground on top of all controls)
    if (isDragOver)
    {
        auto bounds = getLocalBounds().toFloat();

        g.setColour(accent.withAlpha(0.18f));
        g.fillRoundedRectangle(bounds.reduced(2.0f), 3.0f);

        g.setColour(accent);
        g.drawRoundedRectangle(bounds.reduced(2.0f), 3.0f, 2.5f);

        juce::Rectangle<float> banner(bounds.getCentreX() - 130.0f, bounds.getCentreY() - 32.0f, 260.0f, 64.0f);
        g.setColour(juce::Colour::fromRGB(12, 14, 18).withAlpha(0.96f));
        g.fillRoundedRectangle(banner, 3.0f);
        g.setColour(accent);
        g.drawRoundedRectangle(banner, 3.0f, 1.5f);

        g.setColour(juce::Colours::white);
        g.setFont(juce::FontOptions(13.0f, juce::Font::bold));
        g.drawText(juce::String(LanguageManager::trUtf8("SOLTAR EN DECK ", "DROP ON DECK ")) + juce::String(deckIndex + 1),
                   banner.removeFromTop(36.0f), juce::Justification::centred, false);

        g.setColour(accent);
        g.setFont(juce::FontOptions(10.5f));
        g.drawText(LanguageManager::trUtf8("Pista de Biblioteca o Archivo MP3/WAV", "Library Track or MP3/WAV File"),
                   banner, juce::Justification::centred, false);
    }

    // Audio Extraction Progress Indicator (YouTube / Stream download)
    if (isExtractingAudio)
    {
        auto bounds = getLocalBounds().toFloat();
        juce::Rectangle<float> banner(bounds.getCentreX() - 145.0f, bounds.getCentreY() - 36.0f, 290.0f, 72.0f);
        g.setColour(juce::Colour::fromRGB(12, 14, 18).withAlpha(0.95f));
        g.fillRoundedRectangle(banner, 3.0f);
        g.setColour(accent);
        g.drawRoundedRectangle(banner, 3.0f, 1.5f);

        auto textRect = banner.removeFromTop(38.0f);
        g.setColour(juce::Colours::white);
        g.setFont(juce::FontOptions(12.5f, juce::Font::bold));
        g.drawText(extractionStatus.isNotEmpty() ? extractionStatus : LanguageManager::trUtf8("Descargando audio de YouTube...", "Downloading YouTube audio..."),
                   textRect, juce::Justification::centred, true);

        auto pBar = banner.reduced(24.0f, 8.0f);
        g.setColour(juce::Colour::fromRGB(32, 36, 48));
        g.fillRoundedRectangle(pBar, 3.0f);
        if (extractionProgress > 0.0f)
        {
            auto fillBar = pBar.withWidth(pBar.getWidth() * juce::jlimit(0.0f, 1.0f, extractionProgress));
            g.setColour(accent);
            g.fillRoundedRectangle(fillBar, 3.0f);
        }
    }

    // P26: banner de error persistente (fallo de carga/descarga) hasta la próxima carga
    if (loadErrorVisible)
    {
        auto bounds = getLocalBounds().toFloat();
        juce::Rectangle<float> banner(bounds.getCentreX() - 145.0f, bounds.getCentreY() - 36.0f, 290.0f, 52.0f);
        g.setColour(juce::Colour::fromRGB(12, 14, 18).withAlpha(0.95f));
        g.fillRoundedRectangle(banner, 3.0f);
        g.setColour(juce::Colour(0xFFE05252));
        g.drawRoundedRectangle(banner, 3.0f, 1.5f);

        g.setColour(juce::Colours::white);
        g.setFont(juce::FontOptions(12.5f, juce::Font::bold));
        g.drawText(extractionStatus.isNotEmpty() ? extractionStatus
                                                 : LanguageManager::trUtf8("No se pudo cargar la pista", "Could not load track"),
                   banner.reduced(12.0f), juce::Justification::centred, true);
    }
}

void DeckComponent::resized()
{
    auto area = getLocalBounds().reduced(8, 6);

    // 1. Header (44px) — ancho completo: el título no se toca nunca.
    auto headerArea = area.removeFromTop(44);
    headerArea.removeFromLeft(52);
    auto rightMeta = headerArea.removeFromRight(186);
    bpmLabel.setBounds(rightMeta.removeFromRight(46));
    keyBadge.setBounds(rightMeta.removeFromRight(68).reduced(2, 9));
    timeRemainingLabel.setBounds(rightMeta);
    titleLabel.setBounds(headerArea.removeFromTop(22));
    artistLabel.setBounds(headerArea);
    area.removeFromTop(6);

    // 2. Overview Waveform (28px) — también a todo el ancho.
    overviewWaveform.setBounds(area.removeFromTop(28));
    area.removeFromTop(6);
    if (sectionPanel.isVisible())
    {
        sectionPanel.setBounds(area.removeFromTop(22));
        area.removeFromTop(4);
    }

    // P62: en ONDA la columna del pitch se reserva recién debajo de la
    // overview: tapa el espacio inferior, nunca el título ni la onda de arriba.
    const int pitchW = 58;
    juce::Rectangle<int> pitchFaderArea;
    if (ondaMode)
    {
        if (deckIndex == 0)
        {
            pitchFaderArea = area.removeFromRight(pitchW);
            area.removeFromRight(6);
        }
        else
        {
            pitchFaderArea = area.removeFromLeft(pitchW);
            area.removeFromLeft(6);
        }
    }
    auto narrow = [this](int w) { return ondaMode ? juce::jmax(16, static_cast<int>(static_cast<float>(w) * 0.85f)) : w; };

    // 2b. Hot Cue pads row (28px)
    auto hotCueRow = area.removeFromBottom(28);
    hotCueRowLabel.setBounds(hotCueRow.removeFromLeft(narrow(56)).reduced(2, 0));
    hotCueRow.removeFromLeft(2);
    magicCuesButton.setBounds(hotCueRow.removeFromLeft(narrow(34)).reduced(1, 0));
    hotCueRow.removeFromLeft(4);
    const int padGap = 4;
    const int padW = juce::jmax(1, (hotCueRow.getWidth() - padGap * (DeckPlayer::numHotCues - 1)) / DeckPlayer::numHotCues);
    for (int i = 0; i < DeckPlayer::numHotCues; ++i)
    {
        hotCueButtons[static_cast<size_t>(i)].setBounds(hotCueRow.removeFromLeft(padW).reduced(2, 0));
        if (i < DeckPlayer::numHotCues - 1)
            hotCueRow.removeFromLeft(padGap);
    }
    area.removeFromBottom(6);

    // 2c-bis. Fila de stems (22px, solo si la pista tiene stems listos).
    // Sin visibilidad explícita los botones quedaban con sus bounds viejos
    // superpuestos a HOT CUE al cambiar a una pista sin stems.
    stemsRowShown = deck.isStemsReady() || deck.isStems2Mode();
    stemsMasterButton.setVisible(stemsRowShown);
    // Mismo gating que refreshStemButtons(): en modo 2-stem solo viven VOC/INST.
    // Acá se aplicaba "los 4" sin mirar el modo, y como el rótulo ya estaba al
    // día (stems2ModeShown) nadie lo volvía a ocultar: salían DRM/BAS/OTH encima.
    const bool twoStemRow = deck.isStems2Mode();
    for (int i = 0; i < 4; ++i)
        stemButtons[static_cast<size_t>(i)].setVisible(stemsRowShown && (!twoStemRow || i < 2));
    if (stemsRowShown)
    {
        auto stemsRow = area.removeFromBottom(22);
        stemsMasterButton.setBounds(stemsRow.removeFromLeft(48).reduced(1, 0));
        stemsRow.removeFromLeft(6);
        int stemW = (stemsRow.getWidth() - 18) / 4;
        for (int i = 0; i < 4; ++i)
        {
            stemButtons[static_cast<size_t>(i)].setBounds(stemsRow.removeFromLeft(stemW).reduced(2, 0));
            if (i < 3)
                stemsRow.removeFromLeft(6);
        }
        area.removeFromBottom(4);
    }

    // 2c. Performance row (24px). En ONDA el orden pedido es:
    // <REPEAT+flechas> <‹ Beat Jump size ›> ROLL LoopRollSize SLIP.
    auto perfRow = area.removeFromBottom(24);
    if (ondaMode)
    {
        loopPrevButton.setBounds(perfRow.removeFromLeft(narrow(28)).reduced(1, 0));
        loopBeatsButton.setBounds(perfRow.removeFromLeft(narrow(48)).reduced(1, 0));
        loopNextButton.setBounds(perfRow.removeFromLeft(narrow(28)).reduced(1, 0));
    }
    jumpBackButton.setBounds(perfRow.removeFromLeft(narrow(26)).reduced(1, 0));
    jumpSizeButton.setBounds(perfRow.removeFromLeft(narrow(32)).reduced(1, 0));
    jumpFwdButton.setBounds(perfRow.removeFromLeft(narrow(26)).reduced(1, 0));
    // F5: SEC/JMP al lado del beat jump; ROLL conserva el resto del ancho.
    phraseLoopButton.setBounds(perfRow.removeFromLeft(narrow(30)).reduced(1, 0));
    phraseJumpButton.setBounds(perfRow.removeFromLeft(narrow(28)).reduced(1, 0));
    slipToggleButton.setBounds(perfRow.removeFromRight(narrow(42)).reduced(1, 0));
    rollSizeButton.setBounds(perfRow.removeFromRight(narrow(34)).reduced(1, 0));
    // P66: ROLL ocupa todo el ancho que queda entre Beat Jump y los botones
    // de la derecha (LoopRollSize / SLIP), también en modo ONDA.
    rollPadButton.setBounds(perfRow.reduced(1, 0));
    area.removeFromBottom(6); // aire entre la fila de performance y PLAY/CUE/Loop

    // 3. Zona inferior: barra de transporte (36 px) y, en ONDA, una fila KEY
    // (28 px) DEBAJO de PLAY|CUE|SYNC. Se saca un solo bloque y se reparte de
    // arriba abajo para que el orden visual sea correcto (P73b).
    // F12: en ventanas bajas este bloque era lo último en tallarse y la fila
    // KEY/GRID se quedaba en ~4 px. Primero se comen los aires (8 -> 4) y luego
    // la fila, con un mínimo legible de 20 px; el déficit restante lo absorbe
    // el jog wheel.
    int keyGap = 8, keyRowH = 28, keyAir = 8;
    if (ondaMode)
    {
        const int wanted = 36 + keyGap + keyRowH + keyAir;
        if (const int avail = area.getHeight(); avail < wanted)
        {
            keyGap = keyAir = 4;
            // L6: el suelo de 20 px se aplicaba al PEDIDO, no a lo que realmente
            // había. Con avail < 64 el bottomHeight seguía superando al área y
            // removeFromTop() dejaba la fila KEY en rectángulos vacíos (0 px)
            // aunque el transporte sobreviviera. Si no cabe transporte + aires +
            // fila mínima, la fila se sacrifica entera en vez de dibujarse rota.
            if (avail >= 36 + keyGap + keyAir + 20)
                keyRowH = avail - 36 - keyGap - keyAir;
            else
                keyRowH = keyAir = 0;
        }
    }
    // L6: clamp al alto disponible real, en ambos modos (antes el modo clásico
    // pedía 36 px fijos sin mirar cuánto quedaba tras el workspace central).
    const int bottomHeight = juce::jmin(ondaMode ? 36 + keyGap + keyRowH + keyAir : 36,
                                        area.getHeight());
    auto bottomSection = area.removeFromBottom(bottomHeight);
    auto bottomBar = bottomSection.removeFromTop(36);
    int thirdW = (bottomBar.getWidth() - 16) / 3;

    playButton.setBounds(bottomBar.removeFromLeft(thirdW).reduced(2, 0));
    bottomBar.removeFromLeft(8);

    cueButton.setBounds(bottomBar.removeFromLeft(thirdW).reduced(2, 0));
    bottomBar.removeFromLeft(8);

    if (ondaMode)
    {
        // P63: SYNC toma el lugar del REPEAT, con el mismo ancho que PLAY/CUE.
        syncButton.setBounds(bottomBar.removeFromLeft(thirdW).reduced(2, 0));
    }
    else
    {
        // Grouped Loop Controls (modo clásico)
        auto loopArea = bottomBar.reduced(2, 0);
        loopPrevButton.setBounds(loopArea.removeFromLeft(narrow(28)));
        loopNextButton.setBounds(loopArea.removeFromRight(narrow(28)));
        loopBeatsButton.setBounds(loopArea);
    }

    // L6: keyRowH == 0 significa «fila sacrificada»; con un rectángulo vacío el
    // cellW quedaba negativo y removeFromLeft(negativo) ensanchaba los botones.
    if (ondaMode && keyRowH > 0)
    {
        bottomSection.removeFromTop(keyGap); // separación entre transporte y KEY
        // P73b: esta fila se reparte DESPUÉS del transporte, así que queda
        // debajo de PLAY|CUE|SYNC (no encima como en el intento anterior).
        auto keyRow = bottomSection.removeFromTop(keyRowH);
        const int cellW = (keyRow.getWidth() - 16) / 3;
        keyLockButton.setBounds(keyRow.removeFromLeft(cellW).reduced(2, 0));
        keyRow.removeFromLeft(8);

        auto ksRow = keyRow.removeFromLeft(cellW);
        keyShiftDownButton.setBounds(ksRow.removeFromLeft(20).reduced(2, 0));
        keyShiftUpButton.setBounds(ksRow.removeFromRight(20).reduced(2, 0));
        keyShiftLabel.setBounds(ksRow);
        keyRow.removeFromLeft(8);

        gridButton.setText(LanguageManager::trUtf8("BEAT GRID", "BEAT GRID"));
        gridButton.setBounds(keyRow.removeFromLeft(cellW).reduced(2, 0));
        bottomSection.removeFromTop(keyAir); // aire inferior
    }

    // 4. Center Workspace: Jog Wheel + Pitch Section
    juce::Rectangle<int> pitchArea;
    if (deckIndex == 0)
    {
        // Deck 1: columna fija (SYNC/KEY/GRID) a la izquierda; el fader ya
        // tiene su propia columna a todo el alto en el borde derecho (P61).
        pitchArea = area.removeFromLeft(pitchW);
        area.removeFromLeft(12);
        jogWheel.setBounds(area);
        if (videoPlayer != nullptr)
        {
            videoPlayer->setBounds(area);
            // P76: en ONDA el video (badge rojo YouTube + volumen verde) no se
            // muestra: el espacio es para las ondas de precisión.
            videoPlayer->setVisible(isVideoMode && !ondaMode);
        }
        refreshJogWheelVisibility();
    }
    else
    {
        // Deck 2: columna fija (SYNC/KEY/GRID) a la derecha; el fader ya
        // tiene su propia columna a todo el alto en el borde izquierdo (P61).
        pitchArea = area.removeFromRight(pitchW);
        area.removeFromRight(12);
        jogWheel.setBounds(area);
        if (videoPlayer != nullptr)
        {
            videoPlayer->setBounds(area);
            // P76: en ONDA el video (badge rojo YouTube + volumen verde) no se
            // muestra: el espacio es para las ondas de precisión.
            videoPlayer->setVisible(isVideoMode && !ondaMode);
        }
        refreshJogWheelVisibility();
    }

    // Layout Pitch Area (SYNC se va a la barra de transporte en modo ONDA)
    if (!ondaMode)
    {
        syncButton.setBounds(pitchArea.removeFromTop(22).reduced(4, 0));
        pitchArea.removeFromTop(4);
    }
    // P73: en ONDA estos tres controles bajan a su propia fila bajo la barra
    // de transporte; en 2 decks siguen apilados aquí en la columna lateral.
    if (!ondaMode)
    {
        keyLockButton.setBounds(pitchArea.removeFromTop(22).reduced(4, 0));
        pitchArea.removeFromTop(4);
        // P20: Key Shift — [▼][valor][▲] bajo el KEY
        auto ksRow = pitchArea.removeFromTop(22);
        keyShiftDownButton.setBounds(ksRow.removeFromLeft(20).reduced(2, 0));
        keyShiftUpButton.setBounds(ksRow.removeFromRight(20).reduced(2, 0));
        keyShiftLabel.setBounds(ksRow);
        pitchArea.removeFromTop(4);
        // P74: celda estrecha (58 px) en el modo clásico → texto corto.
        gridButton.setText(LanguageManager::trUtf8("GRID", "GRID"));
        gridButton.setBounds(pitchArea.removeFromTop(22).reduced(4, 0));
        pitchArea.removeFromTop(4);
    }

    // P57: todo el grupo del fader viaja junto en modo ONDA: indicador de
    // BPM/Δ%, botones de pitch bend y el slider. En 2 decks sigue en pitchArea.
    auto faderGroup = ondaMode ? pitchFaderArea : pitchArea;
    pitchBpmLabel.setBounds(faderGroup.removeFromTop(16));
    pitchDeltaLabel.setBounds(faderGroup.removeFromTop(14));
    faderGroup.removeFromTop(4);

    auto bendArea = faderGroup.removeFromBottom(22).reduced(2, 0);
    pitchBendDownButton.setBounds(bendArea.removeFromLeft(24));
    pitchBendUpButton.setBounds(bendArea.removeFromRight(24));

    faderGroup.removeFromBottom(4);
    pitchSlider.setBounds(faderGroup);
}
