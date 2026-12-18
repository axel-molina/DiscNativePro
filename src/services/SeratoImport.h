#pragma once

#include <juce_core/juce_core.h>
#include <array>
#include <vector>

// Importacion de datos de Serato: hot cues y loops del tag "Serato Markers2"
// (GEOB del ID3v2) y beatgrid de "Serato BeatGrid". Formatos adaptados de
// Mixxx (GPL-2.0-or-later):
//   src/track/serato/markers2.cpp  (CUE, LOOP, etiqueta, color y magia LOOP)
//   src/track/serato/beatgrid.cpp  (version 0x0100, markers y BPM final)
namespace SeratoImport
{
    struct MarkerData
    {
        std::array<double, 8> cueSeconds {};
        std::array<juce::String, 8> cueLabels;
        std::array<int, 8> cueColors {};     // 0xRRGGBB (0 = sin color)

        struct Loop
        {
            int index { 0 };
            double startSecs { 0.0 };
            double endSecs { 0.0 };
            juce::String label;
        };
        std::vector<Loop> loops;
    };

    // Lee el GEOB "Serato Markers2": cues (posicion, etiqueta, color) y loops.
    bool readMarkers (const juce::File& file, MarkerData& out);
    // Envoltorio: solo las posiciones de los cues (segundos, huecos 0..7).
    bool readHotCues (const juce::File& file, std::array<double, 8>& cueSeconds);

    // Beatgrid de Serato (GEOB "Serato BeatGrid", binario):
    //   u16 version (0x0100), u32 numMarkers, (numMarkers-1) x {f32 posSecs,
    //   u32 beatsTillNext}, y marker final {f32 posSecs, f32 bpm}.
    bool readBeatGrid (const juce::File& file, double& bpm, double& firstBeatSecs);
}