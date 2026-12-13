#pragma once

#include <juce_gui_basics/juce_gui_basics.h>
#include "../audio/DeckPlayer.h"

class SectionPanelComponent : public juce::Component,
                              public juce::SettableTooltipClient
{
public:
    explicit SectionPanelComponent(DeckPlayer& player);
    bool refresh(bool localAudio = true);
    void paint(juce::Graphics& g) override;
    void resized() override;

private:
    DeckPlayer& deck;
    juce::Label currentLabel, nextLabel;
    juce::Colour colour;
};
