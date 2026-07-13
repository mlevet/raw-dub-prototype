#include "KickSynth.h"
#include <cmath>

namespace RawDub
{
void KickSynth::prepare (double newSampleRate)
{
    sampleRate = newSampleRate;
}

void KickSynth::resetToDefaults()
{
    tuneHz.store (60.0f);
    punchMs.store (40.0f);
    decayMs.store (220.0f);
    drive.store (0.2f);
    cutoffHz.store (8000.0f);
    resonance.store (0.1f);
    volume.store (1.0f);
    muted.store (false);
    delaySend.store (0.0f);
}

void KickSynth::trigger (int semitoneOffset, float levelGain, const KickVoicingOverrides& overrides)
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
    startFreq = (double) tuneKnob * std::pow (2.0, semitoneOffset / 12.0);
    endFreq = startFreq * 0.5;
    float punchKnob = (overrides.punchMs >= 0.0f) ? overrides.punchMs : punchMs.load();
    punchTau = juce::jmax (0.001, (double) punchKnob / 1000.0);
    float decayKnob = (overrides.decayMs >= 0.0f) ? overrides.decayMs : decayMs.load();
    decayTau = juce::jmax (0.005, (double) decayKnob / 1000.0);
    float driveKnob = (overrides.drive >= 0.0f) ? overrides.drive : drive.load();
    driveAmt = (double) driveKnob;
    triggerGain = (double) levelGain;

    float cutoffKnob = (overrides.cutoffHz >= 0.0f) ? overrides.cutoffHz : cutoffHz.load();
    double cutoff = juce::jlimit (40.0, sampleRate * 0.45, (double) cutoffKnob);
    float resonanceKnob = (overrides.resonance >= 0.0f) ? overrides.resonance : resonance.load();
    double res = juce::jlimit (0.0, 0.95, (double) resonanceKnob);
    svfF = 2.0 * std::sin (juce::MathConstants<double>::pi * cutoff / sampleRate);
    // clamped well below the Chamberlin SVF's hard instability boundary
    // (f=2) - see HiHatSynth::trigger's comment for the full mechanism.
    svfF = juce::jmin (svfF, 1.9);
    svfQ = 1.0 - res;
    // reset every trigger - see class header comment on why (Kick
    // restarts cleanly per hit, unlike Snare/HiHat's carry-over filter).
    svfLow = 0.0;
    svfBand = 0.0;
}

void KickSynth::renderAdd (float* out, int numSamples)
{
    if (! active)
        return;

    const double dt = 1.0 / sampleRate;
    // read once per block, not per sample - Volume is a real-time mixing
    // control (unlike the voicing params, which only take effect on the
    // next trigger), but per-sample atomic reads would be wasteful
    const double vol = muted.load() ? 0.0 : (double) volume.load();

    for (int i = 0; i < numSamples; ++i)
    {
        double pitchEnv = std::exp (-t / punchTau);
        double freq = endFreq + (startFreq - endFreq) * pitchEnv;

        phase += freq * dt;
        if (phase >= 1.0)
            phase -= 1.0;

        double s = std::sin (2.0 * juce::MathConstants<double>::pi * phase);

        // lowpass over the raw oscillator, before the amplitude envelope
        // - same ordering as SnareSynth (filter shapes the source, THEN
        // the envelope shapes loudness), see class header comment.
        double high = s - svfLow - svfQ * svfBand;
        svfBand += svfF * high;
        svfLow  += svfF * svfBand;
        // self-heal instead of staying silent for the rest of this note
        // if the filter ever diverges - see HiHatSynth::renderAdd's
        // identical guard.
        if (! std::isfinite (svfLow) || ! std::isfinite (svfBand))
            svfLow = svfBand = 0.0;

        double ampEnv = std::exp (-t / decayTau);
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

        out[i] += (float) (sample * vol);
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