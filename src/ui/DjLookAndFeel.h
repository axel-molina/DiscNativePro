#pragma once

#include <juce_gui_basics/juce_gui_basics.h>
#include "AppLookAndFeel.h"

class DjLookAndFeel : public AppLookAndFeel
{
public:
    DjLookAndFeel();
    ~DjLookAndFeel() override;

    juce::Slider::SliderLayout getSliderLayout(juce::Slider& slider) override;

    void drawLinearSlider(juce::Graphics& g, int x, int y, int width, int height,
                          float sliderPos, float minSliderPos, float maxSliderPos,
                          juce::Slider::SliderStyle style, juce::Slider& slider) override;

    void drawRotarySlider(juce::Graphics& g, int x, int y, int width, int height,
                          float sliderPosProportional, float rotaryStartAngle,
                          float rotaryEndAngle, juce::Slider& slider) override;

    void drawButtonBackground(juce::Graphics& g, juce::Button& button,
                              const juce::Colour& backgroundColour,
                              bool shouldDrawButtonAsHighlighted,
                              bool shouldDrawButtonAsDown) override;

    void drawTableHeaderBackground(juce::Graphics& g, juce::TableHeaderComponent& header) override;

    void drawTableHeaderColumn(juce::Graphics& g, juce::TableHeaderComponent& header,
                               const juce::String& columnName, int columnId,
                               int width, int height,
                               bool isMouseOver, bool isMouseDown, int columnFlags) override;

    void setHoveredBoundaryColumn(int columnId) noexcept { hoveredBoundaryColumn = columnId; }

private:
    int hoveredBoundaryColumn { -1 };
};
