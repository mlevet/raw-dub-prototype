#include "BlockSynth.h"
#include <cmath>

namespace RawDub
{
void BlockSynth::prepare (double newSampleRate)
{
    sampleRate = newSampleRate;
    layers.prepare (sampleRate);
    synthBuffer.assign (1024, 0.0);
    core.prepare (sampleRate);
}

void BlockSynth::resetEngineToDefaults()
{
    pitch.store (0.0f);
    decay.store (1.0f);
    click.store (1.0f);
    noise.store (1.0f);
    drive.store (0.0f);
    character.store (0);
}

void BlockSynth::resetToDefaults()
{
    resetEngineToDefaults();
    layers.resetToDefaults();
}

void BlockSynth::silence()
{
    active = false;
    core.silence();
    declickActive = false;
    lastOutputSample = 0.0;
    layers.silence();
}

std::atomic<float>* BlockSynth::getParam (BlockParamID id)
{
    switch (id)
    {
        case BlockParamID::Pitch:  return &pitch;
        case BlockParamID::Decay:  return &decay;
        case BlockParamID::Click:  return &click;
        case BlockParamID::Noise:  return &noise;
        case BlockParamID::Drive:  return &drive;
        case BlockParamID::Count:   break;
    }
    return nullptr;
}

void BlockSynth::trigger (float levelGain, const BlockVoicingOverrides& overrides, int semitoneOffset)
{
    declickActive = active;
    declickFromLevel = lastOutputSample;
    active = true;
    t = 0.0;
    triggerGain = (double) levelGain;

    auto pick = [] (float overrideValue, const std::atomic<float>& knob) { return overrideValue >= 0.0f ? overrideValue : knob.load(); };
    driveAmt = (double) pick (overrides.drive, drive);

    shape = blockShapes[juce::jlimit (0, numCharacters - 1, character.load())];
    if (seedOverride.load() >= 0)
        shape.seed = (std::uint64_t) seedOverride.load();

    BlockSpec spec;
    spec.shape = &shape;
    spec.pitchSemitones = juce::jlimit (-12.0, 12.0, (double) pickParam (overrides.pitch, pitch.load())) + (double) semitoneOffset;   // exactly the old value at offset 0
    spec.decayScale = juce::jlimit (0.25f, 4.0f, pick (overrides.decay, decay));
    spec.clickScale = juce::jlimit (0.0f, 2.0f, pick (overrides.click, click));
    spec.noiseScale = juce::jlimit (0.0f, 2.0f, pick (overrides.noise, noise));
    core.strike (spec);

    layers.trigger (levelGain, pick (overrides.sampleLevel, layers.sampleLevel), pickParam (overrides.sampleTune, layers.sampleTune.load()),
                    pick (overrides.synthLevel, layers.synthLevel), pick (overrides.bits, layers.bits), pick (overrides.crushHz, layers.crushHz));
}

void BlockSynth::renderAdd (float* out, int numSamples, double vol)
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

void BlockSynth::renderSynth (double* out, int numSamples)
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
