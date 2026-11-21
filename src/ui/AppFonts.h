#pragma once

#include <juce_graphics/juce_graphics.h>

// P37: tipografía unificada embebida (Sora + JetBrains Mono), idéntica en
// macOS, Windows y Linux. Las caras viven como estáticos tras initialise().
// P67: shutdown() las libera antes del teardown estático de exit() (en macOS
// CoreTextTypeface::getRegistered() ya no existe en ese punto → SIGABRT).
namespace AppFonts
{
    void initialise();
    void shutdown();

    juce::Typeface::Ptr sansRegular();
    juce::Typeface::Ptr sansBold();
    juce::Typeface::Ptr monoRegular();
    juce::Typeface::Ptr monoBold();
}