#pragma once

#include <juce_audio_formats/juce_audio_formats.h>

// Sonoridad integrada segun ITU-R BS.1770 / EBU R128 y ganancia ReplayGain 2
// (referencia -18 LUFS), con filtro K y compuertas absoluta (-70 LUFS) y
// relativa (-10 LU). Inspirado en el analizador de ganancia de Mixxx
// (src/analyzer/analyzergain.cpp), pero calculado en JUCE.
namespace ReplayGain
{
    struct Result
    {
        double integratedLufs { 0.0 };
        double gainDb { 0.0 };
        bool valid { false };
    };

    // Lee la pista completa con posicion explicita (no altera el lector).
    Result analyze (juce::AudioFormatReader& reader);
}