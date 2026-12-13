#include "SectionPanelComponent.h"
#include "../services/LanguageManager.h"

SectionPanelComponent::SectionPanelComponent(DeckPlayer& player) : deck(player)
{
    currentLabel.setFont(juce::FontOptions(11.0f, juce::Font::bold));
    nextLabel.setFont(juce::FontOptions(10.0f));
    currentLabel.setJustificationType(juce::Justification::centredLeft);
    nextLabel.setJustificationType(juce::Justification::centredRight);
    addAndMakeVisible(currentLabel);
    addAndMakeVisible(nextLabel);
    setVisible(false);
}

bool SectionPanelComponent::refresh(bool localAudio)
{
    const double position = deck.getPosition();
    const int index = deck.sectionIndexAt(position);
    const bool visible = localAudio && deck.isLoaded() && deck.hasSections() && index >= 0;
    const bool changed = visible != isVisible();
    setVisible(visible);
    if (!visible) return changed;
    const auto& sections = deck.getSections();
    const auto& section = sections[static_cast<size_t>(index)];
    const bool spanish = LanguageManager::getInstance().isSpanish();
    const int bars = deck.getSectionBarsRemaining(position);
    currentLabel.setText(sectionName(section.type, spanish) + juce::String::fromUTF8(" · ") + juce::String(bars)
                         + LanguageManager::trUtf8(bars == 1 ? " compás" : " compases", bars == 1 ? " bar" : " bars"),
                         juce::dontSendNotification);
    nextLabel.setText(static_cast<size_t>(index + 1) < sections.size()
                         ? juce::String::fromUTF8("→ ") + sectionName(sections[static_cast<size_t>(index + 1)].type, spanish)
                         : juce::String{}, juce::dontSendNotification);
    const auto nextColour = sectionColour(section.type);
    if (colour != nextColour)
    {
        colour = nextColour;
        repaint();
    }
    currentLabel.setColour(juce::Label::textColourId, colour);
    nextLabel.setColour(juce::Label::textColourId, juce::Colours::white.withAlpha(0.6f));
    const auto tooltip = LanguageManager::trUtf8("Secciones estimadas por energía; compases en 4/4. No detecta voces.",
                                                "Energy-based section estimates; bars in 4/4. Does not detect vocals.");
    setTooltip(tooltip);
    currentLabel.setTooltip(tooltip);
    nextLabel.setTooltip(tooltip);
    return changed;
}

void SectionPanelComponent::resized()
{
    auto area = getLocalBounds().reduced(4, 0);
    currentLabel.setBounds(area.removeFromLeft(area.getWidth() * 2 / 3));
    nextLabel.setBounds(area);
}

void SectionPanelComponent::paint(juce::Graphics& g)
{
    g.setColour(colour.withAlpha(0.07f));
    g.fillRoundedRectangle(getLocalBounds().toFloat(), 3.0f);
    g.setColour(colour.withAlpha(0.35f));
    g.drawRoundedRectangle(getLocalBounds().toFloat().reduced(0.5f), 3.0f, 1.0f);
}
