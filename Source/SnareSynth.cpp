#include "SnareSynth.h"
#include <cmath>

namespace RawDub
{
namespace
{
// The Sweep engine's mapping from the snare's musical controls to a SweepSpec. The constants are the Snar5 fit (Alesis HR-16A Snar5 = the Aswad "Wrapped Up" snare):
// body 196.5 -> 111.7 Hz (pitch tau 71.8 ms, amplitude tau 61.4 ms, phase -1.126), a second mode at 2.21x (start) / 2.36x (end) of the first, tau 0.477x of the pitch
// tau, 0.0627x of its amplitude, 1.135x of its decay, phase -8.309; noise: highpass 714 Hz, two decays (tau1, 2.63 x tau1) with weight 0.0566 on the second.
// The balance: Noise Mix 0.3 gives the fitted levels (body 0.619, noise 0.130 on unit-variance white noise).
SweepSpec snareSweepSpec (double tuneHz, double dropSemitones, double dropMs, double ringMs, double noiseMix, double decayMs, double cutoffHz)
{
    constexpr double kBodyPerBalance = 0.619 / 0.7, kNoisePerBalance = 0.1303 / 0.3;
    const double nm = juce::jlimit (0.0, 1.0, noiseMix), bodyAmp = (1.0 - nm) * kBodyPerBalance;
    const double fEnd = tuneHz, fStart = tuneHz * std::pow (2.0, dropSemitones / 12.0), tp = std::max (0.001, dropMs * 0.001), ring = std::max (0.005, ringMs * 0.001);
    SweepSpec s;
    s.numModes = 2;
    s.modes[0] = { fStart, fEnd, tp, bodyAmp, ring, -1.12594 };
    s.modes[1] = { fStart * 2.2117, fEnd * 2.3621, tp * 0.47683, bodyAmp * 0.062684, ring * 1.13486, -8.30899 };
    const double tau1 = std::max (0.005, decayMs * 0.001);
    s.noise = { nm * kNoisePerBalance, tau1, tau1 * 2.6314, 0.056566, 713.97, cutoffHz >= 7990.0 ? 0.0 : cutoffHz };
    return s;
}
}

void SnareSynth::prepare (double newSampleRate)
{
    sampleRate = newSampleRate;
    layers.prepare (sampleRate);
    synthBuffer.assign (1024, 0.0);
    modal.prepare (sampleRate);
    crackBurst.prepare (sampleRate);
    sweep.prepare (sampleRate);
}

void SnareSynth::resetEngineToDefaults()
{
    tuneHz.store (180.0f);
    noiseMix.store (0.6f);
    cutoffHz.store (3000.0f);
    resonance.store (0.15f);
    decayMs.store (150.0f);
    drive.store (0.1f);
    engine.store (0);
    modeSet.store (0);
    ringMs.store (150.0f);
    crack.store (0.3f);
    dropSt.store (9.8f);
    dropMs.store (72.0f);
}

void SnareSynth::resetToDefaults()
{
    resetEngineToDefaults();
    layers.resetToDefaults();
}

void SnareSynth::silence()
{
    active = false;
    sweep.silence();
    declickActive = false;
    lastOutputSample = 0.0;
    layers.silence();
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
        case SnareParamID::Ring: return &ringMs;
        case SnareParamID::Crack: return &crack;
        case SnareParamID::Drop: return &dropSt;
        case SnareParamID::DropTime: return &dropMs;
        case SnareParamID::Count:       break;
    }
    return nullptr;
}

void SnareSynth::trigger (float levelGain, const SnareVoicingOverrides& overrides, int semitoneOffset)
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
    if (semitoneOffset != 0)                       // exactly the old value at 0: no multiplication happens
        tuneKnob *= (float) std::pow (2.0, (double) semitoneOffset / 12.0);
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
    sweepSnapshot = engine.load() == 2;
    if (sweepSnapshot)
        sweep.strike (snareSweepSpec ((double) tuneKnob, (double) pick (overrides.dropSt, dropSt), (double) pick (overrides.dropMs, dropMs), (double) pick (overrides.ringMs, ringMs),
                                      (double) noiseMixKnob, (double) decayKnob, (double) cutoffKnob));
    if (modalSnapshot)
    {
        modal.strike (modeSet.load(), bodyFreq, juce::jmax (0.005, (double) pick (overrides.ringMs, ringMs) / 1000.0), modalGain);
        crackBurst.strike (juce::jlimit (0.0, 1.0, (double) pick (overrides.crack, crack)));
    }

    layers.trigger (levelGain, pick (overrides.sampleLevel, layers.sampleLevel), pickParam (overrides.sampleTune, layers.sampleTune.load()),
                    pick (overrides.synthLevel, layers.synthLevel), pick (overrides.bits, layers.bits), pick (overrides.crushHz, layers.crushHz));
}

void SnareSynth::renderAdd (float* out, int numSamples, double vol)
{
    if (! active && ! layers.isRinging())
        return;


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
        if (sweepSnapshot)
        {
            double sample = sweep.process() * triggerGain * sweepGain;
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
                    declickActive = false;
            }
            out[i] = sample;
            lastOutputSample = sample;
            t += dt;
            if (! sweep.isRinging())
            {
                active = false;
                break;
            }
            continue;
        }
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
