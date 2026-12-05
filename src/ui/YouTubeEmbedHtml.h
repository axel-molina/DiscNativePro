#pragma once

#include <juce_core/juce_core.h>

juce::String buildYouTubeEmbedHtml(const juce::String& videoId, bool autoplay,
                                  const juce::String& originHost, int generation);
