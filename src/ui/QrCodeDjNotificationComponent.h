#pragma once

#include <juce_gui_basics/juce_gui_basics.h>

#include "../services/LanguageManager.h"
#include "DjButton.h"
#include "UiPalette.h"

// Tarjeta inferior derecha que refleja el estado de un pedido QRCodeDj:
// progreso de búsqueda/descarga, confirmación de pista lista y errores.
// Se oculta sola a los pocos segundos; MainComponent le reenvía los eventos
// del servicio (que llegan siempre en el hilo de mensajes).

class QrCodeDjNotificationComponent final : public juce::Component,
                                            private juce::Timer,
                                            private LanguageManager::Listener
{
public:
    QrCodeDjNotificationComponent();
    ~QrCodeDjNotificationComponent() override;

    // progress: 0–100 o -1 sin barra.
    void showStatus(const juce::String& title, const juce::String& detail, int progress);
    void showTrackReady(const juce::String& title, const juce::String& artist);
    void showFailure(const juce::String& title, const juce::String& error);
    void showTokenRejected();
    void dismiss();

    void paint(juce::Graphics& g) override;
    void resized() override;
    bool keyPressed(const juce::KeyPress& key) override;

private:
    void timerCallback() override;
    void languageChanged() override;

    void present(const juce::String& title, const juce::String& detail, int progress);
    void updateTexts();

    juce::Label titleLabel, detailLabel;

    class CloseButton final : public DjButton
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
    CloseButton closeButton;

    juce::String currentTitle, currentDetail;
    int progress { -1 };
    int visibleTicks { 0 };
    bool tokenRejected { false };
    juce::Rectangle<int> progressBounds;

    static constexpr int autoHideTicks = 60; // 6 s a 10 Hz
};
