#include "QrCodeDjNotificationComponent.h"

#include "AppFonts.h"
#include "UiPalette.h"
#include "UiTypeScale.h"

QrCodeDjNotificationComponent::QrCodeDjNotificationComponent()
{
    setVisible(false);
    setInterceptsMouseClicks(true, true);
    setMouseClickGrabsKeyboardFocus(false);

    titleLabel.setFont(juce::Font(juce::FontOptions(AppFonts::sansBold()).withHeight(UiType::heading)));
    detailLabel.setFont(juce::Font(juce::FontOptions(AppFonts::sansRegular()).withHeight(UiType::body)));
    for (auto* label : { &titleLabel, &detailLabel })
    {
        label->setBorderSize(juce::BorderSize<int>(0));
        label->setColour(juce::Label::textColourId, juce::Colour::fromRGB(200, 205, 215));
        addAndMakeVisible(*label);
    }
    titleLabel.setColour(juce::Label::textColourId, juce::Colours::white);

    closeButton.setCornerRadius(6.0f);
    closeButton.setFontSize(20.0f);
    closeButton.setWantsKeyboardFocus(true);
    closeButton.setCustomColours(juce::Colour::fromRGB(24, 26, 34),
                                 juce::Colour::fromRGB(200, 205, 215),
                                 UiPalette::accentBright,
                                 juce::Colour::fromRGB(24, 26, 34));
    closeButton.setText(juce::String::fromUTF8("\u00d7"));
    closeButton.setTooltip(LanguageManager::trUtf8("Cerrar", "Close"));
    closeButton.onClick = [this] { dismiss(); };
    addAndMakeVisible(closeButton);

    LanguageManager::getInstance().addListener(this);
}

QrCodeDjNotificationComponent::~QrCodeDjNotificationComponent()
{
    LanguageManager::getInstance().removeListener(this);
    stopTimer();
}

void QrCodeDjNotificationComponent::showStatus(const juce::String& title,
                                               const juce::String& detail,
                                               int progressValue)
{
    tokenRejected = false;
    present(title, detail, progressValue);
}

void QrCodeDjNotificationComponent::showTrackReady(const juce::String& title, const juce::String& artist)
{
    tokenRejected = false;
    present(LanguageManager::trUtf8("Pedido listo", "Request ready"),
            title + (artist.isNotEmpty() ? " " + juce::String::fromUTF8("\u2014") + " " + artist
                                         : juce::String()),
            -1);
}

void QrCodeDjNotificationComponent::showFailure(const juce::String& title, const juce::String& error)
{
    tokenRejected = false;
    present(LanguageManager::trUtf8("Pedido no disponible", "Request unavailable"),
            title + (error.isNotEmpty() ? ": " + error : juce::String()), -1);
}

void QrCodeDjNotificationComponent::showTokenRejected()
{
    tokenRejected = true;
    languageChanged();
    setVisible(true);
    toFront(false);
    visibleTicks = autoHideTicks * 2; // este aviso queda 12 s
    if (!isTimerRunning())
        startTimer(100);
}

void QrCodeDjNotificationComponent::dismiss()
{
    stopTimer();
    setVisible(false);
}

void QrCodeDjNotificationComponent::paint(juce::Graphics& g)
{
    auto bounds = getLocalBounds().toFloat().reduced(0.5f);
    g.setColour(juce::Colour::fromRGB(24, 26, 34));
    g.fillRoundedRectangle(bounds, 10.0f);
    g.setColour(UiPalette::accent.withAlpha(0.55f));
    g.drawRoundedRectangle(bounds, 10.0f, 1.0f);

    if (progress >= 0 && progress <= 100 && !progressBounds.isEmpty())
    {
        g.setColour(juce::Colour::fromRGB(38, 42, 54));
        g.fillRoundedRectangle(progressBounds.toFloat(), 3.0f);
        auto fill = progressBounds.toFloat();
        fill = fill.withWidth(fill.getWidth() * static_cast<float>(progress) / 100.0f);
        g.setColour(UiPalette::accentBright);
        g.fillRoundedRectangle(fill, 3.0f);
    }
}

void QrCodeDjNotificationComponent::resized()
{
    titleLabel.setBounds(18, 14, getWidth() - 64, 20);
    closeButton.setBounds(getWidth() - 40, 8, 30, 30);
    detailLabel.setBounds(18, 38, getWidth() - 36, 20);
    progressBounds = juce::Rectangle<int>(18, getHeight() - 12, getWidth() - 36, 6);
}

bool QrCodeDjNotificationComponent::keyPressed(const juce::KeyPress& key)
{
    if (key != juce::KeyPress::escapeKey)
        return false;
    dismiss();
    return true;
}

void QrCodeDjNotificationComponent::timerCallback()
{
    if (progress >= 0 && progress <= 100)
    {
        // Durante la descarga la tarjeta queda visible; el contador solo
        // corre en estados terminales (added/failed) y token rechazado.
        visibleTicks = autoHideTicks;
        return;
    }
    if (--visibleTicks <= 0)
    {
        stopTimer();
        setVisible(false);
    }
}

void QrCodeDjNotificationComponent::languageChanged()
{
    closeButton.setTooltip(LanguageManager::trUtf8("Cerrar", "Close"));
    if (tokenRejected)
        updateTexts();
}

void QrCodeDjNotificationComponent::present(const juce::String& title,
                                            const juce::String& detail,
                                            int progressValue)
{
    currentTitle = title;
    currentDetail = detail;
    progress = progressValue;
    updateTexts();
    setVisible(true);
    toFront(false);
    visibleTicks = autoHideTicks;
    if (!isTimerRunning())
        startTimer(100);
}

void QrCodeDjNotificationComponent::updateTexts()
{
    if (tokenRejected)
    {
        titleLabel.setText(LanguageManager::trUtf8("QRCodeDj desconectado", "QRCodeDj disconnected"),
                           juce::dontSendNotification);
        detailLabel.setText(LanguageManager::trUtf8(
                                "El token fue revocado o es inválido. Revisalo en Ajustes.",
                                "The token was revoked or is invalid. Check it in Settings."),
                            juce::dontSendNotification);
        progress = -1;
        return;
    }
    titleLabel.setText(currentTitle, juce::dontSendNotification);
    detailLabel.setText(currentDetail, juce::dontSendNotification);
}
