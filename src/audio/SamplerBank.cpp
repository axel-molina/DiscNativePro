#include "SamplerBank.h"
#include <algorithm>
#include <cmath>
#include <cstring>

bool SamplerBank::loadSlot(int index, const juce::File& file,
                           juce::AudioFormatManager& formatManager, double deviceSampleRate)
{
    if (index < 0 || index >= numSlots || !std::isfinite(deviceSampleRate) || deviceSampleRate <= 0.0)
        return false;

    std::unique_ptr<juce::AudioFormatReader> reader(formatManager.createReaderFor(file));
    if (reader == nullptr || reader->lengthInSamples <= 0 || reader->sampleRate <= 0.0)
        return false;

    const auto srcLen = juce::jmin(reader->lengthInSamples,
                                  (juce::int64)(reader->sampleRate * maxSampleSeconds));
    const int srcCh = (int)reader->numChannels;
    const double ratio = reader->sampleRate / deviceSampleRate;
    const int outLen = juce::jmax(1, (int)std::ceil((double)srcLen / ratio));
    juce::AudioBuffer<float> buf(2, outLen);
    buf.clear();

    if (std::abs(ratio - 1.0) < 1e-6)
    {
        const int n = (int)juce::jmin<juce::int64>(srcLen, outLen);
        reader->read(&buf, 0, n, 0, true, true);
        if (srcCh < 2)
            std::memcpy(buf.getWritePointer(1), buf.getReadPointer(0), sizeof(float) * (size_t)n);
    }
    else
    {
        juce::AudioFormatReaderSource src(reader.release(), true);
        juce::ResamplingAudioSource rs(&src, false, 2);
        rs.prepareToPlay(512, deviceSampleRate);
        rs.setResamplingRatio(ratio);
        juce::AudioSourceChannelInfo info(&buf, 0, outLen);
        rs.getNextAudioBlock(info);
        if (srcCh < 2)
            std::memcpy(buf.getWritePointer(1), buf.getReadPointer(0), sizeof(float) * (size_t)outLen);
    }

    releaseSlotForWriting(index);
    auto& slot = slots[(size_t)index];
    slot.sample = std::move(buf);
    slot.name = file.getFileNameWithoutExtension();
    slot.sampleRate = deviceSampleRate;
    slot.loaded.store(true);
    return true;
}

void SamplerBank::releaseSlotForWriting(int index)
{
    auto& slot = slots[(size_t)index];
    // Seq-cst handshake: only the loading thread waits; audio never touches an unpublished buffer.
    slot.loaded.store(false);
    while (slot.audioReading.load())
        juce::Thread::sleep(1);
    slot.command.store(Command::none);
    slot.looping.store(false);
    slot.interval.store(1.0);
    slot.voice = {};
}

void SamplerBank::unloadSlot(int index)
{
    if (index < 0 || index >= numSlots)
        return;
    releaseSlotForWriting(index);
    auto& slot = slots[(size_t)index];
    slot.sample.setSize(0, 0);
    slot.name.clear();
}

void SamplerBank::trigger(int index)
{
    if (isLoaded(index))
        slots[(size_t)index].command.store(Command::trigger);
}

void SamplerBank::stopSlot(int index)
{
    if (index >= 0 && index < numSlots)
        slots[(size_t)index].command.store(Command::stop);
}

void SamplerBank::stopAll()
{
    for (auto& slot : slots)
        slot.command.store(Command::stop);
}

void SamplerBank::setLooping(int index, bool on)
{
    if (index >= 0 && index < numSlots)
        slots[(size_t)index].looping.store(on);
}

bool SamplerBank::isLooping(int index) const
{
    return index >= 0 && index < numSlots && slots[(size_t)index].looping.load();
}

void SamplerBank::setLoopInterval(int index, double beats)
{
    if (index >= 0 && index < numSlots
        && std::find(loopIntervals.begin(), loopIntervals.end(), beats) != loopIntervals.end())
        slots[(size_t)index].interval.store(beats);
}

double SamplerBank::getLoopInterval(int index) const
{
    return index >= 0 && index < numSlots ? slots[(size_t)index].interval.load() : 1.0;
}

bool SamplerBank::hasTempo(int index) const
{
    return index >= 0 && index < numSlots && tempoKnown[(size_t)(index / 4)].load();
}

bool SamplerBank::isLoaded(int index) const
{
    return index >= 0 && index < numSlots && slots[(size_t)index].loaded.load();
}

juce::String SamplerBank::getName(int index) const
{
    return isLoaded(index) ? slots[(size_t)index].name : juce::String();
}

double SamplerBank::getDurationSeconds(int index) const
{
    if (!isLoaded(index))
        return 0.0;
    const auto& slot = slots[(size_t)index];
    return (double)slot.sample.getNumSamples() / slot.sampleRate;
}

void SamplerBank::startVoice(Slot& slot, double time)
{
    auto& voice = slot.voice;
    if (voice.position >= 0.0 && voice.position < (double)slot.sample.getNumSamples())
    {
        voice.tailPosition = voice.position;
        voice.tailSeconds = 0.004;
    }
    voice.position = 0.0;
    voice.lastTriggerTime = time;
}

float SamplerBank::readSample(const Slot& slot, int channel, double position)
{
    const int length = slot.sample.getNumSamples();
    if (position < 0.0 || position >= (double)length)
        return 0.0f;
    const int i = (int)position;
    const float fraction = (float)(position - (double)i);
    const auto* data = slot.sample.getReadPointer(channel % slot.sample.getNumChannels());
    const float a = data[i];
    const float b = i + 1 < length ? data[i + 1] : 0.0f;
    const double fadeLength = juce::jmin((double)length, slot.sampleRate * 0.008);
    const float envelope = (float)juce::jmin(1.0, ((double)length - position) / fadeLength);
    return (a + fraction * (b - a)) * envelope;
}

void SamplerBank::process(juce::AudioBuffer<float>& master, int numSamples, double sampleRate,
                          const std::array<DeckTiming, 2>& decks)
{
    if (numSamples <= 0 || sampleRate <= 0.0)
        return;

    std::array<bool, 2> realigned {};
    const double secondsPerSample = 1.0 / sampleRate;
    for (size_t d = 0; d < clocks.size(); ++d)
    {
        auto& clock = clocks[d];
        const auto& timing = decks[d];
        const bool valid = std::isfinite(timing.bpm) && timing.bpm > 0.0
                        && std::isfinite(timing.beatPosition);
        const bool following = valid && timing.playing;
        if (valid && (following || clock.bpm <= 0.0))
            clock.bpm = timing.bpm;
        if (following)
        {
            double correction = timing.beatPosition - clock.expectedTransportBeat;
            // Unwrap deck loops so a four-beat pad still waits four beats in a one-beat track loop.
            if (timing.loopLengthBeats > 0.0)
                correction = std::remainder(correction, timing.loopLengthBeats);
            realigned[d] = !clock.following || clock.seekSerial != timing.seekSerial
                        || std::abs(clock.loopLengthBeats - timing.loopLengthBeats) > 1.0e-9
                        || std::abs(correction) > 0.25;
            clock.beat = realigned[d] ? timing.beatPosition : clock.beat + correction;
        }
        clock.expectedTransportBeat = timing.beatPosition + (double)numSamples * clock.bpm / (60.0 * sampleRate);
        clock.loopLengthBeats = timing.loopLengthBeats;
        clock.following = following;
        clock.seekSerial = timing.seekSerial;
        tempoKnown[d].store(clock.bpm > 0.0);
    }

    const float gain = masterVolume.load();
    for (size_t index = 0; index < slots.size(); ++index)
    {
        auto& slot = slots[index];
        slot.audioReading.store(true);
        if (!slot.loaded.load())
        {
            slot.audioReading.store(false);
            continue;
        }

        auto& voice = slot.voice;
        const bool looping = slot.looping.load();
        const auto command = slot.command.exchange(Command::none);
        if (command == Command::stop)
            voice = {};
        else if (command == Command::trigger)
        {
            voice.active = true;
            voice.scheduled = false;
            if (!looping)
                startVoice(slot, elapsedSeconds);
        }

        if (!voice.active)
        {
            slot.audioReading.store(false);
            continue;
        }

        const size_t deck = index / 4;
        const auto& clock = clocks[deck];
        const double beatStep = clock.bpm / (60.0 * sampleRate);
        const double interval = slot.interval.load();
        if (!looping || !voice.wasLooping || realigned[deck]
            || std::abs(interval - voice.interval) > 1.0e-9)
            voice.scheduled = false;
        voice.wasLooping = looping;
        voice.interval = interval;

        if (looping && clock.bpm > 0.0 && !voice.scheduled)
        {
            voice.nextBeat = std::ceil(clock.beat - 0.5 * beatStep);
            const double nextTime = elapsedSeconds + (voice.nextBeat - clock.beat) * 60.0 / clock.bpm;
            if ((realigned[deck] || command == Command::trigger)
                && nextTime - voice.lastTriggerTime < 0.5 * interval * 60.0 / clock.bpm)
                voice.nextBeat += interval;
            voice.scheduled = true;
        }

        const double sampleStep = slot.sampleRate / sampleRate;
        for (int i = 0; i < numSamples; ++i)
        {
            const double beat = clock.beat + (double)i * beatStep;
            if (looping && voice.scheduled && beat + 0.5 * beatStep >= voice.nextBeat)
            {
                startVoice(slot, elapsedSeconds + (double)i * secondsPerSample);
                voice.nextBeat += interval;
            }

            for (int ch = 0; ch < master.getNumChannels(); ++ch)
            {
                float value = readSample(slot, ch, voice.position);
                if (voice.tailSeconds > 0.0)
                    value += readSample(slot, ch, voice.tailPosition) * (float)(voice.tailSeconds / 0.004);
                master.addSample(ch, i, value * gain);
            }

            if (voice.position >= 0.0)
            {
                voice.position += sampleStep;
                if (voice.position >= (double)slot.sample.getNumSamples())
                    voice.position = -1.0;
            }
            if (voice.tailSeconds > 0.0)
            {
                voice.tailPosition += sampleStep;
                voice.tailSeconds -= secondsPerSample;
            }
            if (!looping && voice.position < 0.0 && voice.tailSeconds <= 0.0)
            {
                voice.active = false;
                break;
            }
        }
        slot.audioReading.store(false);
    }

    for (auto& clock : clocks)
        clock.beat += (double)numSamples * clock.bpm / (60.0 * sampleRate);
    elapsedSeconds += (double)numSamples * secondsPerSample;
}
