#include "SilenceDetector.h"

#include <cmath>

namespace
{
    constexpr float kSilenceThreshold = 0.001f; // -60 dB (mismo valor que Mixxx)
    constexpr int kBlock = 16384;
}

SilenceDetector::Result SilenceDetector::analyze (juce::AudioFormatReader& reader)
{
    Result r;
    const double fs = reader.sampleRate;
    const juce::int64 total = reader.lengthInSamples;
    if (fs <= 0.0 || total <= 0)
        return r;

    const int numCh = juce::jmin (2, (int) reader.numChannels);
    if (numCh <= 0)
        return r;

    juce::AudioBuffer<float> buf (numCh, kBlock);
    juce::int64 firstFrame = -1;
    juce::int64 lastFrame = -1;

    for (juce::int64 pos = 0; pos < total; pos += kBlock)
    {
        const int frames = (int) juce::jmin<juce::int64> ((juce::int64) kBlock, total - pos);
        buf.clear();
        reader.read (&buf, 0, frames, pos, true, true);

        for (int i = 0; i < frames; ++i)
        {
            bool loud = false;
            for (int ch = 0; ch < numCh; ++ch)
            {
                if (std::abs (buf.getReadPointer (ch)[i]) >= kSilenceThreshold)
                {
                    loud = true;
                    break;
                }
            }
            if (loud)
            {
                if (firstFrame < 0) firstFrame = pos + i;
                lastFrame = pos + i + 1;
            }
        }
    }

    if (firstFrame < 0)
    {
        r.firstSoundSecs = 0.0;
        r.lastSoundSecs = (double) total / fs;
        r.valid = false; // pista entera en silencio
        return r;
    }

    r.firstSoundSecs = (double) firstFrame / fs;
    r.lastSoundSecs = (double) lastFrame / fs;
    r.valid = true;
    return r;
}