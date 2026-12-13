#pragma once

#include "../audio/AudioEngine.h"
#include "../midi/MidiManager.h"
#include "TopBarComponent.h"
#include "DeckComponent.h"
#include "MixerComponent.h"
#include "LibraryComponent.h"
#include "FxPanelComponent.h"
#include "SamplerPanelComponent.h"
#include "ScrollingWaveform.h"
#include "../services/UpdateService.h"
#include "../services/QrCodeDjService.h"
#include <juce_gui_basics/juce_gui_basics.h>
#include <memory>

class WelcomeModalComponent;
class UpdateNotificationComponent;
class QrCodeDjNotificationComponent;

class MainComponent : public juce::Component,
                      public juce::DragAndDropContainer,
                      public juce::Timer
{
public:
    MainComponent();
    ~MainComponent() override;

    void paint(juce::Graphics&) override;
    void resized() override;
    void timerCallback() override;

    // Keyboard DJ shortcuts
    bool keyPressed(const juce::KeyPress& key) override;

private:
    AudioEngine audioEngine;
    MidiManager midiManager;

    // UI Structure matching DiscPro
    TopBarComponent topBar;
    FxPanelComponent fxPanel;
    SamplerPanelComponent samplerPanel;
    DeckComponent deck1;
    DeckComponent deck2;
    MixerComponent mixer;
    LibraryComponent library;
    ScrollingWaveform precisionWaves; // P48: vista ONDA (oculta por defecto)
    int wavesHeight { 0 }; // P76: alto de la franja ONDA, calculado una vez en resized()

    bool isFxPanelVisible { true };
    bool isSamplerPanelVisible { false };
    bool isWavesViewVisible { false };

    // P82: instantánea del dispositivo de audio antes de seguir a una controladora.
    juce::String audioDeviceBeforeController;
    double audioRateBeforeController { 44100.0 };
    int audioBufferBeforeController { 512 };

    juce::Component::SafePointer<juce::DialogWindow> settingsWindow;
    juce::Component::SafePointer<juce::DialogWindow> gridWindow; // P16: editor de beat grid
    juce::Component::SafePointer<juce::DialogWindow> welcomeWindow; // P36: aviso de bienvenida
    std::unique_ptr<juce::TooltipWindow> tooltipWindow;

    // Automix orchestration state
    std::vector<TrackItem> automixPlaylist;
    int automixCurrentIndex { -1 };
    bool automixActive { false };
    int automixActiveDeck { 0 };
    bool automixTransitioning { false };
    bool smartAutomixBusy { false };
    float automixCrossfaderTarget { 0.0f };
    float automixCrossfaderStep { 0.0f };

    void toggleSamplerPanel(); // P78: alterna el panel de samplers (top bar + MIDI)
    void updateAudioOutputForController(); // P82: salida de audio según controladora MIDI conectada
    void startAutomix(const std::vector<TrackItem>& tracks);
    void stopAutomix();
    void automixAdvance();
    void startSmartAutomix();
    void openSettings(int targetTab = 0);
    void openGridEditor(int deckIndex);
    // P45 (Notion #21): editor de beat grid sobre cualquier DeckPlayer
    // (bandeja real o deck de previsualización del motor).
    void openGridEditorWindow(DeckPlayer& deck, int deckNumber,
                              std::function<void()> extraCleanup);
    void showWelcomeDialog();

    // Update notification (GitHub Releases, once per launch)
    std::unique_ptr<UpdateNotificationComponent> updateNotification;
    void scheduleUpdateCheck();
    // QRCodeDj: notificación de pedidos + integración biblioteca/playlist/AutoMix.
    std::unique_ptr<QrCodeDjNotificationComponent> qrNotification;
    void handleQrCodeDjEvent(const QrCodeDjService::Event& ev);
    // Pantalla completa por modo kiosco: mismo camino para F11 y para el boton.
    void toggleFullScreenMode();
    void parentHierarchyChanged() override;

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR(MainComponent)
};
