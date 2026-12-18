#pragma once

#include <juce_core/juce_core.h>
#include <array>

// Importacion de hot cues desde los tags de Serato "Serato Markers2" (frame
// GEOB del ID3v2 en MP3/AIFF). Formato adaptado de Mixxx (GPL-2.0-or-later):
//   src/track/serato/markers2.cpp  (SeratoMarkers2CueEntry / parseCommon)
namespace SeratoImport
{
    // Devuelve true si la pista tiene al menos un cue de Serato y rellena
    // cueSeconds (segundos; indice = slot de Serato 0..7).
    bool readHotCues (const juce::File& file, std::array<double, 8>& cueSeconds);

    // Beatgrid de Serato (GEOB "Serato BeatGrid", binario):
    //   u16 version (0x0100), u32 numMarkers, (numMarkers-1) x {f32 posSecs,
    //   u32 beatsTillNext}, y marker final {f32 posSecs, f32 bpm}.
    // Devuelve true y el BPM y la posicion del primer beat (segundos).
    bool readBeatGrid (const juce::File& file, double& bpm, double& firstBeatSecs);
}