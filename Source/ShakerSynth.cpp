#include "ShakerSynth.h"
#include <cmath>

namespace RawDub
{
void ShakerSynth::prepare (double newSampleRate)
{
    sampleRate = newSampleRate;
    layers.prepare (sampleRate);
    synthBuffer.assign (1024, 0.0);
    core.prepare (sampleRate);
}

void ShakerSynth::resetEngineToDefaults()
{
    color.store (0.0f);
    attack.store (1.0f);
    decay.store (1.0f);
    drive.store (0.0f);
    character.store (0);
}

void ShakerSynth::resetToDefaults()
{
    resetEngineToDefaults();
    layers.resetToDefaults();
}

void ShakerSynth::silence()
{
    active = false;
    core.silence();
    declickActive = false;
    lastOutputSample = 0.0;
    layers.silence();
}

std::atomic<float>* ShakerSynth::getParam (ShakerParamID id)
{
    switch (id)
    {
        case ShakerParamID::Color:  return &color;
        case ShakerParamID::Attack: return &attack;
        case ShakerParamID::Decay:  return &decay;
        case ShakerParamID::Drive:  return &drive;
        case ShakerParamID::Count:   break;
    }
    return nullptr;
}

void ShakerSynth::trigger (float levelGain, const ShakerVoicingOverrides& overrides)
{
    declickActive = active;
    declickFromLevel = lastOutputSample;
    active = true;
    t = 0.0;
    triggerGain = (double) levelGain;

    auto pick = [] (float overrideValue, const std::atomic<float>& knob) { return overrideValue >= 0.0f ? overrideValue : knob.load(); };
    driveAmt = (double) pick (overrides.drive, drive);

    shape = shakerShapes[juce::jlimit (0, numCharacters - 1, character.load())];
    if (seedOverride.load() >= 0)
        shape.seed = (std::uint64_t) seedOverride.load();

    ShakerSpec spec;
    spec.shape = &shape;
    spec.colorOctaves = juce::jlimit (-1.0, 1.0, (double) pickParam (overrides.color, color.load()));
    spec.attackScale = juce::jlimit (0.25f, 4.0f, pick (overrides.attack, attack));
    spec.decayScale = juce::jlimit (0.25f, 4.0f, pick (overrides.decay, decay));
    core.strike (spec);

    layers.trigger (levelGain, pick (overrides.sampleLevel, layers.sampleLevel), pickParam (overrides.sampleTune, layers.sampleTune.load()),
                    pick (overrides.synthLevel, layers.synthLevel), pick (overrides.bits, layers.bits), pick (overrides.crushHz, layers.crushHz));
}

void ShakerSynth::renderAdd (float* out, int numSamples, double vol)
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

void ShakerSynth::renderSynth (double* out, int numSamples)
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
