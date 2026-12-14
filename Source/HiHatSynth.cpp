#include "HiHatSynth.h"
#include <cmath>

namespace RawDub
{
void HiHatSynth::prepare (double newSampleRate)
{
    sampleRate = newSampleRate;
    layers.prepare (sampleRate);
    synthBuffer.assign (1024, 0.0);
}

void HiHatSynth::resetToDefaults()
{
    cutoffHz.store (6000.0f);
    resonance.store (0.1f);
    decayMs.store (60.0f);
    drive.store (0.1f);
    volume.store (0.7f);
    muted.store (false);
    delaySend.store (0.0f);
    layers.resetToDefaults();
}

std::atomic<float>* HiHatSynth::getParam (HiHatParamID id)
{
    switch (id)
    {
        case HiHatParamID::Cutoff: return &cutoffHz;
        case HiHatParamID::Resonance: return &resonance;
        case HiHatParamID::Decay: return &decayMs;
        case HiHatParamID::Drive: return &drive;
        case HiHatParamID::DelaySend: return &delaySend;
        case HiHatParamID::SampleLevel: return &layers.sampleLevel;
        case HiHatParamID::SampleTune:  return &layers.sampleTune;
        case HiHatParamID::SynthLevel:  return &layers.synthLevel;
        case HiHatParamID::Bits:        return &layers.bits;
        case HiHatParamID::Crush:       return &layers.crushHz;
        case HiHatParamID::Count:       break;
    }
    return nullptr;
}

void HiHatSynth::trigger (float levelGain, const HiHatVoicingOverrides& overrides)
{
    if (active)
    {
        declickActive = true;
        declickFromLevel = lastOutputSample;
    }
    else
    {
        declickActive = false;
    }

    active = true;
    t = 0.0;
    float decayKnob = (overrides.decayMs >= 0.0f) ? overrides.decayMs : decayMs.load();
    decayTau = juce::jmax (0.005, (double) decayKnob / 1000.0);
    float driveKnob = (overrides.drive >= 0.0f) ? overrides.drive : drive.load();
    driveAmt = (double) driveKnob;
    triggerGain = (double) levelGain;

    float cutoffKnob = (overrides.cutoffHz >= 0.0f) ? overrides.cutoffHz : cutoffHz.load();
    double cutoff = juce::jlimit (20.0, sampleRate * 0.45, (double) cutoffKnob);
    float resonanceKnob = (overrides.resonance >= 0.0f) ? overrides.resonance : resonance.load();
    double res = juce::jlimit (0.0, 0.95, (double) resonanceKnob);
    svfF = 2.0 * std::sin (juce::MathConstants<double>::pi * cutoff / sampleRate);
    // The Chamberlin SVF is only unconditionally stable (for any
    // resonance) up to f = sqrt(2), reached at cutoff = sampleRate/4
    // (~11025Hz @ 44.1kHz) - past that, high cutoff combined with high
    // resonance (low svfQ below) can make svfLow/svfBand diverge to
    // Inf, which decays into NaN within a few samples. Since filter
    // STATE carries over between hits (see comment below), an
    // uncaught NaN here silences every future hit until the app
    // restarts - this is what a Cutoff above ~10-11kHz was doing.
    // Clamped to 1.9, not all the way to sqrt(2) (~1.41) - leaves the
    // top of the Cutoff slider still audibly brighter than the fully
    // conservative bound, while staying well clear of the hard f=2
    // instability boundary. See renderAdd's NaN guard for the
    // belt-and-braces recovery in case some other combination still
    // gets through.
    svfF = juce::jmin (svfF, 1.9);
    svfQ = 1.0 - res;
    // filter state carries over between hits, same reasoning as
    // SnareSynth::trigger's comment on not resetting svfLow/svfBand

    auto pick = [] (float overrideValue, const std::atomic<float>& knob) { return overrideValue >= 0.0f ? overrideValue : knob.load(); };
    layers.trigger (levelGain, pick (overrides.sampleLevel, layers.sampleLevel), pick (overrides.sampleTune, layers.sampleTune),
                    pick (overrides.synthLevel, layers.synthLevel), pick (overrides.bits, layers.bits), pick (overrides.crushHz, layers.crushHz));
}

void HiHatSynth::renderAdd (float* out, int numSamples)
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

void HiHatSynth::renderSynth (double* out, int numSamples)
{
    if (! active)
        return;

    const double dt = 1.0 / sampleRate;

    for (int i = 0; i < numSamples; ++i)
    {
        double noise = noiseRandom.nextFloat() * 2.0f - 1.0f;

        double high = noise - svfLow - svfQ * svfBand;
        svfBand += svfF * high;
        svfLow  += svfF * svfBand;

        // self-heal instead of staying silent forever if the filter
        // ever DOES diverge - belt-and-braces alongside trigger()'s
        // svfF clamp, since state persisting across hits means an
        // uncaught NaN here would otherwise never recover on its own.
        if (! std::isfinite (svfLow) || ! std::isfinite (svfBand))
            svfLow = svfBand = 0.0;

        double ampEnv = std::exp (-t / decayTau);
        double sample = high * ampEnv * triggerGain;

        if (driveAmt > 0.0001)
        {
            double k = 1.0 + driveAmt * 6.0;
            sample = std::tanh (sample * k) / std::tanh (k);
        }

        if (declickActive)
        {
            if (t < declickTau)
            {
                double blend = t / declickTau;
                sample = declickFromLevel * (1.0 - blend) + sample * blend;
            }
            else
            {
                declickActive = false;
            }
        }

        out[i] = sample;
        lastOutputSample = sample;

        t += dt;
        if (ampEnv < 0.001)
        {
            active = false;
            break;
        }
    }
}
}
