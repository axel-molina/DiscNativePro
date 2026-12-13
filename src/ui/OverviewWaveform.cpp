#include "OverviewWaveform.h"
#include "../services/WaveformTheme.h"
#include "UiPalette.h"

OverviewWaveform::OverviewWaveform(DeckPlayer& player, juce::Colour deckAccent, int deckIndex)
    : deck(player), accent(deckAccent), deckIdx(deckIndex)
{
    setMouseCursor(juce::MouseCursor::PointingHandCursor);
}

OverviewWaveform::~OverviewWaveform()
{
}

void OverviewWaveform::seekToMouse(float mouseX)
{
    if (getWidth() <= 0)
        return;

    float norm = juce::jlimit(0.0f, 1.0f, mouseX / (float)getWidth());
    if (isVideoProgressActive())
    {
        if (onVideoSeek)
            onVideoSeek((double)norm * videoDur);
        repaint();
        return;
    }

    double dur = deck.getLengthInSeconds();
    if (dur > 0.0)
    {
        deck.setPosition((double)norm * dur);
        repaint();
    }
}

void OverviewWaveform::mouseDown(const juce::MouseEvent& e)
{
    seekToMouse(e.position.x);
}

void OverviewWaveform::mouseDrag(const juce::MouseEvent& e)
{
    seekToMouse(e.position.x);
}

void OverviewWaveform::updateWaveform()
{
    repaint();
}

void OverviewWaveform::paint(juce::Graphics& g)
{
    auto bounds = getLocalBounds().toFloat();
    float width = bounds.getWidth();
    float height = bounds.getHeight();
    float halfHeight = height * 0.5f;

    // Background #111317
    g.setColour(juce::Colour::fromRGB(17, 19, 23));
    g.fillRoundedRectangle(bounds, 3.0f);

    g.setColour(juce::Colour::fromRGB(36, 40, 50));
    g.drawRoundedRectangle(bounds, 3.0f, 1.0f);

    // Center baseline
    g.setColour(juce::Colour::fromRGB(35, 39, 48));
    g.drawHorizontalLine((int)halfHeight, bounds.getX(), bounds.getRight());

    double dur = deck.getLengthInSeconds();
    if ((!deck.isLoaded() || dur <= 0.0) && !isVideoProgressActive())
    {
        return;
    }

    if (isVideoProgressActive())
    {
        // Barra de progreso plana para video YouTube (sin picos locales):
        // tramo reproducido en acento tenue + aguja.
        float playedX = (float)(videoPos / videoDur) * width;
        g.setColour(accent.withAlpha(0.35f));
        g.fillRoundedRectangle(0.0f, 0.0f, playedX, height, 3.0f);
        g.setColour(juce::Colour::fromRGB(255, 51, 75).withAlpha(0.4f));
        g.drawLine(playedX, 0.0f, playedX, height, 4.0f);
        g.setColour(juce::Colour::fromRGB(255, 51, 75));
        g.drawLine(playedX, 0.0f, playedX, height, 1.5f);
        return;
    }

    const double position = deck.getPosition();
    for (const auto& section : deck.getSections())
    {
        const float left = static_cast<float>(section.startSec / dur) * width;
        const float right = static_cast<float>(section.endSec / dur) * width;
        const bool active = position >= section.startSec && position < section.endSec;
        g.setColour(sectionColour(section.type).withAlpha(active ? 0.22f : 0.12f));
        g.fillRect(left, 1.0f, right - left, height - 2.0f);
        g.setColour(sectionColour(section.type).withAlpha(0.7f));
        g.fillRect(left, 1.0f, right - left, 2.0f);
    }

    const auto& low = deck.getPeaksLow();
    const auto& mid = deck.getPeaksMid();
    const auto& high = deck.getPeaksHigh();

    if (!low.empty())
    {
        size_t numPeaks = low.size();

        for (int x = 0; x < (int)width; ++x)
        {
            size_t idx = static_cast<size_t>((float)x / width * (float)numPeaks);
            if (idx >= numPeaks) idx = numPeaks - 1;

            float lAmp = low[idx] * halfHeight;
            float mAmp = mid[idx] * halfHeight;
            float hAmp = high[idx] * halfHeight;

            // 1. Low frequency bass base (tema de esta bandeja)
            g.setColour(WaveformTheme::low(deckIdx));
            g.fillRect((float)x, halfHeight - lAmp * 0.8f, 1.0f, lAmp * 1.6f);

            // 2. Mid frequency vocals/leads (tema de esta bandeja)
            g.setColour(WaveformTheme::mid(deckIdx));
            g.fillRect((float)x, halfHeight - mAmp * 0.9f, 1.0f, mAmp * 1.8f);

            // 3. High frequency transients (tema de esta bandeja)
            g.setColour(WaveformTheme::high(deckIdx));
            g.fillRect((float)x, halfHeight - hAmp, 1.0f, hAmp * 2.0f);
        }
    }

    // Active Loop Region
    if (deck.isLooping())
    {
        float loopStartX = (float)(deck.getLoopStart() / dur) * width;
        float loopWidthX = (float)(deck.getLoopLength() / dur) * width;

        g.setColour(juce::Colour::fromRGB(37, 99, 235).withAlpha(0.35f));
        g.fillRect(loopStartX, 0.0f, loopWidthX, height);
        g.setColour(UiPalette::accentBright);
        g.drawRect(loopStartX, 0.0f, loopWidthX, height, 1.0f);
    }

    // Hot Cue Markers (F1: paleta por índice, la misma que los pads)
    for (int i = 0; i < DeckPlayer::numHotCues; ++i)
    {
        if (deck.hasHotCue(i))
        {
            float cueX = (float)(deck.getHotCue(i) / dur) * width;
            g.setColour(DeckPlayer::hotCueColour(i));
            g.drawVerticalLine((int)cueX, 0.0f, height);

            // Cue flag marker
            juce::Path flag;
            flag.startNewSubPath(cueX, 0.0f);
            flag.lineTo(cueX + 8.0f, 0.0f);
            flag.lineTo(cueX, 7.0f);
            flag.closeSubPath();
            g.fillPath(flag);
        }
    }

    // Playhead Needle
    double currentPos = deck.getPosition();
    float needleX = (float)(currentPos / dur) * width;

    // Darkened played portion
    g.setColour(juce::Colours::black.withAlpha(0.25f));
    g.fillRect(0.0f, 0.0f, needleX, height);

    // Glowing needle line
    g.setColour(juce::Colour::fromRGB(255, 51, 75).withAlpha(0.4f));
    g.drawLine(needleX, 0.0f, needleX, height, 4.0f);

    g.setColour(juce::Colour::fromRGB(255, 51, 75));
    g.drawLine(needleX, 0.0f, needleX, height, 1.5f);
}
