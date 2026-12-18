#pragma once

#include <juce_audio_formats/juce_audio_formats.h>

// Analisis combinado en un solo recorrido del audio:
//  - deteccion de silencio al inicio/fin (umbral -60 dB, como Mixxx analyzersilence.cpp)
//  - sonoridad integrada ITU-R BS.1770 / EBU R128 para ReplayGain 2 (objetivo -18 LUFS,
//    compuertas absoluta -70 LUFS y relativa -10 LU).
// Inspirado en Mixxx (GPL-2.0-or-later): src/analyzer/analyzersilence.cpp y
// src/analyzer/analyzergain.cpp. Los coeficientes de K-weighting se calculan
// para la frecuencia de muestreo del lector (no se fija 48 kHz).
namespace AudioMeta
{
    struct Result
    {
        double silenceStart { 0.0 };
        double silenceEnd { 0.0 };
        double integratedLufs { 0.0 };
        double gainDb { 0.0 };
        bool silenceValid { false }; // false = pista entera en silencio
        bool gainValid { false };
    };

    // No altera la posicion del lector: lee con posicion explicita.
    Result analyze (juce::AudioFormatReader& reader);
}