#pragma once

#include <juce_audio_basics/juce_audio_basics.h>
#include <juce_audio_formats/juce_audio_formats.h>
#include <array>
#include <atomic>

class SamplerBank
{
public:
    static constexpr int numSlots = 8;
    static constexpr double maxSampleSeconds = 30.0;
    static constexpr std::array<double, 4> loopIntervals { 0.5, 1.0, 2.0, 4.0 };

    struct DeckTiming
    {
        double bpm = 0.0;
        double beatPosition = 0.0;
        bool playing = false;
        juce::uint32 seekSerial = 0;
        double loopLengthBeats = 0.0;
    };

    SamplerBank() = default;
    ~SamplerBank() = default;

    bool loadSlot(int index, const juce::File& file,
                  juce::AudioFormatManager& formatManager, double deviceSampleRate);
    void unloadSlot(int index);

    void trigger(int index);
    void stopSlot(int index);
    void stopAll();

    void setLooping(int index, bool on);
    bool isLooping(int index) const;
    void setLoopInterval(int index, double beats);
    double getLoopInterval(int index) const;
    bool hasTempo(int index) const;

    bool isLoaded(int index) const;
    juce::String getName(int index) const;
    double getDurationSeconds(int index) const;

    void setMasterVolume(float v) { masterVolume.store(juce::jlimit(0.0f, 2.0f, v)); }
    float getMasterVolume() const { return masterVolume.load(); }

    void process(juce::AudioBuffer<float>& master, int numSamples, double sampleRate,
                 const std::array<DeckTiming, 2>& decks);

private:
    enum class Command { none, trigger, stop };

    struct Voice
    {
        double position = -1.0;
        double tailPosition = -1.0;
        double tailSeconds = 0.0;
        double nextBeat = 0.0;
        double interval = 1.0;
        double lastTriggerTime = -1.0e9;
        bool active = false;
        bool scheduled = false;
        bool wasLooping = false;
    };

    struct Slot
    {
        juce::AudioBuffer<float> sample;
        juce::String name;
        double sampleRate = 48000.0;
        std::atomic<bool> loaded { false };
        std::atomic<bool> audioReading { false };
        std::atomic<bool> looping { false };
        std::atomic<double> interval { 1.0 };
        std::atomic<Command> command { Command::none };
        Voice voice;
    };

    struct Clock
    {
        double bpm = 0.0;
        double beat = 0.0;
        double expectedTransportBeat = 0.0;
        double loopLengthBeats = 0.0;
        bool following = false;
        juce::uint32 seekSerial = 0;
    };

    void releaseSlotForWriting(int index);
    static void startVoice(Slot& slot, double time);
    static float readSample(const Slot& slot, int channel, double position);

    std::array<Slot, numSlots> slots;
    std::array<Clock, 2> clocks;
    std::array<std::atomic<bool>, 2> tempoKnown {};
    std::atomic<float> masterVolume { 0.8f };
    double elapsedSeconds = 0.0;

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR(SamplerBank)
};
