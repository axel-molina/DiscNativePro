#include "QrCodeDjHistoryComponent.h"

#include "../services/LanguageManager.h"
#include "AppFonts.h"
#include "UiPalette.h"
#include "UiTypeScale.h"

namespace
{
constexpr int rowHeight = 30;

juce::String stateText(const QrCodeDjService::HistoryEntry& e)
{
    if (e.state == "queued")
        return LanguageManager::trUtf8("En cola", "Queued");
    if (e.state == "searching")
        return LanguageManager::trUtf8("Buscando…", "Searching…");
    if (e.state == "downloading")
        return LanguageManager::trUtf8("Descargando", "Downloading")
               + (e.progress >= 0 ? " " + juce::String(e.progress) + " %" : juce::String());
    if (e.state == "added")
        return LanguageManager::trUtf8("Lista", "Ready");
    if (e.state == "failed")
        return LanguageManager::trUtf8("No disponible", "Unavailable")
               + (e.error.isNotEmpty() ? ": " + e.error : juce::String());
    return e.state;
}
} // namespace

QrCodeDjHistoryComponent::QrCodeDjHistoryComponent()
{
    refresh();
}

void QrCodeDjHistoryComponent::refresh()
{
    entries = QrCodeDjService::getInstance().getHistory();
    repaint();
}

void QrCodeDjHistoryComponent::paint(juce::Graphics& g)
{
    auto bounds = getLocalBounds().toFloat().reduced(0.5f);
    g.setColour(juce::Colour::fromRGB(17, 19, 26));
    g.fillRoundedRectangle(bounds, 8.0f);
    g.setColour(UiPalette::accent.withAlpha(0.35f));
    g.drawRoundedRectangle(bounds, 8.0f, 1.0f);

    if (entries.empty())
    {
        g.setColour(juce::Colour::fromRGB(120, 128, 145));
        g.setFont(juce::Font(juce::FontOptions(AppFonts::sansRegular()).withHeight(UiType::caption)));
        g.drawText(LanguageManager::trUtf8("Todavía no hubo pedidos en esta sesión.",
                                           "No requests in this session yet."),
                   getLocalBounds().reduced(14, 0), juce::Justification::centred);
        return;
    }

    const int visibleRows = juce::jmin(static_cast<int>(entries.size()), getHeight() / rowHeight);
    auto area = getLocalBounds().reduced(14, 8);
    for (int i = 0; i < visibleRows; ++i)
    {
        const auto& e = entries[static_cast<size_t>(i)];
        const auto rowFull = area.removeFromTop(rowHeight);
        auto row = rowFull;

        g.setFont(juce::Font(juce::FontOptions(AppFonts::sansBold()).withHeight(UiType::caption)));
        g.setColour(juce::Colours::white);
        juce::String titleLine = e.time + "  " + e.title;
        if (e.artist.isNotEmpty())
            titleLine += juce::String::fromUTF8(" — ") + e.artist;
        g.drawText(titleLine, row.removeFromTop(16), juce::Justification::left, true);

        const juce::Colour stateColour = e.state == "failed"
                                             ? juce::Colour::fromRGB(248, 113, 113)
                                             : (e.state == "added"
                                                    ? juce::Colour::fromRGB(74, 222, 128)
                                                    : juce::Colour::fromRGB(160, 168, 185));
        g.setFont(juce::Font(juce::FontOptions(AppFonts::sansRegular()).withHeight(UiType::caption)));
        g.setColour(stateColour);
        g.drawText(stateText(e), row, juce::Justification::left, true);

        if (e.state == "downloading" && e.progress >= 0 && e.progress <= 100)
        {
            auto bar = rowFull.withHeight(3).withY(rowFull.getBottom() - 3);
            g.setColour(juce::Colour::fromRGB(38, 42, 54));
            g.fillRoundedRectangle(bar.toFloat(), 1.5f);
            auto fill = bar.toFloat();
            fill = fill.withWidth(fill.getWidth() * static_cast<float>(e.progress) / 100.0f);
            g.setColour(UiPalette::accentBright);
            g.fillRoundedRectangle(fill, 1.5f);
        }
    }
}
