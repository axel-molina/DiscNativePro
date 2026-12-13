#pragma once

#include <juce_gui_basics/juce_gui_basics.h>
#include "../audio/DeckFxChain.h"
#include "DjButton.h"
#include <functional>

class FxSlotComponent : public juce::Component
{
public:
    FxSlotComponent(FxSlot& fxSlot);
    ~FxSlotComponent() override = default;

    void paint(juce::Graphics& g) override;
    void resized() override;

    void updateUiFromSlot();

    // F9: avisa al panel para persistir el macro de filtro en settings.json.
    std::function<void()> onMacroChanged;

private:
    FxSlot& slot;

    // Top row: Effect selection
    DjButton prevBtn;
    DjButton fxNameBtn;
    DjButton nextBtn;

    // Bottom row: Controls
    DjButton onBtn;
    DjButton filtBtn;            // F9: enlaza el filtro del canal como macro
    juce::Slider modDepthSlider; // F9: profundidad del macro (visible al activar FILT)
    DjButton paramBtn;
    juce::Label dryLabel;
    juce::Slider wetDrySlider;
    juce::Label wetLabel;

    void showFxMenu();
    void cycleEffect(int delta);
    void cycleParam();
    juce::String getParamText() const;

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR(FxSlotComponent)
};
