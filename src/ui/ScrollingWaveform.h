#pragma once

#include <juce_gui_basics/juce_gui_basics.h>
#include "../audio/DeckPlayer.h"
#include <cmath>

// P48 (Precision Waves): ondas horizontales full-width estilo VDJ/rekordbox
// para beatmatch manual. Deck 1 arriba, Deck 2 abajo, aguja fija al centro.
// Ambas lanes comparten pixelsPerSecond: esa escala comun es lo que permite
// ver los beats alinearse o derivar entre tracks.
class ScrollingWaveform : public juce::Component,
                          public juce::Timer
{
public:
    ScrollingWaveform(DeckPlayer& deck1Player, DeckPlayer& deck2Player);
    ~ScrollingWaveform() override;

    void paint(juce::Graphics& g) override;
    void resized() override;
    void timerCallback() override;
    void visibilityChanged() override;

    // Clic = seek al instante bajo el puntero (mitad superior = Deck 1,
    // inferior = Deck 2); arrastre horizontal = mover la posicion de ese
    // deck; rueda = zoom compartido (espejo de VerticalWaveform, eje X).
    void mouseDown(const juce::MouseEvent& e) override;
    void mouseDrag(const juce::MouseEvent& e) override;
    void mouseWheelMove(const juce::MouseEvent& e, const juce::MouseWheelDetails& wheel) override;

private:
    void drawDeckWaveform(juce::Graphics& g, DeckPlayer& player,
                          juce::Rectangle<float> area, int deckIndex, bool invert);
    void drawPhaseIndicator(juce::Graphics& g, juce::Rectangle<float> bounds);
    DeckPlayer& deckForY(float y) const;
    double timeAtX(const DeckPlayer& player, float x) const;
    void applyDragPosition(const juce::MouseEvent& e);

    DeckPlayer& deck1;
    DeckPlayer& deck2;

    int dragDeck { -1 };            // -1 = sin arrastre, 0 = Deck 1, 1 = Deck 2
    double dragAnchorPos { 0.0 };
    float dragAnchorX { 0.0f };
    float pixelsPerSecond { 90.0f }; // zoom compartido (20..300)
    bool zoomInitialised { false };
    double lastPos1 { -1.0 };
    double lastPos2 { -1.0 };

    // Mismo criterio que VerticalWaveform (P40): repintar al cambiar el loop
    // aunque el transporte este parado.
    struct LoopState
    {
        bool   active { false };
        double start  { -1.0 };
        double length { -1.0 };

        bool differsFrom(const DeckPlayer& d) const
        {
            return active != d.isLooping()
                || std::abs(start  - d.getLoopStart())  > 1e-6
                || std::abs(length - d.getLoopLength()) > 1e-6;
        }
    };

    LoopState lastLoop1;
    LoopState lastLoop2;

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR(ScrollingWaveform)
};