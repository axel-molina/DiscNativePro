#pragma once

#include <juce_audio_formats/juce_audio_formats.h>

// Deteccion de silencio al principio y al final de la pista, adaptada de Mixxx
// (GPL-2.0-or-later, src/analyzer/analyzersilence.cpp): se considera silencio
// todo lo que no llega a 0.001 de amplitud (-60 dB).
namespace SilenceDetector
{
    struct Result
    {
        double firstSoundSecs { 0.0 };
        double lastSoundSecs { 0.0 };
        bool valid { false };
    };

    // No modifica la posicion del lector: lee con posicion explicita.
    Result analyze (juce::AudioFormatReader& reader);
}