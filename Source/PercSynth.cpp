#include "PercSynth.h"
#include <cmath>

namespace RawDub
{
void PercSynth::prepare (double newSampleRate)
{
    sampleRate = newSampleRate;
    modal.prepare (sampleRate);
    crackBurst.prepare (sampleRate);
    layers.prepare (sampleRate);
    synthBuffer.assign (1024, 0.0);
}

void PercSynth::resetToDefaults()
{
    tuneHz.store (1050.0f);
    ringMs.store (12.0f);
    crack.store (0.2f);
    noiseMix.store (0.0f);
    decayMs.store (40.0f);
    drive.store (0.1f);
    cutoffHz.store (20000.0f);
    modeSet.store (3);
    volume.store (0.8f);
    muted.store (false);
    delaySend.store (0.0f);
    layers.resetToDefaults();
}

std::atomic<float>* PercSynth::getParam (PercParamID id)
{
    switch (id)
    {
        case PercParamID::Tune:        return &tuneHz;
        case PercParamID::Ring:        return &ringMs;
        case PercParamID::Crack:       return &crack;
        case PercParamID::NoiseMix:    return &noiseMix;
        case PercParamID::Decay:       return &decayMs;
        case PercParamID::Drive:       return &drive;
        case PercParamID::Cutoff:      return &cutoffHz;
        case PercParamID::DelaySend:   return &delaySend;
        case PercParamID::SampleLevel: return &layers.sampleLevel;
        case PercParamID::SampleTune:  return &layers.sampleTune;
        case PercParamID::SynthLevel:  return &layers.synthLevel;
        case PercParamID::Bits:        return &layers.bits;
        case PercParamID::Crush:       return &layers.crushHz;
        case PercParamID::Count:       break;
    }
    return nullptr;
}

void PercSynth::trigger (float levelGain, const PercVoicingOverrides& overrides)
{
    auto pick = [] (float overrideValue, const std::atomic<float>& knob) { return overrideValue >= 0.0f ? overrideValue : knob.load(); };

    active = true;
    t = 0.0;
    triggerGain = (double) levelGain;
    noiseAmt = juce::jlimit (0.0, 1.0, (double) pick (overrides.noiseMix, noiseMix));
    noiseTau = juce::jmax (0.002, (double) pick (overrides.decayMs, decayMs) / 1000.0);
    driveAmt = (double) pick (overrides.drive, drive);

    double cutoff = juce::jlimit (40.0, 20000.0, (double) pick (overrides.cutoffHz, cutoffHz));
    filterOn = cutoff < 19999.0;
    // Prewarped TPT coefficients: unconditionally stable (the Chamberlin form
    // needed f^2 + 1.4 f < 4, which 16 kHz at 44.1/48 kHz violated).
    const double g = std::tan (juce::MathConstants<double>::pi * juce::jmin (cutoff, sampleRate * 0.45) / sampleRate);
    svfA1 = 1.0 / (1.0 + g * (g + 0.7));
    svfA2 = g * svfA1;
    svfA3 = g * svfA2;

    modal.strike (modeSet.load(), juce::jlimit (20.0, sampleRate * 0.45, (double) pick (overrides.tuneHz, tuneHz)),
                  juce::jmax (0.002, (double) pick (overrides.ringMs, ringMs) / 1000.0), modalGain);
    crackBurst.strike (juce::jlimit (0.0, 1.0, (double) pick (overrides.crack, crack)));

    layers.trigger (levelGain, pick (overrides.sampleLevel, layers.sampleLevel), pick (overrides.sampleTune, layers.sampleTune),
                    pick (overrides.synthLevel, layers.synthLevel), pick (overrides.bits, layers.bits), pick (overrides.crushHz, layers.crushHz));
}

void PercSynth::renderAdd (float* out, int numSamples)
{
    if (! active && ! layers.isRinging())
        return;

    const double vol = muted.load() ? 0.0 : (double) volume.load();
    // same chunked synth -> layers -> Volume path as KickSynth::renderAdd
    for (int done = 0; done < numSamples;)
    {
        int len = juce::jmin (numSamples - done, (int) synthBuffer.size());
        std::fill (synthBuffer.begin(), synthBuffer.begin() + len, 0.0);
        renderSynth (synthBuffer.data(), len);
        layers.mixAndAdd (synthBuffer.data(), out + done, len, vol);
        done += len;
    }
}

void PercSynth::renderSynth (double* out, int numSamples)
{
    if (! active)
        return;

    const double dt = 1.0 / sampleRate;
    for (int i = 0; i < numSamples; ++i)
    {
        double noiseEnv = std::exp (-t / noiseTau);
        double x = modal.process() + crackBurst.process()
                 + (noiseAmt > 0.0 ? (noise.nextDouble() * 2.0 - 1.0) * noiseAmt * noiseEnv : 0.0);

        if (filterOn)
        {
            const double v3 = x - svfLow;
            const double v1 = svfA1 * svfBand + svfA2 * v3;
            const double v2 = svfLow + svfA2 * svfBand + svfA3 * v3;
            svfBand = 2.0 * v1 - svfBand;
            svfLow  = 2.0 * v2 - svfLow;
            if (! std::isfinite (svfLow) || ! std::isfinite (svfBand))
                svfLow = svfBand = 0.0;
            x = v2;
        }

        x *= triggerGain;
        if (driveAmt > 0.0001)
        {
            double k = 1.0 + driveAmt * 6.0;
            x = std::tanh (x * k) / std::tanh (k);
        }
        out[i] = x;

        t += dt;
        if (t > 0.03 && noiseEnv < 0.001 && ! modal.isRinging())
        {
            active = false;
            break;
        }
    }
}
}
