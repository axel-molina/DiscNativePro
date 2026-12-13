#pragma once

#include "TrackSection.h"
#include <juce_audio_formats/juce_audio_formats.h>
#include <functional>

class SectionAnalyzer
{
public:
    static constexpr int version = 1;

    // Estimación energética offline: asume 4/4, no detecta voces ni downbeats reales.
    static std::vector<TrackSection> analyze(juce::AudioFormatReader* reader, double bpm,
                                            double firstBeatOffset,
                                            const std::function<bool()>& shouldCancel = {});
};
