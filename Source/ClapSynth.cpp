#include "ClapSynth.h"
#include <cmath>

namespace RawDub
{
void ClapSynth::prepare (double newSampleRate)
{
    sampleRate = newSampleRate;
    layers.prepare (sampleRate);
    synthBuffer.assign (1024, 0.0);
    core.prepare (sampleRate);
}

void ClapSynth::resetEngineToDefaults()
{
    color.store (0.0f);
    hands.store (6.0f);
    spreadMs.store (10.45f);
    bodyMs.store (3.63f);
    tail.store (0.276f);
    tailLenMs.store (51.0f);
    gateMs.store (196.0f);
    drive.store (0.0f);
    character.store (0);
}

void ClapSynth::resetToDefaults()
{
    resetEngineToDefaults();
    layers.resetToDefaults();
}

void ClapSynth::silence()
{
    active = false;
    core.silence();
    declickActive = false;
    lastOutputSample = 0.0;
    layers.silence();
}

std::atomic<float>* ClapSynth::getParam (ClapParamID id)
{
    switch (id)
    {
        case ClapParamID::Color:   return &color;
        case ClapParamID::Hands:   return &hands;
        case ClapParamID::Spread:  return &spreadMs;
        case ClapParamID::Body:    return &bodyMs;
        case ClapParamID::Tail:    return &tail;
        case ClapParamID::TailLen: return &tailLenMs;
        case ClapParamID::Gate:    return &gateMs;
        case ClapParamID::Drive:   return &drive;
        case ClapParamID::Count:   break;
    }
    return nullptr;
}

void ClapSynth::trigger (float levelGain, const ClapVoicingOverrides& overrides)
{
    declickActive = active;
    declickFromLevel = lastOutputSample;
    active = true;
    t = 0.0;
    triggerGain = (double) levelGain;

    auto pick = [] (float overrideValue, const std::atomic<float>& knob) { return overrideValue >= 0.0f ? overrideValue : knob.load(); };
    driveAmt = (double) pick (overrides.drive, drive);

    shape = clapShapes[juce::jlimit (0, numCharacters - 1, character.load())];
    if (seedOverride.load() >= 0)
        shape.seed = (std::uint64_t) seedOverride.load();

    ClapSpec spec;
    spec.shape = &shape;
    spec.hands = (int) std::lround (juce::jlimit (1.0f, 6.0f, pick (overrides.hands, hands)));
    spec.spacingS = juce::jlimit (3.0f, 25.0f, pick (overrides.spreadMs, spreadMs)) * 0.001;
    spec.bodyTauS = juce::jlimit (1.0f, 20.0f, pick (overrides.bodyMs, bodyMs)) * 0.001;
    spec.tailLevel = juce::jlimit (0.0f, 1.0f, pick (overrides.tail, tail));
    spec.tailTauS = juce::jlimit (10.0f, 400.0f, pick (overrides.tailLenMs, tailLenMs)) * 0.001;
    const float gate = pick (overrides.gateMs, gateMs);
    spec.gateS = gate >= 499.0f ? 20.0 : juce::jmax (40.0f, gate) * 0.001;
    spec.colorOctaves = juce::jlimit (-1.0, 1.0, (double) pickParam (overrides.color, color.load()));
    core.strike (spec);

    layers.trigger (levelGain, pick (overrides.sampleLevel, layers.sampleLevel), pickParam (overrides.sampleTune, layers.sampleTune.load()),
                    pick (overrides.synthLevel, layers.synthLevel), pick (overrides.bits, layers.bits), pick (overrides.crushHz, layers.crushHz));
}

void ClapSynth::renderAdd (float* out, int numSamples, double vol)
{
    if (! active && ! layers.isRinging())
        return;
    for (int done = 0; done < numSamples;)
    {
        const int len = juce::jmin (numSamples - done, (int) synthBuffer.size());
        std::fill (synthBuffer.begin(), synthBuffer.begin() + len, 0.0);
        renderSynth (synthBuffer.data(), len);
        layers.mixAndAdd (synthBuffer.data(), out + done, len, vol);
        done += len;
    }
}

void ClapSynth::renderSynth (double* out, int numSamples)
{
    if (! active)
        return;
    const double dt = 1.0 / sampleRate;
    for (int i = 0; i < numSamples; ++i)
    {
        double sample = core.process() * triggerGain;
        if (driveAmt > 0.0001)
        {
            const double k = 1.0 + driveAmt * 6.0;
            sample = std::tanh (sample * k) / std::tanh (k);
        }
        if (declickActive)
        {
            if (t < declickTau)
            {
                const double blend = t / declickTau;
                sample = declickFromLevel * (1.0 - blend) + sample * blend;
            }
            else
                declickActive = false;
        }
        out[i] = sample;
        lastOutputSample = sample;
        t += dt;
        if (! core.isRinging())
        {
            active = false;
            break;
        }
    }
}
}
