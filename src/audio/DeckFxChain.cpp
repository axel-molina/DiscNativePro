#include "DeckFxChain.h"
#include <cmath>
#include <algorithm>

void FxSlot::prepare(double sampleRate, int blockSize)
{
    delayBufferL.assign(maxDelaySamples, 0.0f);
    delayBufferR.assign(maxDelaySamples, 0.0f);
    delayWritePos = 0;

    reverb.setSampleRate(sampleRate);

    juce::dsp::ProcessSpec spec;
    spec.sampleRate = sampleRate;
    spec.maximumBlockSize = static_cast<juce::uint32>(blockSize);
    spec.numChannels = 2;

    chorus.prepare(spec);
    phaser.prepare(spec);

    crushHoldCount = 0;
    crushHeldL = 0.0f;
    crushHeldR = 0.0f;

    gatePhasePos = 0.0;
    gateEnv = 1.0f;

    flDelayL.assign (kFlangerMaxSamples, 0.0f);
    flDelayR.assign (kFlangerMaxSamples, 0.0f);
    flPos = 0;
    flLfoFrames = 0.0;
    flPeriodPrev = -1.0;
    wetSmoothedInit = false;

    for (int s = 0; s < kPhaserStages; ++s)
    {
        phInL[s] = phInR[s] = phOutL[s] = phOutR[s] = 0.0f;
    }
    phPhaseL = phPhaseR = 0.0f;
    phLeft = phRight = 0.0f;
}

void FxSlot::reset()
{
    std::fill(delayBufferL.begin(), delayBufferL.end(), 0.0f);
    std::fill(delayBufferR.begin(), delayBufferR.end(), 0.0f);
    delayWritePos = 0;

    reverb.reset();
    chorus.reset();
    phaser.reset();

    crushHoldCount = 0;
    crushHeldL = 0.0f;
    crushHeldR = 0.0f;

    std::fill (flDelayL.begin(), flDelayL.end(), 0.0f);
    std::fill (flDelayR.begin(), flDelayR.end(), 0.0f);
    flPos = 0;
    flLfoFrames = 0.0;
    flPeriodPrev = -1.0;
    wetSmoothedInit = false;
    for (int s = 0; s < kPhaserStages; ++s)
    {
        phInL[s] = phInR[s] = phOutL[s] = phOutR[s] = 0.0f;
    }
    phPhaseL = phPhaseR = 0.0f;
    phLeft = phRight = 0.0f;
}

void FxSlot::process(juce::AudioBuffer<float>& buffer,
                     juce::AudioBuffer<float>& scratch,
                     int numSamples,
                     double sampleRate,
                     double currentBpm)
{
    if (!enabled.load())
        return;

    // F9: modulación por el filtro del canal. Los atómicos base no se tocan:
    // la UI sigue mostrando/controlando el valor base del slot.
    const float mod = (modSource.load() == 0)
                          ? modDepth.load() * juce::jlimit(-1.0f, 1.0f, macroFilter.load())
                          : 0.0f;
    const int modTargetIdx = modTarget.load();
    const float wet = juce::jlimit(0.0f, 1.0f, wetDry.load() + (modTargetIdx == 0 ? mod : 0.0f));
    if (wet <= 0.001f)
        return;

    int numChannels = juce::jmin(2, buffer.getNumChannels());

    // 1. Copy dry input into pre-allocated scratch buffer
    for (int ch = 0; ch < numChannels; ++ch)
    {
        scratch.copyFrom(ch, 0, buffer, ch, 0, numSamples);
    }

    float param = juce::jlimit(0.0f, 1.0f, parameter.load() + (modTargetIdx == 1 ? mod : 0.0f));
    auto fx = static_cast<FxType>(type.load());

    // 2. Process DSP into buffer
    switch (fx)
    {
        case FxType::Echo:
        {
            // P21 + Mixxx (echoeffect.cpp): retardo por division de beat,
            // realimentacion regulable y ping-pong (el eco cruza de canal en
            // cada repeticion en vez de quedarse en el mismo).
            static constexpr float divTable[] = { 0.25f, 0.5f, 0.75f, 1.0f, 2.0f };
            const float beatSec = (currentBpm > 30.0) ? static_cast<float>(60.0 / currentBpm) : 0.5f;
            const float delaySec = beatSec * divTable[juce::jlimit(0, 4, beatDivision.load())];
            const int delaySamples = juce::jlimit(1, maxDelaySamples - 1, static_cast<int>(delaySec * sampleRate));
            const float feedback = juce::jlimit(0.0f, 0.95f, 0.48f + 0.45f * param);

            auto* l = buffer.getWritePointer(0);
            auto* r = numChannels > 1 ? buffer.getWritePointer(1) : l;

            for (int i = 0; i < numSamples; ++i)
            {
                const float dryL = l[i];
                const float dryR = r[i];
                const int readPos = (delayWritePos - delaySamples + maxDelaySamples) % maxDelaySamples;
                const float delayedL = delayBufferL[(size_t) readPos];
                const float delayedR = delayBufferR[(size_t) readPos];

                // Ping-pong por realimentacion cruzada: L -> R y R -> L.
                delayBufferL[(size_t) delayWritePos] = 0.5f * (dryL + dryR) + delayedR * feedback;
                delayBufferR[(size_t) delayWritePos] = delayedL * feedback;
                delayWritePos = (delayWritePos + 1) % maxDelaySamples;

                l[i] = delayedL;
                if (numChannels > 1)
                    r[i] = delayedR;
            }
            break;
        }
        case FxType::Reverb:
        {
            juce::Reverb::Parameters p;
            p.roomSize = juce::jlimit(0.15f, 0.95f, param);
            p.damping = 0.4f;
            p.wetLevel = 1.0f;
            p.dryLevel = 0.0f;
            p.width = 1.0f;
            reverb.setParameters(p);

            float* l = buffer.getWritePointer(0);
            float* r = numChannels > 1 ? buffer.getWritePointer(1) : l;
            reverb.processStereo(l, r, numSamples);
            break;
        }

        case FxType::Flanger:
        {
            // Portado de Mixxx (flangereffect.cpp, GPL-2.0-or-later): delay
            // 0.22..13 ms modulado por un LFO, regeneracion con tanh e
            // interpolacion lineal. Sustituye al chorus de JUCE.
            const double sr = sampleRate;
            const double beatSec = (currentBpm > 30.0) ? 60.0 / currentBpm : 0.5;
            const double beats = 0.5 + (double) param * 7.5;
            const double period = juce::jmax (1.0, beats * beatSec * sr);
            if (flPeriodPrev > 0.0 && std::abs (period - flPeriodPrev) > 1.0)
                flLfoFrames *= period / flPeriodPrev; // conservar fase al cambiar velocidad
            flPeriodPrev = period;

            constexpr double kMinDelayMs = 0.22;
            constexpr double kMaxDelayMs = 13.0;
            constexpr double kWidthMs = 4.0;
            const double manualMs = (kMaxDelayMs - kMinDelayMs) / 2.0 + kMinDelayMs;
            const float regen = 0.5f;
            const int N = kFlangerMaxSamples;

            auto* l = buffer.getWritePointer(0);
            auto* r = numChannels > 1 ? buffer.getWritePointer(1) : l;

            for (int i = 0; i < numSamples; ++i)
            {
                flLfoFrames += 1.0;
                if (flLfoFrames >= period) flLfoFrames -= period;
                const double periodFraction = flLfoFrames / period;
                const double delayMs = manualMs + kWidthMs * 0.5
                    * std::sin (juce::MathConstants<double>::twoPi * periodFraction);
                const double delayFrames = delayMs * sr / 1000.0;
                const int framePrev = (flPos - (int) std::floor (delayFrames) + N) % N;
                const int frameNext = (flPos - (int) std::ceil (delayFrames) + N) % N;
                const float frac = (float) (delayFrames - std::floor (delayFrames));
                const float dl = flDelayL[(size_t) framePrev]
                    + frac * (flDelayL[(size_t) frameNext] - flDelayL[(size_t) framePrev]);
                const float dr = flDelayR[(size_t) framePrev]
                    + frac * (flDelayR[(size_t) frameNext] - flDelayR[(size_t) framePrev]);

                const float inL = l[i];
                const float inR = r[i];
                flDelayL[(size_t) flPos] = std::tanh (inL + regen * dl);
                flDelayR[(size_t) flPos] = std::tanh (inR + regen * dr);
                flPos = (flPos + 1) % N;

                l[i] = dl;
                if (numChannels > 1) r[i] = dr;
            }
            break;
        }
        case FxType::Phaser:
        {
            // Portado de Mixxx (phasereffect.cpp, GPL-2.0-or-later): 8 etapas
            // todo-paso con LFO desfasado entre canales, realimentacion tanh y
            // rango de barrido. La etapa es la misma formula que Mixxx:
            //   out = coef * in + coef * oldOut - oldIn
            const double sr = sampleRate;
            const double beatSec = (currentBpm > 30.0) ? 60.0 / currentBpm : 0.5;
            const double beats = 0.5 + (double) param * 7.5;
            const double period = juce::jmax (1.0, beats * beatSec * sr);
            const float freqSkip = (float) (juce::MathConstants<double>::twoPi / period);
            constexpr int stages = 8;
            constexpr float feedback = 0.5f;
            constexpr float depth = 0.9f;
            constexpr float range = 0.8f;

            auto* l = buffer.getWritePointer(0);
            auto* r = numChannels > 1 ? buffer.getWritePointer(1) : l;
            float coefL = 0.0f, coefR = 0.0f;

            for (int i = 0; i < numSamples; ++i)
            {
                float xl = l[i] + std::tanh (phLeft * feedback);
                float xr = r[i] + std::tanh (phRight * feedback);

                phPhaseL = std::fmod (phPhaseL + freqSkip, juce::MathConstants<float>::twoPi);
                phPhaseR = std::fmod (phPhaseR + freqSkip + juce::MathConstants<float>::pi,
                                      juce::MathConstants<float>::twoPi);
                if ((i & 7) == 0)
                {
                    const float wl = range * (0.5f + 0.5f * std::sin (phPhaseL));
                    const float wr = range * (0.5f + 0.5f * std::sin (phPhaseR));
                    const float twl = std::tanh (wl / 2.0f);
                    const float twr = std::tanh (wr / 2.0f);
                    coefL = (1.0f - twl) / (1.0f + twl);
                    coefR = (1.0f - twr) / (1.0f + twr);
                }
                for (int s = 0; s < stages; ++s)
                {
                    const float yl = coefL * xl + coefL * phOutL[s] - phInL[s];
                    phInL[s] = xl;
                    phOutL[s] = yl;
                    xl = yl;
                    const float yr = coefR * xr + coefR * phOutR[s] - phInR[s];
                    phInR[s] = xr;
                    phOutR[s] = yr;
                    xr = yr;
                }
                phLeft = xl;
                phRight = xr;

                l[i] = l[i] * (1.0f - 0.5f * depth) + xl * depth * 0.5f;
                if (numChannels > 1)
                    r[i] = r[i] * (1.0f - 0.5f * depth) + xr * depth * 0.5f;
            }
            break;
        }
        case FxType::BitCrusher:
        {
            float bits = juce::jmap(param, 0.0f, 1.0f, 12.0f, 3.0f);
            float steps = std::pow(2.0f, bits);
            int holdSamples = 1 + static_cast<int>(param * 7.0f);

            auto* l = buffer.getWritePointer(0);
            auto* r = numChannels > 1 ? buffer.getWritePointer(1) : l;

            for (int i = 0; i < numSamples; ++i)
            {
                crushHoldCount++;
                if (crushHoldCount >= holdSamples)
                {
                    crushHoldCount = 0;
                    crushHeldL = std::round(l[i] * steps) / steps;
                    crushHeldR = std::round(r[i] * steps) / steps;
                }
                l[i] = crushHeldL;
                if (numChannels > 1)
                    r[i] = crushHeldR;
            }
            break;
        }

        case FxType::Gate:
        {
            // P21: pulso rítmico con período = división de beat; si hay fase de
            // beat publicada por el deck, el ciclo queda anclado al downbeat.
            static constexpr float divTable[] = { 0.25f, 0.5f, 0.75f, 1.0f, 2.0f };
            const float div = divTable[juce::jlimit(0, 4, beatDivision.load())];
            float beatSec = (currentBpm > 30.0) ? static_cast<float>(60.0 / currentBpm) : 0.5f;
            double periodSec = static_cast<double>(beatSec) * div;
            double phaseStep = 1.0 / (periodSec * sampleRate);

            double phase = beatPhase.load();
            bool anchored = (phase >= 0.0 && phase < 1.0);
            double gatePhase = anchored ? phase / div : gatePhasePos;

            // Suavizado de flancos (~1.5 ms): el pulso sigue siendo cuadrado,
            // pero la envolvente llega al objetivo de forma exponencial, asi que
            // desaparece el salto de 0.475 en una muestra (medido).
            const float edgeCoef = (sampleRate > 0.0)
                                       ? (1.0f - std::exp(-1.0f / (float) (0.0015 * sampleRate)))
                                       : 1.0f;

            auto* l = buffer.getWritePointer(0);
            auto* r = numChannels > 1 ? buffer.getWritePointer(1) : l;

            for (int i = 0; i < numSamples; ++i)
            {
                gatePhase += phaseStep;
                if (gatePhase >= 1.0)
                    gatePhase -= std::floor(gatePhase);

                // Pulso cuadrado con flancos suavizados por la exponencial de abajo
                float rawPulse = std::sin(gatePhase * juce::MathConstants<double>::twoPi) > 0.0 ? 1.0f : 0.0f;
                const float target = rawPulse * 0.95f + 0.05f;
                gateEnv += (target - gateEnv) * edgeCoef;

                l[i] *= gateEnv;
                if (numChannels > 1)
                    r[i] *= gateEnv;
            }

            // Sin fase publicada, el gate mantiene su propio ciclo entre bloques.
            if (! anchored)
                gatePhasePos = gatePhase;
            break;
        }
    }

    // 3. Dry/Wet Crossfade con rampa por muestra desde el valor del bloque anterior
    // (sin saltos al mover el mando WET o activar el efecto).
    if (! wetSmoothedInit)
    {
        wetSmoothed = wet;
        wetSmoothedInit = true;
    }
    const float wetStep = (wet - wetSmoothed) / (float) juce::jmax (1, numSamples);
    for (int ch = 0; ch < numChannels; ++ch)
    {
        auto* out = buffer.getWritePointer(ch);
        const auto* inDry = scratch.getReadPointer(ch);
        float w = wetSmoothed;
        for (int i = 0; i < numSamples; ++i)
        {
            w += wetStep;
            const float dw = 1.0f - w;
            out[i] = (inDry[i] * dw) + (out[i] * w);
        }
    }
    wetSmoothed = wet;
}

DeckFxChain::DeckFxChain()
{
    // Default FX assignments matching DJ software standard
    slots[0].type.store(static_cast<int>(FxType::Echo));
    slots[1].type.store(static_cast<int>(FxType::Flanger));
    slots[2].type.store(static_cast<int>(FxType::Gate));
}

void DeckFxChain::prepare(double sampleRate, int blockSize)
{
    currentSampleRate = sampleRate;
    currentBlockSize = blockSize;

    scratchBuffer.setSize(2, blockSize, false, false, true);

    for (auto& slot : slots)
    {
        slot.prepare(sampleRate, blockSize);
    }
}

void DeckFxChain::reset()
{
    scratchBuffer.clear();
    for (auto& slot : slots)
    {
        slot.reset();
    }
}

void DeckFxChain::process(juce::AudioBuffer<float>& buffer, int numSamples, double currentBpm)
{
    if (scratchBuffer.getNumSamples() < numSamples)
        scratchBuffer.setSize(2, numSamples, false, false, true);

    for (auto& slot : slots)
    {
        if (slot.enabled.load())
        {
            slot.process(buffer, scratchBuffer, numSamples, currentSampleRate, currentBpm);
        }
    }
}
