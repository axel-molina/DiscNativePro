#pragma once

#include <juce_core/juce_core.h>
#include <juce_graphics/juce_graphics.h>
#include <algorithm>
#include <cmath>
#include <vector>

enum class SectionType { Intro, Groove, Verse, Chorus, Buildup, Drop, Bridge, Outro };

struct TrackSection
{
    double startSec { 0.0 };
    double endSec { 0.0 };
    SectionType type { SectionType::Groove };
    int bars { 0 };
};

inline juce::String sectionName(SectionType type, bool spanish)
{
    static constexpr const char* es[] = { "INTRO", "GROOVE", "VERSO", "ESTRIBILLO",
                                         "SUBIDA", "DROP", "PUENTE", "OUTRO" };
    static constexpr const char* en[] = { "INTRO", "GROOVE", "VERSE", "CHORUS",
                                         "BUILDUP", "DROP", "BRIDGE", "OUTRO" };
    return spanish ? es[static_cast<int>(type)] : en[static_cast<int>(type)];
}

inline juce::Colour sectionColour(SectionType type)
{
    static constexpr juce::uint32 colours[] = { 0xff60a5fa, 0xff2dd4bf, 0xffa78bfa, 0xfff472b6,
                                               0xfffbbf24, 0xfffb7185, 0xff94a3b8, 0xff38bdf8 };
    return juce::Colour(colours[static_cast<int>(type)]);
}

inline juce::String sectionStructureSignature(const std::vector<TrackSection>& sections)
{
    static constexpr const char* codes[] = { "I", "G", "V", "C", "B", "D", "P", "O" };
    juce::String result;
    for (const auto& section : sections)
    {
        if (result.isNotEmpty()) result += "-";
        result += juce::String(codes[static_cast<int>(section.type)]) + juce::String(section.bars);
    }
    return result;
}

inline int sectionIndexAt(const std::vector<TrackSection>& sections, double seconds)
{
    if (sections.empty() || !std::isfinite(seconds)
        || seconds < sections.front().startSec || seconds > sections.back().endSec)
        return -1;
    const auto it = std::upper_bound(sections.begin(), sections.end(), seconds,
                                    [](double sec, const TrackSection& section) { return sec < section.startSec; });
    return static_cast<int>(std::distance(sections.begin(), it)) - 1;
}

inline int sectionBarsRemaining(const TrackSection& section, double seconds, double bpm)
{
    if (!std::isfinite(bpm) || bpm <= 0.0 || !std::isfinite(seconds)) return 0;
    return static_cast<int>(std::ceil(std::max(0.0, section.endSec - seconds) * bpm / 240.0 - 1e-9));
}

inline bool validTrackSections(const std::vector<TrackSection>& sections, double duration)
{
    if (sections.empty() || sections.size() > 14 || !std::isfinite(duration) || duration <= 0.0)
        return false;
    double previousEnd = 0.0;
    for (const auto& section : sections)
    {
        const auto type = static_cast<int>(section.type);
        if (!std::isfinite(section.startSec) || !std::isfinite(section.endSec)
            || std::abs(section.startSec - previousEnd) > 1e-4
            || section.endSec <= section.startSec || section.endSec > duration + 1e-4
            || type < 0 || type > static_cast<int>(SectionType::Outro) || section.bars < 0)
            return false;
        previousEnd = section.endSec;
    }
    return std::abs(previousEnd - duration) < 1e-4;
}
