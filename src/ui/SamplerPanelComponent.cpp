#include "SamplerPanelComponent.h"
#include "UiPalette.h"
#include <cmath>

SamplerPanelComponent::SamplerPanelComponent(SamplerBank& bank,
                                             juce::AudioFormatManager& formatManager,
                                             std::function<double()> sampleRateProvider)
    : sampler(bank), formats(formatManager), getSampleRate(std::move(sampleRateProvider))
{
    titleLabel.setText("SAMPLER", juce::dontSendNotification);
    titleLabel.setFont(juce::FontOptions(13.0f, juce::Font::bold));
    titleLabel.setColour(juce::Label::textColourId, juce::Colour::fromRGB(148, 163, 184));
    titleLabel.setJustificationType(juce::Justification::centred);
    addAndMakeVisible(titleLabel);

    stopAllBtn.setText("STOP");
    stopAllBtn.setFontSize(8.5f);
    stopAllBtn.setCornerRadius(3.0f);
    stopAllBtn.setCustomColours(juce::Colour::fromRGB(18, 20, 28),
                                juce::Colour::fromRGB(100, 116, 139),
                                juce::Colours::transparentBlack,
                                juce::Colours::transparentBlack);
    stopAllBtn.onClick = [this]() { sampler.stopAll(); };
    stopAllBtn.setTooltip(LanguageManager::trUtf8("Detiene todos los samples a la vez", "Stop all samples at once"));
    addAndMakeVisible(stopAllBtn);

    volKnob.setRange(0.0, 1.5, 0.01);
    volKnob.setValue(sampler.getMasterVolume(), juce::dontSendNotification);
    volKnob.onValueChange = [this]() {
        sampler.setMasterVolume((float)volKnob.getValue());
    };
    addAndMakeVisible(volKnob);

    for (int i = 0; i < SamplerBank::numSlots; ++i)
    {
        pads[i].setFontSize(9.0f);
        pads[i].setCornerRadius(3.0f);
        pads[i].onClick = [this, i]() {
            if (sampler.isLoaded(i))
                sampler.trigger(i);
            else
                chooseSampleFor(i);
        };
        pads[i].addMouseListener(this, false);
        addAndMakeVisible(pads[i]);
    }

    LanguageManager::getInstance().addListener(this);
    refreshLanguage();
    refreshAllPads();
    startTimerHz(4);
}

SamplerPanelComponent::~SamplerPanelComponent()
{
    stopTimer();
    LanguageManager::getInstance().removeListener(this);
}

void SamplerPanelComponent::languageChanged()
{
    refreshLanguage();
    refreshAllPads();
}

void SamplerPanelComponent::timerCallback()
{
    for (size_t deck = 0; deck < lastTempoKnown.size(); ++deck)
    {
        const bool known = sampler.hasTempo((int)deck * 4);
        if (known != lastTempoKnown[deck])
        {
            lastTempoKnown[deck] = known;
            for (int pad = (int)deck * 4; pad < (int)deck * 4 + 4; ++pad)
                refreshPad(pad);
        }
    }
}

void SamplerPanelComponent::refreshLanguage()
{
    stopAllBtn.setText(LanguageManager::trUtf8("STOP", "STOP"));
    repaint();
}

void SamplerPanelComponent::refreshPad(int index)
{
    if (index < 0 || index >= SamplerBank::numSlots)
        return;
    auto& btn = pads[index];
    if (sampler.isLoaded(index))
    {
        const juce::String name = sampler.getName(index);
        btn.setText(juce::String(index + 1) + " " + name.substring(0, 12));
        const bool loop = sampler.isLooping(index);
        const double interval = sampler.getLoopInterval(index);
        const juce::String beats = interval < 1.0 ? "1/2" : juce::String((int)interval);
        juce::String tooltip = name + " (" + juce::String(sampler.getDurationSeconds(index), 1) + "s)"
            + LanguageManager::trUtf8(" - Bandeja ", " - Deck ") + juce::String(index / 4 + 1);
        if (loop)
        {
            tooltip += LanguageManager::trUtf8(" - LOOP SINCRONIZADO: ", " - SYNC LOOP: ")
                + beats + (interval < 2.0 ? " beat" : " beats");
            if (!sampler.hasTempo(index))
                tooltip += LanguageManager::trUtf8(" - ESPERANDO BPM", " - WAITING FOR BPM");
        }
        btn.setTooltip(tooltip);
        if (loop)
            btn.setCustomColours(juce::Colour::fromRGB(20, 40, 35),
                                 juce::Colour::fromRGB(52, 211, 153),
                                 juce::Colour::fromRGB(52, 211, 153).brighter(),
                                 juce::Colour::fromRGB(52, 211, 153).withAlpha(0.5f));
        else
            btn.setCustomColours(juce::Colour::fromRGB(30, 41, 59),
                                 juce::Colours::white,
                                 UiPalette::accentBright,
                                 UiPalette::accent.withAlpha(0.5f));
    }
    else
    {
        btn.setText(juce::String(index + 1) + " +");
        btn.setTooltip(LanguageManager::trUtf8("Vacío: click para cargar sample",
                                               "Empty: click to load sample"));
        btn.setCustomColours(juce::Colour::fromRGB(18, 20, 28),
                             juce::Colour::fromRGB(100, 116, 139),
                             juce::Colours::transparentBlack,
                             juce::Colours::transparentBlack);
    }
}

void SamplerPanelComponent::refreshAllPads()
{
    for (int i = 0; i < SamplerBank::numSlots; ++i)
        refreshPad(i);
}

void SamplerPanelComponent::chooseSampleFor(int index)
{
    pendingSlot = index;
    fileChooser = std::make_unique<juce::FileChooser>(
        LanguageManager::trUtf8("Cargar sample...", "Load sample..."),
        juce::File::getSpecialLocation(juce::File::userMusicDirectory),
        "*.wav;*.mp3;*.flac;*.aiff;*.aif;*.m4a;*.ogg");
    auto flags = juce::FileBrowserComponent::openMode | juce::FileBrowserComponent::canSelectFiles;
    fileChooser->launchAsync(flags, [this](const juce::FileChooser& fc) {
        auto file = fc.getResult();
        int slot = pendingSlot;
        pendingSlot = -1;
        if (file.existsAsFile() && slot >= 0)
        {
            double sr = getSampleRate ? getSampleRate() : 48000.0;
            if (sampler.loadSlot(slot, file, formats, sr))
                refreshPad(slot);
        }
    });
}

void SamplerPanelComponent::showPadMenu(int index)
{
    juce::PopupMenu menu;
    if (sampler.isLoaded(index))
    {
        menu.addItem(1, LanguageManager::trUtf8("Disparar", "Trigger"));
        menu.addItem(2, LanguageManager::trUtf8("Descargar sample", "Unload sample"));
        menu.addSeparator();
        menu.addSectionHeader(LanguageManager::trUtf8("Bandeja ", "Deck ") + juce::String(index / 4 + 1));
        menu.addItem(4, LanguageManager::trUtf8("Loop sincronizado", "Sync loop"),
                     true, sampler.isLooping(index));
        juce::PopupMenu intervals;
        for (size_t i = 0; i < SamplerBank::loopIntervals.size(); ++i)
        {
            const double beats = SamplerBank::loopIntervals[i];
            const juce::String label = beats < 1.0 ? "1/2 beat"
                : juce::String((int)beats) + (beats < 2.0 ? " beat" : " beats");
            intervals.addItem(10 + (int)i, label, true,
                              std::abs(sampler.getLoopInterval(index) - beats) < 1.0e-9);
        }
        menu.addSubMenu(LanguageManager::trUtf8("Repetir cada", "Repeat every"), intervals);
        menu.addItem(3, LanguageManager::trUtf8("Cargar otro...", "Load another..."));
    }
    else
    {
        menu.addItem(3, LanguageManager::trUtf8("Cargar sample...", "Load sample..."));
    }
    menu.showMenuAsync(juce::PopupMenu::Options().withTargetComponent(&pads[index]),
                       [safeThis = juce::Component::SafePointer<SamplerPanelComponent>(this), index](int result) {
        if (safeThis == nullptr)
            return;
        auto& panel = *safeThis;
        if (result == 1)
            panel.sampler.trigger(index);
        else if (result == 2)
        {
            panel.sampler.unloadSlot(index);
            panel.refreshPad(index);
        }
        else if (result == 3)
            panel.chooseSampleFor(index);
        else if (result == 4)
        {
            panel.sampler.setLooping(index, !panel.sampler.isLooping(index));
            panel.refreshPad(index);
        }
        else if (result >= 10 && result < 10 + (int)SamplerBank::loopIntervals.size())
        {
            panel.sampler.setLoopInterval(index, SamplerBank::loopIntervals[(size_t)(result - 10)]);
            panel.refreshPad(index);
        }
    });
}

void SamplerPanelComponent::mouseDown(const juce::MouseEvent& e)
{
    if (!e.mods.isRightButtonDown() && !e.mods.isCtrlDown())
        return;
    for (int i = 0; i < SamplerBank::numSlots; ++i)
    {
        if (e.eventComponent == &pads[i])
        {
            showPadMenu(i);
            return;
        }
    }
}

void SamplerPanelComponent::paint(juce::Graphics& g)
{
    auto bounds = getLocalBounds().toFloat();
    g.setColour(juce::Colour::fromRGB(12, 14, 19));
    g.fillRoundedRectangle(bounds, 3.0f);
    g.setColour(juce::Colour::fromRGB(26, 30, 42));
    g.drawRoundedRectangle(bounds, 3.0f, 1.0f);
}

void SamplerPanelComponent::resized()
{
    auto area = getLocalBounds().reduced(5, 3);

    // Bloque izquierdo: título + stop + volumen
    auto leftArea = area.removeFromLeft(120);
    titleLabel.setBounds(leftArea.removeFromTop(18));
    auto ctrlRow = leftArea;
    stopAllBtn.setBounds(ctrlRow.removeFromLeft(56).reduced(0, 6));
    ctrlRow.removeFromLeft(4);
    volKnob.setBounds(ctrlRow);

    area.removeFromLeft(6);

    // 8 pads repartidos
    int gap = 4;
    int padW = (area.getWidth() - gap * (SamplerBank::numSlots - 1)) / SamplerBank::numSlots;
    for (int i = 0; i < SamplerBank::numSlots; ++i)
    {
        pads[i].setBounds(area.removeFromLeft(padW));
        if (i < SamplerBank::numSlots - 1)
            area.removeFromLeft(gap);
    }
}
