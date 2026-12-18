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
}