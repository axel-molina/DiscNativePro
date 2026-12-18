#pragma once

#include <juce_audio_formats/juce_audio_formats.h>

struct BeatAnalysisResult
{
    double bpm { 0.0 };
    double offset { 0.0 };
    double beatInterval { 0.0 };
};

class BeatDetector
{
public:
    static BeatAnalysisResult analyze(juce::AudioFormatReader* reader, const juce::File* file = nullptr);
};
