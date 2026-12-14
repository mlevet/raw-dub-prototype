#include "SnareSynth.h"
#include <cmath>

namespace RawDub
{
void SnareSynth::prepare (double newSampleRate)
{
    sampleRate = newSampleRate;
    layers.prepare (sampleRate);
    synthBuffer.assign (1024, 0.0);
    modal.prepare (sampleRate);
    crackBurst.prepare (sampleRate);
}

void SnareSynth::resetToDefaults()
{
    tuneHz.store (180.0f);
    noiseMix.store (0.6f);
    cutoffHz.store (3000.0f);
    resonance.store (0.15f);
    decayMs.store (150.0f);
    drive.store (0.1f);
    volume.store (0.8f);
    muted.store (false);
    delaySend.store (0.0f);
    engine.store (0);
    modeSet.store (0);
    ringMs.store (150.0f);
    crack.store (0.3f);
    layers.resetToDefaults();
}

std::atomic<float>* SnareSynth::getParam (SnareParamID id)
{
    switch (id)
    {
        case SnareParamID::Tune: return &tuneHz;
        case SnareParamID::NoiseMix: return &noiseMix;
        case SnareParamID::Cutoff: return &cutoffHz;
        case SnareParamID::Resonance: return &resonance;
        case SnareParamID::Decay: return &decayMs;
        case SnareParamID::Drive: return &drive;
        case SnareParamID::DelaySend: return &delaySend;
        case SnareParamID::Ring: return &ringMs;
        case SnareParamID::Crack: return &crack;
        case SnareParamID::SampleLevel: return &layers.sampleLevel;
        case SnareParamID::SampleTune:  return &layers.sampleTune;
        case SnareParamID::SynthLevel:  return &layers.synthLevel;
        case SnareParamID::Bits:        return &layers.bits;
        case SnareParamID::Crush:       return &layers.crushHz;
        case SnareParamID::Count:       break;
    }
    return nullptr;
}

void SnareSynth::trigger (float levelGain, const SnareVoicingOverrides& overrides)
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
    phase = 0.0;
    t = 0.0;
    float tuneKnob = (overrides.tuneHz >= 0.0f) ? overrides.tuneHz : tuneHz.load();
    bodyFreq = (double) tuneKnob;
    float noiseMixKnob = (overrides.noiseMix >= 0.0f) ? overrides.noiseMix : noiseMix.load();
    noiseMixAmt = juce::jlimit (0.0, 1.0, (double) noiseMixKnob);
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
    // Clamped well below the Chamberlin SVF's hard instability boundary
    // (f=2) - see HiHatSynth::trigger's comment for the full mechanism
    // (this filter shares the same core loop and the same "state
    // persists across hits" design, so the same divergence-never-
    // recovers risk applies here too, even though Snare's own Cutoff
    // range tops out well short of where it's likely to bite).
    svfF = juce::jmin (svfF, 1.9);
    svfQ = 1.0 - res;
    // filter STATE (svfLow/svfBand) does NOT reset on trigger - a fast
    // retrigger inherits whatever resonant ringing is already there, same
    // reasoning as leaving BassSynth's filter state alone between notes
    // (continuous voice, not restarted-per-note); here it just means two
    // closely-spaced hits colour each other slightly, which reads as
    // alive rather than a bug for a percussive voice. Only the filter
    // COEFFICIENTS (svfF/svfQ) are re-resolved per trigger.

    auto pick = [] (float overrideValue, const std::atomic<float>& knob) { return overrideValue >= 0.0f ? overrideValue : knob.load(); };

    modalSnapshot = engine.load() == 1;
    if (modalSnapshot)
    {
        modal.strike (modeSet.load(), bodyFreq, juce::jmax (0.005, (double) pick (overrides.ringMs, ringMs) / 1000.0), modalGain);
        crackBurst.strike (juce::jlimit (0.0, 1.0, (double) pick (overrides.crack, crack)));
    }

    layers.trigger (levelGain, pick (overrides.sampleLevel, layers.sampleLevel), pick (overrides.sampleTune, layers.sampleTune),
                    pick (overrides.synthLevel, layers.synthLevel), pick (overrides.bits, layers.bits), pick (overrides.crushHz, layers.crushHz));
}

void SnareSynth::renderAdd (float* out, int numSamples)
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

void SnareSynth::renderSynth (double* out, int numSamples)
{
    if (! active)
        return;

    const double dt = 1.0 / sampleRate;

    for (int i = 0; i < numSamples; ++i)
    {
        double raw;
        double noiseEnv = 1.0;
        if (modalSnapshot)
        {
            // struck modes ring on their own; Decay shapes only the noise
            double noise = noiseRandom.nextFloat() * 2.0f - 1.0f;
            noiseEnv = std::exp (-t / decayTau);
            raw = modal.process() + noise * noiseMixAmt * noiseEnv + crackBurst.process();
        }
        else
        {
            phase += bodyFreq * dt;
            if (phase >= 1.0)
                phase -= 1.0;
            double body = std::sin (2.0 * juce::MathConstants<double>::pi * phase);
            double noise = noiseRandom.nextFloat() * 2.0f - 1.0f;
            raw = body * (1.0 - noiseMixAmt) + noise * noiseMixAmt;
        }

        double high = raw - svfLow - svfQ * svfBand;
        svfBand += svfF * high;
        svfLow  += svfF * svfBand;

        // self-heal instead of staying silent forever if the filter
        // ever DOES diverge - see HiHatSynth::renderAdd's identical guard.
        if (! std::isfinite (svfLow) || ! std::isfinite (svfBand))
            svfLow = svfBand = 0.0;

        double ampEnv = modalSnapshot ? 1.0 : std::exp (-t / decayTau);
        double sample = svfLow * ampEnv * triggerGain;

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
        bool done = modalSnapshot ? (noiseEnv < 0.001 && t > 0.03 && ! modal.isRinging()) : ampEnv < 0.001;
        if (done)
        {
            active = false;
            break;
        }
    }
}
}
