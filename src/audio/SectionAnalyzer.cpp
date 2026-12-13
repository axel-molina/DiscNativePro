#include "SectionAnalyzer.h"
#include <array>
#include <limits>

namespace
{
struct BeatEnergy
{
    double rms { 0.0 }, bass { 0.0 }, high { 0.0 };
};

BeatEnergy meanEnergy(const std::vector<BeatEnergy>& values, int begin, int end)
{
    BeatEnergy result;
    for (int i = begin; i < end; ++i)
    {
        const auto& value = values[static_cast<size_t>(i)];
        result.rms += value.rms;
        result.bass += value.bass;
        result.high += value.high;
    }
    const double count = static_cast<double>(std::max(1, end - begin));
    result.rms /= count;
    result.bass /= count;
    result.high /= count;
    return result;
}

struct Boundary
{
    int beat;
    double score;
};

struct Rise
{
    int start, end;
};
}

std::vector<TrackSection> SectionAnalyzer::analyze(juce::AudioFormatReader* reader, double bpm,
                                                 double firstBeatOffset,
                                                 const std::function<bool()>& shouldCancel)
{
    if (reader == nullptr || !std::isfinite(reader->sampleRate) || reader->sampleRate <= 0.0
        || reader->lengthInSamples <= 0 || reader->numChannels == 0
        || !std::isfinite(bpm) || bpm < 40.0 || bpm > 250.0
        || !std::isfinite(firstBeatOffset) || firstBeatOffset < 0.0)
        return {};
    const double duration = static_cast<double>(reader->lengthInSamples) / reader->sampleRate;
    const double interval = 60.0 / bpm;
    if (firstBeatOffset >= duration) return {};
    const double beatCount = std::ceil((duration - firstBeatOffset) / interval);
    if (beatCount > static_cast<double>(std::numeric_limits<int>::max())) return {};
    const int count = static_cast<int>(beatCount);
    const int windowSamples = std::max(1, static_cast<int>(interval * 0.8 * reader->sampleRate));
    const int channels = static_cast<int>(std::min(2u, reader->numChannels));
    juce::AudioBuffer<float> buffer(2, windowSamples);
    std::vector<BeatEnergy> raw(static_cast<size_t>(count));
    std::array<double, 2> lowState {}, highState {};
    const double lowCoeff = std::exp(-juce::MathConstants<double>::twoPi * 250.0 / reader->sampleRate);
    const double highCoeff = std::exp(-juce::MathConstants<double>::twoPi * 4000.0 / reader->sampleRate);
    const bool hasHighBand = reader->sampleRate > 8000.0;
    auto cancelled = [&shouldCancel] { return shouldCancel && shouldCancel(); };

    for (int beat = 0; beat < count; ++beat)
    {
        if (cancelled()) return {};
        const double seconds = firstBeatOffset + static_cast<double>(beat) * interval;
        const auto start = static_cast<juce::int64>(std::llround(seconds * reader->sampleRate));
        const int samples = static_cast<int>(std::min<juce::int64>(windowSamples, reader->lengthInSamples - start));
        if (samples <= 0) continue;
        if (!reader->read(&buffer, 0, samples, start, true, channels > 1)) return {};
        BeatEnergy value;
        for (int ch = 0; ch < channels; ++ch)
        {
            const float* data = buffer.getReadPointer(ch);
            auto& low = lowState[static_cast<size_t>(ch)];
            auto& highLow = highState[static_cast<size_t>(ch)];
            for (int sample = 0; sample < samples; ++sample)
            {
                const double input = data[sample];
                if (!std::isfinite(input)) return {};
                low = lowCoeff * low + (1.0 - lowCoeff) * input;
                highLow = highCoeff * highLow + (1.0 - highCoeff) * input;
                value.rms += input * input;
                value.bass += low * low;
                if (hasHighBand) value.high += (input - highLow) * (input - highLow);
            }
        }
        const double divisor = static_cast<double>(samples * channels);
        raw[static_cast<size_t>(beat)] = { std::sqrt(value.rms / divisor), std::sqrt(value.bass / divisor),
                                         std::sqrt(value.high / divisor) };
        if (cancelled()) return {};
    }

    const auto overall = meanEnergy(raw, 0, count);
    std::vector<BeatEnergy> smooth(static_cast<size_t>(count));
    double peak = 1e-9;
    for (int beat = 0; beat < count; ++beat)
    {
        smooth[static_cast<size_t>(beat)] = meanEnergy(raw, std::max(0, beat - 1), std::min(count, beat + 3));
        peak = std::max(peak, smooth[static_cast<size_t>(beat)].rms);
    }

    std::vector<Rise> rises;
    std::vector<Boundary> candidates;
    for (int i = 1; i < count;)
    {
        if (cancelled()) return {};
        const int start = i;
        int end = i, positive = 0, misses = 0;
        while (i < count)
        {
            const double delta = smooth[static_cast<size_t>(i)].rms - smooth[static_cast<size_t>(i - 1)].rms;
            if (delta > peak * 0.004)
            {
                ++positive;
                end = i;
                misses = 0;
            }
            else if (++misses > 2) break;
            ++i;
        }
        const double before = smooth[static_cast<size_t>(std::max(0, start - 1))].rms;
        const double after = smooth[static_cast<size_t>(end)].rms;
        if (end - start >= 7 && positive >= (end - start + 1) * 3 / 4
            && before > 1e-5 && after > before * 1.8)
        {
            int firstRise = -1, lastRise = -1;
            for (int b = std::max(1, start - 2); b <= std::min(count - 1, end + 2); ++b)
            {
                if (raw[static_cast<size_t>(b)].rms - raw[static_cast<size_t>(b - 1)].rms > peak * 0.01)
                {
                    if (firstRise < 0) firstRise = b;
                    lastRise = b;
                }
            }
            if (firstRise >= 0 && lastRise - firstRise >= 8)
            {
                rises.push_back({ firstRise, lastRise });
                candidates.push_back({ firstRise, 2.0 });
                candidates.push_back({ lastRise, 2.0 });
            }
        }
        i = std::max(i, start + 1);
    }

    std::vector<double> novelty(static_cast<size_t>(count));
    for (int b = 4; b < count - 4; ++b)
    {
        const auto left = meanEnergy(raw, b - 4, b);
        const auto right = meanEnergy(raw, b, b + 4);
        const double difference = std::abs(right.rms - left.rms);
        const double ratio = (std::max(left.rms, right.rms) + 1e-9) / (std::min(left.rms, right.rms) + 1e-9);
        if (ratio >= 1.4 && difference > std::max(1e-5, overall.rms * 0.12))
            novelty[static_cast<size_t>(b)] = (difference + std::abs(right.bass - left.bass) * 0.35) / peak;
    }
    for (int b = 4; b < count - 4; ++b)
    {
        const double score = novelty[static_cast<size_t>(b)];
        if (score <= 0.0 || score < novelty[static_cast<size_t>(b - 1)] || score <= novelty[static_cast<size_t>(b + 1)])
            continue;
        int refined = b;
        double best = 0.0;
        for (int j = std::max(1, b - 2); j <= std::min(count - 1, b + 2); ++j)
        {
            const double jump = std::abs(raw[static_cast<size_t>(j)].rms - raw[static_cast<size_t>(j - 1)].rms);
            if (jump > best) { best = jump; refined = j; }
        }
        if (std::any_of(rises.begin(), rises.end(), [refined](const Rise& rise)
                        { return refined >= rise.start - 2 && refined <= rise.end + 2; }))
            continue;
        candidates.push_back({ refined, score });
    }

    std::sort(candidates.begin(), candidates.end(), [](const Boundary& a, const Boundary& b)
    {
        if (a.score > b.score) return true;
        if (a.score < b.score) return false;
        return a.beat < b.beat;
    });
    std::vector<int> boundaries { 0, count };
    for (const auto& candidate : candidates)
    {
        if (boundaries.size() >= 15) break;
        if (std::all_of(boundaries.begin(), boundaries.end(), [&candidate](int b)
                        { return std::abs(b - candidate.beat) >= 8; }))
            boundaries.push_back(candidate.beat);
    }
    std::sort(boundaries.begin(), boundaries.end());

    std::vector<TrackSection> sections;
    for (size_t i = 1; i < boundaries.size(); ++i)
    {
        const int begin = boundaries[i - 1], end = boundaries[i];
        const auto energy = meanEnergy(raw, begin, end);
        SectionType type = SectionType::Groove;
        if (i == 1 && energy.rms < std::max(1e-5, overall.rms * 0.35)) type = SectionType::Intro;
        else if (i == boundaries.size() - 1 && energy.rms < overall.rms * 0.35) type = SectionType::Outro;
        else if (std::any_of(rises.begin(), rises.end(), [begin, end](const Rise& rise)
                            { return std::abs(begin - rise.start) <= 2 && std::abs(end - rise.end) <= 2; }))
            type = SectionType::Buildup;
        else if (energy.rms < overall.rms * 0.35) type = SectionType::Bridge;
        else if (energy.rms > overall.rms * 1.3) type = SectionType::Drop;
        else if (energy.high > energy.rms * 0.45)
            type = energy.rms > overall.rms * 1.1 ? SectionType::Chorus : SectionType::Verse;
        const double start = begin == 0 ? 0.0 : firstBeatOffset + static_cast<double>(begin) * interval;
        const double finish = end == count ? duration : firstBeatOffset + static_cast<double>(end) * interval;
        if (!sections.empty() && sections.back().type == type) sections.back().endSec = finish;
        else sections.push_back({ start, finish, type, 0 });
    }
    for (auto& section : sections)
        section.bars = static_cast<int>(std::lround((section.endSec - section.startSec) * bpm / 240.0));
    return cancelled() ? std::vector<TrackSection>{} : sections;
}
