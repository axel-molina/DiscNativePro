#pragma once

#include <juce_gui_basics/juce_gui_basics.h>
#include "../audio/AudioEngine.h"
#include "VerticalWaveform.h"
#include "DjKnob.h"
#include "VuMeter.h"
#include "DjLookAndFeel.h"

class CenterColumnComponent : public juce::Component,
                              public juce::Timer
{
public:
    CenterColumnComponent(AudioEngine& engine);
    ~CenterColumnComponent() override;

    void paint(juce::Graphics& g) override;
    void resized() override;
    void timerCallback() override;

    // P52/P53: en modo ONDA la onda vertical se cambia por los dos faders de
    // volumen; el resto del mixer (knobs, medidor, crossfader, tempo blend)
    // sigue igual.
    void setOndaMode(bool active);

private:
    void syncTempoBlendState();
    void updateTempoBlendAppearance(bool active);
    juce::String buildTempoBlendTooltip() const;

    AudioEngine& audioEngine;
    DjMixer& mixer;

    // Top section: Master, Meter, Phones + loudness readout
    DjKnob masterKnob { "MASTER", juce::Colour::fromRGB(156, 163, 175) };
    VuMeter masterMeter;
    DjKnob phonesKnob { "PHONES", juce::Colour::fromRGB(156, 163, 175) };
    juce::Label loudnessLabel;

    // Middle section: Dual Vertical Waveform
    VerticalWaveform verticalWaveform;

    // Bottom section: Crossfader Controls
    juce::Label deck1Label;
    juce::TextButton curveButton       { "SMOOTH" };
    juce::TextButton tempoBlendButton  { "TEMPO BLEND" };
    juce::Label deck2Label;
    juce::Slider crossfader;
    DjLookAndFeel djLookAndFeel;

    // P53/P54: faders de bandeja y sus vumetros reubicados en el hueco de la
    // onda (modo ONDA).
    juce::Slider ondaFader1;
    juce::Slider ondaFader2;
    VuMeter ondaMeter1;
    VuMeter ondaMeter2;
    bool ondaMode { false };

    int tempoBlendSignature = -1;

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR(CenterColumnComponent)
};
