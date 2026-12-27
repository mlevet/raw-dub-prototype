#include "KickSynth.h"
#include <cmath>

namespace RawDub
{
namespace
{
// one fixed seed for every hit - see KickSynth.h, "a drum machine, not a random one"
constexpr juce::int64 noiseSeed = 0x5eed;
constexpr double clickTau = 0.001;       // click burst length - a transient, not a layer you hear as a sound
constexpr double clickHighpassHz = 2000.0;
constexpr double knockQ = 0.35;          // SVF damping, fixed: moderate resonance, length comes from Knock Decay
// Rough level matching so Knock/Click at 1.0 sit around the body's level
// rather than far above/below it - band-passed/high-passed white noise
// loses most of its energy in the filter.
constexpr double knockGain = 3.0;
constexpr double clickGain = 1.5;
}

void KickSynth::prepare (double newSampleRate)
{
    sampleRate = newSampleRate;
    layers.prepare (sampleRate);
    synthBuffer.assign (1024, 0.0);
    sweepCore.prepare (sampleRate);
    // ~5 Hz DC blocker pole
    dcR = 1.0 - (2.0 * juce::MathConstants<double>::pi * 5.0 / sampleRate);
}

void KickSynth::resetEngineToDefaults()
{
    tuneHz.store (40.0f);
    punchMs.store (43.5f);
    decayMs.store (59.5f);
    drive.store (0.15f);
    cutoffHz.store (8000.0f);
    resonance.store (0.1f);
    sweepSemitones.store (23.6f);
    attackMs.store (25.0f);
    holdMs.store (9.5f);
    knockLevel.store (0.0f);
    knockHz.store (250.0f);
    knockDecayMs.store (25.0f);
    clickLevel.store (0.07f);
    asym.store (0.12f);
    engine.store (0);
    sweepPitch.store (60.0f);
    sweepNoise.store (0.15f);
    sweepNoiseDecay.store (40.0f);
    sweepTail.store (0.0f);
    sweepOvertone.store (2.0f);
    sweepOvertoneLevel.store (0.15f);
    sweepBodyShape.store (1.0f);
    sweepOvertoneDecay.store (0.5f);
    sweepHarmonics.store (0.0f);
    sweepSub.store (0.0f);
}

void KickSynth::resetToDefaults()
{
    resetEngineToDefaults();
    layers.resetToDefaults();
}

void KickSynth::silence()
{
    active = false;
    sweepCore.silence();
    declickActive = false;
    lastOutputSample = 0.0;
    layers.silence();
}

std::atomic<float>* KickSynth::getParam (KickParamID id)
{
    switch (id)
    {
        case KickParamID::Tune:       return &tuneHz;
        case KickParamID::Punch:      return &punchMs;
        case KickParamID::Decay:      return &decayMs;
        case KickParamID::Drive:      return &drive;
        case KickParamID::Cutoff:     return &cutoffHz;
        case KickParamID::Resonance:  return &resonance;
        case KickParamID::Sweep:      return &sweepSemitones;
        case KickParamID::Attack:     return &attackMs;
        case KickParamID::Hold:       return &holdMs;
        case KickParamID::KnockLevel: return &knockLevel;
        case KickParamID::KnockTune:  return &knockHz;
        case KickParamID::KnockDecay: return &knockDecayMs;
        case KickParamID::Click:      return &clickLevel;
        case KickParamID::Asym:       return &asym;
        case KickParamID::SweepPitch: return &sweepPitch;
        case KickParamID::SweepNoise: return &sweepNoise;
        case KickParamID::SweepNoiseDecay: return &sweepNoiseDecay;
        case KickParamID::SweepTail: return &sweepTail;
        case KickParamID::SweepOvertone: return &sweepOvertone;
        case KickParamID::SweepOvertoneLevel: return &sweepOvertoneLevel;
        case KickParamID::SweepBodyShape: return &sweepBodyShape;
        case KickParamID::SweepOvertoneDecay: return &sweepOvertoneDecay;
        case KickParamID::SweepHarmonics: return &sweepHarmonics;
        case KickParamID::SweepSub: return &sweepSub;
        case KickParamID::Count:      break;
    }
    return nullptr;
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

    auto pick = [] (float overrideValue, const std::atomic<float>& knob) { return (double) (overrideValue >= 0.0f ? overrideValue : knob.load()); };

    active = true;
    phase = 0.0;
    t = 0.0;
    bodyFreq = pick (overrides.tuneHz, tuneHz) * std::pow (2.0, semitoneOffset / 12.0);
    startFreq = bodyFreq * std::pow (2.0, juce::jlimit (0.0, 36.0, pick (overrides.sweepSemitones, sweepSemitones)) / 12.0);
    punchTau = juce::jmax (0.001, pick (overrides.punchMs, punchMs) / 1000.0);
    decayTau = juce::jmax (0.005, pick (overrides.decayMs, decayMs) / 1000.0);
    attackSeconds = juce::jmax (0.0, pick (overrides.attackMs, attackMs) / 1000.0);
    holdSeconds = juce::jmax (0.0, pick (overrides.holdMs, holdMs) / 1000.0);
    driveAmt = pick (overrides.drive, drive);
    asymBias = juce::jlimit (0.0, 1.0, pick (overrides.asym, asym));
    triggerGain = (double) levelGain;

    knockAmt = juce::jlimit (0.0, 1.0, pick (overrides.knockLevel, knockLevel));
    knockDecayTau = juce::jmax (0.002, pick (overrides.knockDecayMs, knockDecayMs) / 1000.0);
    double knockCentre = juce::jlimit (40.0, sampleRate * 0.45, pick (overrides.knockHz, knockHz));
    knockF = juce::jmin (2.0 * std::sin (juce::MathConstants<double>::pi * knockCentre / sampleRate), 1.9);
    knockLow = knockBand = 0.0;

    clickAmt = juce::jlimit (0.0, 1.0, pick (overrides.clickLevel, clickLevel));
    clickCoeff = 1.0 - std::exp (-2.0 * juce::MathConstants<double>::pi * clickHighpassHz / sampleRate);
    clickLp = 0.0;

    noise.setSeed (noiseSeed);

    layers.trigger (levelGain, (float) pick (overrides.sampleLevel, layers.sampleLevel), (float) pickParam (overrides.sampleTune, layers.sampleTune.load()),
                    (float) pick (overrides.synthLevel, layers.synthLevel), (float) pick (overrides.bits, layers.bits),
                    (float) pick (overrides.crushHz, layers.crushHz));

    // engage the DC blocker only when asymmetry is actually in use - see
    // dcBlockActive's comment. State carries over between hits while it
    // stays engaged (a blocker reset mid-tail would itself step).
    sweepSnapshot = engine.load() == 1;
    bool wantDcBlock = asymBias > 0.0 && ! sweepSnapshot;
    if (wantDcBlock && ! dcBlockActive)
        dcX = dcY = 0.0;
    dcBlockActive = wantDcBlock;

    double cutoff = juce::jlimit (40.0, sampleRate * 0.45, pick (overrides.cutoffHz, cutoffHz));
    double res = juce::jlimit (0.0, 0.95, pick (overrides.resonance, resonance));
    svfF = 2.0 * std::sin (juce::MathConstants<double>::pi * cutoff / sampleRate);
    // clamped well below the Chamberlin SVF's hard instability boundary
    // (f=2) - see HiHatSynth::trigger's comment for the full mechanism.
    svfF = juce::jmin (svfF, 1.9);
    svfQ = 1.0 - res;
    // reset every trigger - see class header comment on why (Kick
    // restarts cleanly per hit, unlike Snare/HiHat's carry-over filter).
    svfLow = 0.0;
    svfBand = 0.0;

    if (sweepSnapshot)
    {
        // Sweep engine: landing pitch, drop, drop time, body length, then the noise. The fixed parts come from the HR-16 kick/tom study
        // (high-pass 250 Hz, a faint second mode at 2.5x, two noise decays 1:3 with weight 0.1); see docs/architecture/DRUM_SWEEP_ENGINE.md.
        const double fEnd = juce::jlimit (20.0, 250.0, pick (overrides.sweepPitchHz, sweepPitch)) * std::pow (2.0, semitoneOffset / 12.0);
        const double fStart = fEnd * std::pow (2.0, juce::jlimit (0.0, 36.0, pick (overrides.sweepSemitones, sweepSemitones)) / 12.0);
        const double body = juce::jmax (0.005, pick (overrides.decayMs, decayMs) / 1000.0);
        SweepSpec s;
        s.numModes = 2;
        const double tailRatio = juce::jmax (1.0, 1.5 * body / punchTau);   // the slow part of the fall lasts 1.5x the Body
        const double tail = juce::jlimit (0.0, 1.0, pick (overrides.sweepTail, sweepTail)), ratio = juce::jlimit (1.2, 4.0, pick (overrides.sweepOvertone, sweepOvertone));
        const double shape = juce::jlimit (1.0, 3.0, pick (overrides.sweepBodyShape, sweepBodyShape));
        s.modes[0] = { fStart, fEnd, punchTau, 1.0, body, 0.0, tail, tailRatio, shape };
        s.modes[1] = { fStart * ratio, fEnd * ratio, punchTau, juce::jlimit (0.0, 0.5, pick (overrides.sweepOvertoneLevel, sweepOvertoneLevel)), body * juce::jlimit (0.3, 3.0, pick (overrides.sweepOvertoneDecay, sweepOvertoneDecay)), 0.0, tail, tailRatio, shape };
        const double harmonics = juce::jlimit (0.0, 0.3, pick (overrides.sweepHarmonics, sweepHarmonics));
        if (harmonics > 0.0)   // 2f and 3f follow the body exactly (same fall, same envelope): a richer waveform, not a separate partial
        {
            s.numModes = 4;
            s.modes[2] = { fStart * 2.0, fEnd * 2.0, punchTau, harmonics, body, 0.0, tail, tailRatio, shape };
            s.modes[3] = { fStart * 3.0, fEnd * 3.0, punchTau, harmonics * 1.2, body, 0.0, tail, tailRatio, shape };
        }
        const double subLevel = juce::jlimit (0.0, 0.5, pick (overrides.sweepSub, sweepSub));
        if (subLevel > 0.0)   // fixed 33 Hz, no fall, ~30 ms: measured on Tom5 (35.7 Hz) and Tom1 (30.3 Hz), -19 / -18 dB under the body
        {
            s.modes[s.numModes] = { 33.0, 33.0, 0.01, subLevel, 0.03, 0.0 };
            ++s.numModes;
        }
        s.click = { juce::jlimit (0.0, 1.0, pick (overrides.clickLevel, clickLevel)) * 3.0, 0.002, 600.0 };
        const double tau1 = juce::jmax (0.005, pick (overrides.sweepNoiseDecayMs, sweepNoiseDecay) / 1000.0);
        s.noise = { juce::jlimit (0.0, 1.0, pick (overrides.sweepNoise, sweepNoise)), tau1, tau1 * 3.0, 0.1, juce::jlimit (60.0, 250.0, 1.2 * fEnd), cutoff >= 7990.0 ? 0.0 : cutoff };
        sweepCore.strike (s);
    }
}

void KickSynth::renderAdd (float* out, int numSamples, double vol)
{
    if (! active && ! layers.isRinging())
        return;

    // read once per block, not per sample - Volume is a real-time mixing
    // control (unlike the voicing params, which only take effect on the
    // next trigger), but per-sample atomic reads would be wasteful

    // synth into synthBuffer chunk by chunk, then sample layer + Machine
    // + Volume on the way out (Sampler.h, DrumLayers)
    for (int done = 0; done < numSamples;)
    {
        int len = juce::jmin (numSamples - done, (int) synthBuffer.size());
        std::fill (synthBuffer.begin(), synthBuffer.begin() + len, 0.0);
        renderSynth (synthBuffer.data(), len);
        layers.mixAndAdd (synthBuffer.data(), out + done, len, vol);
        done += len;
    }
}

void KickSynth::renderSynth (double* out, int numSamples)
{
    if (! active)
        return;

    const double dt = 1.0 / sampleRate;

    for (int i = 0; i < numSamples; ++i)
    {
        if (sweepSnapshot)
        {
            double sample = sweepCore.process() * triggerGain;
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
            if (! sweepCore.isRinging())
            {
                active = false;
                break;
            }
            continue;
        }
        // Body. Exponential sweep in Hz from startFreq down to bodyFreq -
        // the pre-layers formula exactly, which had startFreq = 2 * end.
        double pitchEnv = std::exp (-t / punchTau);
        double freq = bodyFreq + (startFreq - bodyFreq) * pitchEnv;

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

        // Attack (raised cosine, zero slope at both ends) -> Hold -> Decay.
        // With Attack and Hold at 0 this is exactly the old exp(-t/decay).
        double ampEnv;
        if (t < attackSeconds)
            ampEnv = 0.5 - 0.5 * std::cos (juce::MathConstants<double>::pi * t / attackSeconds);
        else if (t < attackSeconds + holdSeconds)
            ampEnv = 1.0;
        else
            ampEnv = std::exp (-(t - attackSeconds - holdSeconds) / decayTau);

        double sample = svfLow * ampEnv;

        // Knock + Click - only pull noise when a layer is actually on, so
        // the generator's sequence (and the cost) stays out of plain kicks
        double knockEnv = 0.0;
        if (knockAmt > 0.0 || clickAmt > 0.0)
        {
            double n = noise.nextDouble() * 2.0 - 1.0;

            if (knockAmt > 0.0)
            {
                double kHigh = n - knockLow - knockQ * knockBand;
                knockBand += knockF * kHigh;
                knockLow  += knockF * knockBand;
                if (! std::isfinite (knockLow) || ! std::isfinite (knockBand))
                    knockLow = knockBand = 0.0;
                knockEnv = std::exp (-t / knockDecayTau);
                sample += knockBand * knockEnv * knockAmt * knockGain;
            }

            if (clickAmt > 0.0)
            {
                clickLp += clickCoeff * (n - clickLp);
                sample += (n - clickLp) * std::exp (-t / clickTau) * clickAmt * clickGain;
            }
        }

        sample *= triggerGain;

        if (driveAmt > 0.0001)
        {
            double k = 1.0 + driveAmt * 6.0;
            sample = std::tanh (sample * k) / std::tanh (k);
        }

        // Asym: a squared term on top of the (symmetric) saturation adds a
        // 2nd harmonic proportional to Asym and to level - a sine of
        // amplitude A gets H2/H1 = asym*A/2, so Jungle Dub's -10 dB H2 is
        // Asym ~0.6 at full level. Dividing by (1 + asym) keeps a
        // full-scale positive peak at full scale; the square's DC goes
        // through the blocker below. A biased tanh was tried first and
        // rejected: at high Drive it flattens one half almost completely.
        if (asymBias > 0.0)
            sample = (sample + asymBias * sample * sample) / (1.0 + asymBias);

        if (dcBlockActive)
        {
            double y = sample - dcX + dcR * dcY;
            dcX = sample;
            dcY = y;
            sample = y;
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
        bool bodyDone = t > attackSeconds + holdSeconds && ampEnv < 0.001;
        bool knockDone = knockAmt <= 0.0 || knockEnv < 0.001;
        if (bodyDone && knockDone)
        {
            active = false;
            break;
        }
    }
}
}
