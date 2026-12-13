#include "ScrollingWaveform.h"
#include "../services/WaveformTheme.h"
#include "../services/LanguageManager.h"
#include "UiPalette.h"
#include <algorithm>
#include <cmath>

ScrollingWaveform::ScrollingWaveform(DeckPlayer& d1, DeckPlayer& d2)
    : deck1(d1), deck2(d2)
{
    setMouseCursor(juce::MouseCursor::LeftRightResizeCursor);
    // P72: arrancar siempre (mismo criterio que VerticalWaveform).
    startTimerHz(60);
}

ScrollingWaveform::~ScrollingWaveform()
{
    stopTimer();
}

void ScrollingWaveform::visibilityChanged()
{
    // El timer de 60 Hz solo corre con la vista visible: en la vista clasica
    // este componente no gasta CPU.
    if (isVisible())
    {
        lastPos1 = -1.0;
        lastPos2 = -1.0;
        startTimerHz(60);
        repaint();
    }
    else
    {
        stopTimer();
    }
}

void ScrollingWaveform::resized()
{
    if (!zoomInitialised && getWidth() > 0)
    {
        // Ventana por defecto ~8 s de track visible.
        pixelsPerSecond = juce::jlimit(20.0f, 300.0f, (float)getWidth() / 8.0f);
        zoomInitialised = true;
    }
}

void ScrollingWaveform::timerCallback()
{
    prunePendingBadges();
    const double p1 = deck1.getPosition();
    const double p2 = deck2.getPosition();
    // Repinta tambien con el transporte parado: un seek en pausa mueve la
    // aguja sin que ningun deck este sonando (patron VerticalWaveform/P40).
    if (deck1.isPlaying() || deck2.isPlaying()
        || std::abs(p1 - lastPos1) > 1e-4
        || std::abs(p2 - lastPos2) > 1e-4
        || lastLoop1.differsFrom(deck1)
        || lastLoop2.differsFrom(deck2)
        || lastSections1 != deck1.getSectionRevision() || lastSections2 != deck2.getSectionRevision()
        || lastPeaks1 != deck1.getPeaksLow().size() || lastPeaks2 != deck2.getPeaksLow().size()
        || lastVocal1 != deck1.getVocalActivity().size() || lastVocal2 != deck2.getVocalActivity().size())
    {
        lastPos1 = p1;
        lastPos2 = p2;
        lastSections1 = deck1.getSectionRevision();
        lastSections2 = deck2.getSectionRevision();
        lastPeaks1 = deck1.getPeaksLow().size();
        lastPeaks2 = deck2.getPeaksLow().size();
        lastVocal1 = deck1.getVocalActivity().size();
        lastVocal2 = deck2.getVocalActivity().size();
        lastLoop1 = { deck1.isLooping(), deck1.getLoopStart(), deck1.getLoopLength() };
        lastLoop2 = { deck2.isLooping(), deck2.getLoopStart(), deck2.getLoopLength() };
        repaint();
    }
}

DeckPlayer& ScrollingWaveform::deckForY(float y) const
{
    return y < (float)getHeight() * 0.5f ? deck1 : deck2;
}

void ScrollingWaveform::prunePendingBadges()
{
    const size_t before = pendingBadges.size();
    pendingBadges.erase(std::remove_if(pendingBadges.begin(), pendingBadges.end(),
                                       [this](const PendingBadge& b)
                                       {
                                           auto& d = (b.deck == 0) ? deck1 : deck2;
                                           return !d.isLoaded() || d.getPosition() >= b.startSec - 0.05;
                                       }),
                        pendingBadges.end());
    if (pendingBadges.size() != before)
        repaint();
}

void ScrollingWaveform::applyDragPosition(const juce::MouseEvent& e)
{
    auto& d = (dragDeck == 0) ? deck1 : deck2;
    const double dur = d.getLengthInSeconds();
    if (dur <= 0.0)
        return;

    const double delta = (double)(dragAnchorX - e.position.x) / (double)pixelsPerSecond;
    d.setPosition(juce::jlimit(0.0, dur, dragAnchorPos + delta));
    // F7: el seek manual invalida la cola pre-cargada de ese deck.
    pendingBadges.erase(std::remove_if(pendingBadges.begin(), pendingBadges.end(),
                                       [this](const PendingBadge& b) { return b.deck == dragDeck; }),
                        pendingBadges.end());
    repaint();
}

void ScrollingWaveform::mouseDown(const juce::MouseEvent& e)
{
    auto& d = deckForY(e.position.y);
    if (!d.isLoaded() || d.getLengthInSeconds() <= 0.0)
    {
        dragDeck = -1;
        return;
    }

    // F7: Cmd/Ctrl+clic pre-carga un salto al inicio de la sección bajo el
    // cursor; no mueve la aguja ni inicia arrastre.
    if (e.mods.isCommandDown() || e.mods.isCtrlDown())
    {
        dragDeck = -1;
        if (!d.hasSections())
            return;
        const float centerX = std::floor((float)getWidth() * 0.5f);
        const double tapped = d.getPosition() + (double)(e.position.x - centerX) / (double)pixelsPerSecond;
        const int index = d.sectionIndexAt(tapped);
        if (index < 0)
            return;
        const auto& section = d.getSections()[static_cast<size_t>(index)];
        DeckPlayer::PendingAction action;
        action.type = DeckPlayer::PendingAction::Type::JumpSection;
        action.targetSec = section.startSec;
        action.endSec = section.endSec;
        if (!d.enqueuePendingAction(action))
            return;
        pendingBadges.push_back({ (&d == &deck1) ? 0 : 1, index,
                                  section.startSec, section.endSec, action.order });
        repaint();
        return;
    }

    dragDeck = (&d == &deck1) ? 0 : 1;
    // P50: el clic suelto NO reubica la aguja. El ancla es la posición actual;
    // solo mouseDrag desplaza la onda, de forma relativa al arrastre.
    dragAnchorPos = d.getPosition();
    dragAnchorX = e.position.x;
}

void ScrollingWaveform::mouseDrag(const juce::MouseEvent& e)
{
    if (dragDeck < 0)
        return;
    applyDragPosition(e);
}

void ScrollingWaveform::mouseUp(const juce::MouseEvent& e)
{
    const int which = dragDeck;
    dragDeck = -1;

    // F5: solo un tap (sin arrastre) y con secciones listas. Salta al inicio de
    // la sección bajo el cursor; el resto de taps no mueven la aguja (P50).
    if (which < 0 || !e.mouseWasClicked())
        return;

    auto& d = (which == 0) ? deck1 : deck2;
    if (!d.isLoaded() || !d.hasSections())
        return;

    const float centerX = std::floor((float)getWidth() * 0.5f);
    const double tapped = d.getPosition() + (double)(e.position.x - centerX) / (double)pixelsPerSecond;
    const int index = d.sectionIndexAt(tapped);
    if (index < 0)
        return;

    d.setPosition(d.getSections()[static_cast<size_t>(index)].startSec);
    pendingBadges.erase(std::remove_if(pendingBadges.begin(), pendingBadges.end(),
                                       [which](const PendingBadge& b) { return b.deck == which; }),
                        pendingBadges.end());
    repaint();
}

void ScrollingWaveform::mouseWheelMove(const juce::MouseEvent&, const juce::MouseWheelDetails& wheel)
{
    // Zoom continuo alrededor de la aguja (centro), compartido por ambas
    // lanes. Solo en memoria, por sesion (igual que VerticalWaveform).
    const float factor = std::pow(2.0f, wheel.deltaY * 2.0f);
    const float nuevo = juce::jlimit(20.0f, 300.0f, pixelsPerSecond * factor);
    if (std::abs(nuevo - pixelsPerSecond) < 0.01f)
        return;
    pixelsPerSecond = nuevo;
    repaint();
}

void ScrollingWaveform::drawDeckWaveform(juce::Graphics& g, DeckPlayer& player,
                                         juce::Rectangle<float> area, int deckIndex, bool invert)
{
    g.setColour(juce::Colour::fromRGB(14, 15, 19));
    g.fillRect(area);

    const double totalDur = player.getLengthInSeconds();
    if (!player.isLoaded() || totalDur <= 0.0)
        return;

    const auto& low = player.getPeaksLow();
    const auto& mid = player.getPeaksMid();
    const auto& high = player.getPeaksHigh();
    if (low.empty())
        return;

    const size_t numPeaks = low.size();
    const float width = area.getWidth();
    const float height = area.getHeight();
    const float centerX = std::floor(area.getCentreX());
    const float baselineY = invert ? area.getY() : area.getBottom();
    const double currentPos = player.getPosition();

    // Grid REAL del archivo: la posicion y los picos estan en tiempo-archivo,
    // asi que el intervalo usa originalBpm (sin pitch), igual que
    // getBeatPhase(). getBpm() solo entra como fallback.
    double bpm = player.getOriginalBpm();
    if (bpm <= 20.0) bpm = player.getBpm();
    if (bpm <= 20.0) bpm = 124.0;
    const double beatInterval = 60.0 / bpm;
    const double firstBeatOffset = player.getFirstBeatOffset();

    const double minVisibleTime = currentPos - (double)centerX / (double)pixelsPerSecond;
    const double maxVisibleTime = currentPos + (double)(width - centerX) / (double)pixelsPerSecond;
    const int firstBeat = static_cast<int>(std::floor((minVisibleTime - firstBeatOffset) / beatInterval));
    const int lastBeat  = static_cast<int>(std::ceil((maxVisibleTime - firstBeatOffset) / beatInterval));

    for (const auto& section : player.getSections())
    {
        const float left = juce::jmax(area.getX(), centerX + static_cast<float>((section.startSec - currentPos) * pixelsPerSecond));
        const float right = juce::jmin(area.getRight(), centerX + static_cast<float>((section.endSec - currentPos) * pixelsPerSecond));
        if (right <= left) continue;
        const bool active = currentPos >= section.startSec && currentPos < section.endSec;
        const auto colour = sectionColour(section.type);
        g.setColour(colour.withAlpha(active ? 0.14f : 0.08f));
        g.fillRect(left, area.getY(), right - left, height);
        g.setColour(colour.withAlpha(active ? 0.8f : 0.35f));
        g.drawRect(left, area.getY(), right - left, height, 1.0f);
    }

    // 1. Beatgrid detras de las ondas (estilo VDJ): downbeat brillante,
    // beats secundarios tenues. Los numeros van encima al final.
    for (int b = firstBeat; b <= lastBeat; ++b)
    {
        const double beatTime = firstBeatOffset + (double)b * beatInterval;
        const float x = centerX + (float)((beatTime - currentPos) * (double)pixelsPerSecond);
        if (x < area.getX() || x > area.getRight())
            continue;

        const bool isBar = (((b % 4) + 4) % 4) == 0;
        g.setColour(juce::Colours::white.withAlpha(isBar ? 0.40f : 0.10f));
        g.drawVerticalLine((int)x, area.getY(), area.getBottom());
    }

    // 2. Barras 3 bandas con indice fraccional + interpolacion (anti-peine,
    // patron VerticalWaveform). Orden: graves -> medios -> agudos.
    const float stepPixels = 2.0f;
    for (float x = area.getX(); x < area.getRight(); x += stepPixels)
    {
        const double trackTime = currentPos + (double)(x - centerX) / (double)pixelsPerSecond;
        if (trackTime < 0.0 || trackTime > totalDur)
            continue;

        const double fIdx = (trackTime / totalDur) * (double)numPeaks;
        size_t i0 = (size_t)fIdx;
        if (i0 >= numPeaks) i0 = numPeaks - 1;
        const size_t i1 = (i0 + 1 < numPeaks) ? i0 + 1 : i0;
        const float fr = (float)(fIdx - (double)i0);

        const float lowV  = low[i0]  + fr * (low[i1]  - low[i0]);
        const float midV  = mid[i0]  + fr * (mid[i1]  - mid[i0]);
        const float highV = high[i0] + fr * (high[i1] - high[i0]);

        const float dir = invert ? 1.0f : -1.0f;

        g.setColour(WaveformTheme::low(deckIndex));
        g.fillRect(x, baselineY, stepPixels, dir * lowV * height * 0.9f * 0.85f);

        g.setColour(WaveformTheme::mid(deckIndex));
        g.fillRect(x, baselineY, stepPixels, dir * midV * height * 0.9f * 0.75f);

        g.setColour(WaveformTheme::high(deckIndex));
        g.fillRect(x, baselineY, stepPixels, dir * highV * height * 0.9f * 0.65f);
    }

    // 3. Region de loop (P40): activo = relleno + bordes claros; definido
    // pero inactivo = solo bordes tenues. Mismo criterio que el overview.
    const double loopLength = player.getLoopLength();
    if (loopLength > 0.0)
    {
        const double loopStart = player.getLoopStart();
        const float xStart = centerX + (float)((loopStart - currentPos) * (double)pixelsPerSecond);
        const float xEnd   = centerX + (float)((loopStart + loopLength - currentPos) * (double)pixelsPerSecond);

        const float left  = juce::jmax(area.getX(), juce::jmin(xStart, xEnd));
        const float right = juce::jmin(area.getRight(), juce::jmax(xStart, xEnd));

        if (right > left)
        {
            const bool active = player.isLooping();
            g.setColour(juce::Colour::fromRGB(37, 99, 235).withAlpha(active ? 0.35f : 0.10f));
            g.fillRect(left, area.getY(), right - left, height);
            g.setColour(UiPalette::accent.withAlpha(active ? 1.0f : 0.40f));
            g.drawVerticalLine((int)left,  area.getY(), area.getBottom());
            g.drawVerticalLine((int)right, area.getY(), area.getBottom());
        }
    }

    // 4. Region ya reproducida (izquierda de la aguja): sombreado como el
    // overview para leer la direccion de un vistazo.
    g.setColour(juce::Colours::black.withAlpha(0.25f));
    g.fillRect(area.getX(), area.getY(), centerX - area.getX(), height);

    // 5. F3: actividad vocal. Linea fina en la banda interior de la lane (zona
    // casi vacia de barras), solo donde hay voz. Se agrupa en tramos contiguos:
    // un fillRect por tramo, no por pixel, para el repintado a 60 Hz.
    const auto& vocal = player.getVocalActivity();
    if (vocal.size() >= 2)
    {
        const int numVocal = (int)vocal.size();
        const float lineY = invert ? area.getBottom() - 30.0f : area.getY() + 18.0f;
        g.setColour(UiPalette::accent.withAlpha(0.85f));
        float runStart = -1.0f;
        for (float x = area.getX(); x < area.getRight(); x += stepPixels)
        {
            const double trackTime = currentPos + (double)(x - centerX) / (double)pixelsPerSecond;
            float v = 0.0f;
            if (trackTime >= 0.0 && trackTime <= totalDur)
            {
                const double fIdx = (trackTime / totalDur) * (double)numVocal;
                size_t i0 = (size_t)fIdx;
                if (i0 >= (size_t)numVocal) i0 = (size_t)numVocal - 1;
                const size_t i1 = (i0 + 1 < (size_t)numVocal) ? i0 + 1 : i0;
                const float fr = (float)(fIdx - (double)i0);
                v = vocal[i0] + fr * (vocal[i1] - vocal[i0]);
            }
            if (v > 0.25f)
            {
                if (runStart < 0.0f)
                    runStart = x;
            }
            else if (runStart >= 0.0f)
            {
                g.fillRect(runStart, lineY, x - runStart, 2.0f);
                runStart = -1.0f;
            }
        }
        if (runStart >= 0.0f)
            g.fillRect(runStart, lineY, area.getRight() - runStart, 2.0f);
    }

    g.setFont(juce::FontOptions(10.0f, juce::Font::bold));
    for (const auto& section : player.getSections())
    {
        const float left = juce::jmax(area.getX(), centerX + static_cast<float>((section.startSec - currentPos) * pixelsPerSecond));
        const float right = juce::jmin(area.getRight(), centerX + static_cast<float>((section.endSec - currentPos) * pixelsPerSecond));
        if (right - left < 78.0f) continue;
        g.setColour(sectionColour(section.type));
        const float y = invert ? area.getBottom() - 14.0f : area.getY() + 2.0f;
        g.drawText(sectionName(section.type, LanguageManager::getInstance().isSpanish()),
                   static_cast<int>(left) + 4, static_cast<int>(y), static_cast<int>(right - left) - 8, 12,
                   juce::Justification::centredLeft, true);
    }

    // 6. Numeros de compas sobre los downbeats (compas.beat, ej. 17.1),
    // pegados al borde exterior de cada lane.
    g.setFont(juce::FontOptions(10.0f, juce::Font::bold));
    g.setColour(juce::Colours::white.withAlpha(0.85f));
    const float textY = invert ? area.getY() + 2.0f : area.getBottom() - 13.0f;
    for (int b = firstBeat; b <= lastBeat; ++b)
    {
        if ((((b % 4) + 4) % 4) != 0)
            continue;

        const double beatTime = firstBeatOffset + (double)b * beatInterval;
        const float x = centerX + (float)((beatTime - currentPos) * (double)pixelsPerSecond);
        if (x < area.getX() || x > area.getRight() - 4.0f)
            continue;

        const int measureNum = (b >= 0 ? b : b - 3) / 4 + 1;
        g.drawText(juce::String(measureNum) + ".1",
                   (int)x + 3, (int)textY, 34, 12,
                   juce::Justification::centredLeft, false);
    }

    // 7. F7: badges numerados de saltos pre-cargados (Cmd/Ctrl+clic).
    for (const auto& badge : pendingBadges)
    {
        if (badge.deck != deckIndex)
            continue;
        const float x = centerX + (float)((badge.startSec - currentPos) * (double)pixelsPerSecond);
        if (x < area.getX() || x > area.getRight())
            continue;
        const float badgeY = area.getY() + 4.0f;
        g.setColour(UiPalette::accent);
        g.fillEllipse(x - 8.0f, badgeY, 16.0f, 16.0f);
        g.setColour(juce::Colours::white);
        g.setFont(juce::FontOptions(10.0f, juce::Font::bold));
        g.drawText(juce::String(badge.order), (int)(x - 8.0f), (int)badgeY, 16, 16,
                   juce::Justification::centred, false);
    }
}

void ScrollingWaveform::drawPhaseIndicator(juce::Graphics& g, juce::Rectangle<float> bounds)
{
    if (!deck1.isLoaded() || !deck2.isLoaded()
        || deck1.getLengthInSeconds() <= 0.0 || deck2.getLengthInSeconds() <= 0.0)
        return;

    // Desfase de fase envuelto a [-0.5, 0.5): 0 = beats alineados.
    double diff = deck1.getBeatPhase() - deck2.getBeatPhase();
    diff -= std::floor(diff + 0.5);

    const float meterW = 150.0f;
    const float meterH = 14.0f;
    const float centerX = std::floor(bounds.getCentreX());
    juce::Rectangle<float> meter(centerX - meterW * 0.5f, bounds.getY() + 3.0f, meterW, meterH);

    g.setFont(juce::FontOptions(9.0f, juce::Font::bold));
    g.setColour(juce::Colour::fromRGB(142, 149, 165));
    g.drawText(LanguageManager::trUtf8("FASE", "PHASE"),
               (int)(meter.getX() - 38.0f), (int)meter.getY(), 34, (int)meterH,
               juce::Justification::centredRight, false);

    g.setColour(juce::Colour::fromRGB(22, 24, 32).withAlpha(0.92f));
    g.fillRoundedRectangle(meter, 4.0f);
    g.setColour(juce::Colour::fromRGB(45, 50, 65));
    g.drawRoundedRectangle(meter, 4.0f, 1.0f);

    g.setColour(juce::Colours::white.withAlpha(0.35f));
    g.drawVerticalLine((int)centerX, meter.getY() + 2.0f, meter.getBottom() - 2.0f);

    const float markerX = juce::jlimit(meter.getX() + 4.0f, meter.getRight() - 4.0f,
                                       centerX + (float)diff * (meterW - 12.0f));
    const bool aligned = std::abs(diff) < 0.06;
    g.setColour(aligned ? juce::Colour::fromRGB(74, 222, 128)
                        : juce::Colour::fromRGB(245, 158, 11));
    g.fillRoundedRectangle(markerX - 2.0f, meter.getY() + 2.0f, 4.0f, meterH - 4.0f, 2.0f);
}

void ScrollingWaveform::paint(juce::Graphics& g)
{
    auto bounds = getLocalBounds().toFloat();
    const float halfH = std::floor(bounds.getHeight() * 0.5f);

    // Deck 1 (mitad superior, crece hacia abajo hacia el centro)
    drawDeckWaveform(g, deck1, bounds.removeFromTop(halfH), 0, true);

    // Deck 2 (mitad inferior, crece hacia arriba hacia el centro)
    drawDeckWaveform(g, deck2, bounds, 1, false);

    // Divisor central
    g.setColour(juce::Colour::fromRGB(36, 40, 52));
    g.drawHorizontalLine((int)halfH, 0.0f, (float)getWidth());

    // Aguja fija al centro (roja, con glow)
    const float centerX = std::floor(bounds.getCentreX());
    const float totalH = (float)getHeight();
    g.setColour(juce::Colour::fromRGB(255, 51, 75).withAlpha(0.35f));
    g.drawLine(centerX, 0.0f, centerX, totalH, 5.0f);
    g.setColour(juce::Colour::fromRGB(255, 51, 75));
    g.drawLine(centerX, 0.0f, centerX, totalH, 2.0f);

    // Badges de deck en el borde izquierdo de cada lane (mismos acentos que
    // las bandejas en MainComponent).
    g.setFont(juce::FontOptions(11.0f, juce::Font::bold));
    g.setColour(UiPalette::accentBright);
    g.drawText("1", 6, 4, 20, 14, juce::Justification::centredLeft, false);
    g.setColour(juce::Colour::fromRGB(148, 163, 184));
    g.drawText("2", 6, (int)halfH + 4, 20, 14, juce::Justification::centredLeft, false);

    drawPhaseIndicator(g, getLocalBounds().toFloat());
}