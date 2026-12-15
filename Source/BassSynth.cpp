#include "BassSynth.h"
#include <cmath>

namespace RawDub
{
namespace
{
constexpr double twoPi = 2.0 * juce::MathConstants<double>::pi;
constexpr double analogStage2Damping = 1.414; // second 24 dB stage, no resonance of its own
constexpr double driftSmoothingSeconds = 0.5;
}

void BassSynth::prepare (double newSampleRate)
{
    sampleRate = newSampleRate;
}

void BassSynth::resetToDefaults()
{
    tuneHz.store (55.0f);
    drive.store (0.15f);
    cutoffHz.store (1200.0f);
    resonance.store (0.1f);
    decayMs.store (2000.0f);
    useAMMode.store (false);
    amRatio.store (1.0f);
    amDepth.store (0.8f);
    volume.store (1.0f);
    muted.store (false);
    pitchEnvAmount.store (0.5f);
    pitchEnvDecayMs.store (100.0f);
    filterEnvAmount.store (300.0f);
    filterEnvDecayMs.store (60.0f);
    driveTransientAmount.store (0.06f);
    delaySend.store (0.0f);
    engine.store ((int) BassEngine::Classic);
    warmth.store (0.12f);
    color.store (0.3f);
    colorEnv.store (0.0f);
    colorDecayMs.store (150.0f);
    sub.store (0.0f);
    ratio.store (1.0f);
    feedback.store (0.0f);
    legato.store (false);
    glideMs.store (0.0f);
    driftCents.store (0.0f);
}

std::atomic<float>* BassSynth::getParam (BassParamID id)
{
    switch (id)
    {
        case BassParamID::Tune:                 return &tuneHz;
        case BassParamID::Drive:                return &drive;
        case BassParamID::Cutoff:               return &cutoffHz;
        case BassParamID::Resonance:            return &resonance;
        case BassParamID::Length:               return &decayMs;
        case BassParamID::AmDepth:              return &amDepth;
        case BassParamID::PitchEnvAmount:       return &pitchEnvAmount;
        case BassParamID::PitchEnvDecay:        return &pitchEnvDecayMs;
        case BassParamID::FilterEnvAmount:      return &filterEnvAmount;
        case BassParamID::FilterEnvDecay:       return &filterEnvDecayMs;
        case BassParamID::DriveTransientAmount: return &driveTransientAmount;
        case BassParamID::DelaySend:            return &delaySend;
        case BassParamID::Warmth:               return &warmth;
        case BassParamID::Color:                return &color;
        case BassParamID::ColorEnv:             return &colorEnv;
        case BassParamID::ColorDecay:           return &colorDecayMs;
        case BassParamID::Sub:                  return &sub;
        case BassParamID::Ratio:                return &ratio;
        case BassParamID::Feedback:             return &feedback;
        case BassParamID::Glide:                return &glideMs;
        case BassParamID::Drift:                return &driftCents;
        case BassParamID::Count:                break;
    }
    return nullptr;
}

void BassSynth::trigger (int semitoneOffset, float levelGain, const BassVoicingOverrides& overrides)
{
    if (active)
    {
        // Legato: the previous note is still holding (not choking, not
        // releasing) - keep the same oscillator, filter and amplitude
        // running, just move to the new note (gliding if Glide > 0),
        // re-fire the filter/colour envelopes and restart the hold.
        if (legato.load() && ! choking && t < attackTau + holdSeconds)
        {
            snapshotVoicing (semitoneOffset, levelGain, overrides);
            pitchEnvAmountSnapshot = 0.0; // no pitch blip inside a legato phrase
            t = attackTau;                // amplitude already up: straight into the new hold
            envT = 0.0;
            return;
        }

        // proper monophonic stop-then-start: don't touch anything yet,
        // just remember what the new note should be and start choking
        // the current one out. applyTrigger() runs once the choke
        // actually finishes (see renderAdd). The override values must be
        // remembered too, not re-read from the current Global Pattern
        // later - by the time the choke finishes, playback may have
        // moved past the pattern this note actually belongs to.
        choking = true;
        chokeStartAmp = currentAmpEnv;
        chokeT = 0.0;
        pendingSemitoneOffset = semitoneOffset;
        pendingLevelGain = levelGain;
        pendingOverrides = overrides;
        return;
    }

    applyTrigger (semitoneOffset, levelGain, overrides);
}

void BassSynth::applyTrigger (int semitoneOffset, float levelGain, const BassVoicingOverrides& overrides)
{
    active = true;
    choking = false;
    phase = 0.0;
    modPhase = 0.0;
    subPhase = 0.0;
    lastMod = 0.0;
    t = 0.0;
    envT = 0.0;
    svfLow = 0.0;
    svfBand = 0.0;
    svf2Low = 0.0;
    svf2Band = 0.0;

    snapshotVoicing (semitoneOffset, levelGain, overrides);
    glideFreq = freq; // a fresh note starts on its pitch - Glide is for legato only
}

void BassSynth::snapshotVoicing (int semitoneOffset, float levelGain, const BassVoicingOverrides& overrides)
{
    auto pick = [] (float overrideValue, const std::atomic<float>& knob) { return (double) (overrideValue >= 0.0f ? overrideValue : knob.load()); };

    freq = pick (overrides.tuneHz, tuneHz) * std::pow (2.0, semitoneOffset / 12.0);

    pitchEnvAmountSnapshot = juce::jlimit (0.0, 12.0, pick (overrides.pitchEnvAmount, pitchEnvAmount));
    pitchEnvDecaySecondsSnapshot = juce::jmax (0.005, pick (overrides.pitchEnvDecayMs, pitchEnvDecayMs) / 1000.0);

    holdSeconds = juce::jmax (0.02, pick (overrides.decayMs, decayMs) / 1000.0);
    triggerGain = (double) levelGain;

    driveAmt = pick (overrides.drive, drive);
    driveTransientAmountSnapshot = juce::jlimit (0.0, 1.0, pick (overrides.driveTransientAmount, driveTransientAmount));

    amModeSnapshot = useAMMode.load();
    amRatioSnapshot = (double) amRatio.load();
    amDepthSnapshot = juce::jlimit (0.0, 1.0, pick (overrides.amDepth, amDepth));

    // svfF itself is now computed fresh every sample in renderAdd,
    // since Filter Envelope makes the effective cutoff move within the
    // note - only the resolved base value is snapshotted here.
    baseCutoffSnapshot = juce::jlimit (20.0, sampleRate * 0.45, pick (overrides.cutoffHz, cutoffHz));
    filterEnvAmountSnapshot = juce::jlimit (0.0, 3000.0, pick (overrides.filterEnvAmount, filterEnvAmount));
    filterEnvDecaySecondsSnapshot = juce::jmax (0.005, pick (overrides.filterEnvDecayMs, filterEnvDecayMs) / 1000.0);

    double res = juce::jlimit (0.0, 0.95, pick (overrides.resonance, resonance));
    svfQ = 1.0 - res;

    engineSnapshot = juce::jlimit (0, (int) BassEngine::Count - 1, engine.load());
    // key tracking on the new engines: their Cutoff is the cutoff for a C3
    // note and follows the note played, so a filter set just above the
    // fundamental (where the reference basslines sit) stays there across
    // the whole line instead of choking its higher notes. Classic keeps
    // its fixed cutoff.
    if (engineSnapshot != (int) BassEngine::Classic)
        baseCutoffSnapshot = juce::jlimit (20.0, sampleRate * 0.45, baseCutoffSnapshot * freq / cutoffReferenceHz);
    // rounded to 1e-6 so the shipped 0.12f knob is exactly the 0.12 the
    // Classic voice always used (bit-identical old projects)
    warmthSnapshot = std::round (juce::jlimit (0.0, 1.0, pick (overrides.warmth, warmth)) * 1.0e6) / 1.0e6;
    colorSnapshot = juce::jlimit (0.0, 1.0, pick (overrides.color, color));
    colorEnvSnapshot = juce::jlimit (0.0, 1.0, pick (overrides.colorEnv, colorEnv));
    colorDecaySecondsSnapshot = juce::jmax (0.005, pick (overrides.colorDecayMs, colorDecayMs) / 1000.0);
    subSnapshot = juce::jlimit (0.0, 1.0, pick (overrides.sub, sub));
    ratioSnapshot = juce::jlimit (0.25, 16.0, pick (overrides.ratio, ratio));
    feedbackSnapshot = juce::jlimit (0.0, 1.0, pick (overrides.feedback, feedback));
    glideSecondsSnapshot = juce::jmax (0.0, pick (overrides.glideMs, glideMs) / 1000.0);
    driftSnapshot = juce::jlimit (0.0, 100.0, pick (overrides.driftCents, driftCents));
}

// 2-sample polynomial band-limited step correction (standard polyBLEP)
double BassSynth::polyBlep (double ph, double inc) const
{
    if (ph < inc)
    {
        ph /= inc;
        return ph + ph - ph * ph - 1.0;
    }
    if (ph > 1.0 - inc)
    {
        ph = (ph - 1.0) / inc;
        return ph * ph + ph + ph + 1.0;
    }
    return 0.0;
}

void BassSynth::renderAdd (float* out, int numSamples)
{
    if (! active)
        return;

    const double dt = 1.0 / sampleRate;
    // read once per block, not per sample - Volume is a real-time mixing
    // control (unlike the voicing params, which only take effect on the
    // next trigger via applyTrigger's snapshots)
    const double vol = muted.load() ? 0.0 : (double) volume.load();
    const auto eng = (BassEngine) engineSnapshot;
    const double glideCoeff = glideSecondsSnapshot > 0.0 ? 1.0 - std::exp (-dt / (glideSecondsSnapshot / 3.0)) : 1.0;

    for (int i = 0; i < numSamples; ++i)
    {
        // Glide (legato notes only - a fresh note sets glideFreq = freq)
        if (glideFreq != freq)
            glideFreq += (freq - glideFreq) * glideCoeff;

        // Phase 1 of BASS_DUB_PRESSURE_ANALYSIS.txt: transient pitch
        // drop, exponential decay to the stable target frequency -
        // starts at the full amount at the (re)trigger and is
        // essentially gone within a few decay-time-constants, never
        // touching the sustained pitch. Computed once per sample and
        // applied to BOTH the oscillator and (if active) the AM/FM
        // modulator, so the modulator's harmonic lock to the
        // fundamental holds even while the pitch is still bending.
        double pitchEnvSemitones = pitchEnvAmountSnapshot * std::exp (-envT / pitchEnvDecaySecondsSnapshot);
        double freqEffective = glideFreq * std::pow (2.0, pitchEnvSemitones / 12.0);

        if (driftSnapshot > 0.0)
        {
            // slow random wander: a new target every 0.4-1.2 s, smoothed
            driftCountdown -= dt;
            if (driftCountdown <= 0.0)
            {
                driftTarget = (driftRandom.nextDouble() * 2.0 - 1.0) * driftSnapshot;
                driftCountdown = 0.4 + 0.8 * driftRandom.nextDouble();
            }
            driftValue += (driftTarget - driftValue) * (dt / driftSmoothingSeconds);
            freqEffective *= std::pow (2.0, driftValue / 1200.0);
        }

        const double inc = freqEffective * dt;
        phase += inc;
        if (phase >= 1.0)
            phase -= 1.0;

        double voiced;
        double transientDrive = driveTransientAmountSnapshot * std::exp (-envT / transientDriveDecaySeconds);
        double driveEffective = juce::jlimit (0.0, 1.0, driveAmt + transientDrive);

        if (eng == BassEngine::Classic)
        {
            double osc = std::sin (twoPi * phase);

            if (amModeSnapshot)
            {
                // Research A/B mode: locked audio-rate amplitude modulation
                // instead of Drive. Modulator is locked to freq*amRatio (a
                // small set of simple ratios only - see BassSynth.h) so
                // sidebands land exactly on harmonics - no detune, no free
                // rate, no gong/metallic inharmonicity. Bypasses Drive and
                // the warmth entirely so the two mechanisms are
                // compared cleanly, never stacked.
                modPhase += freqEffective * amRatioSnapshot * dt;
                if (modPhase >= 1.0)
                    modPhase -= 1.0;

                double modulator = std::sin (twoPi * modPhase);
                double amFactor = 1.0 - amDepthSnapshot * 0.5 + amDepthSnapshot * 0.5 * modulator;
                // fixed makeup gain - see amMakeupGainDb/amMakeupGain in BassSynth.h
                voiced = osc * amFactor * amMakeupGain;
            }
            else
            {
                // One source: a sine, not a mathematically pure one - a
                // small 2nd-harmonic component (sin^2(x) = 0.5 - 0.5cos(2x),
                // Warmth, 0.12 by default) gives the filter something to act
                // on regardless of Drive, without adding Drive's own
                // odd-harmonic character. Computed from the pure sine and
                // added AFTER Drive's tanh stage, not fed into it - feeding
                // it into Drive generated intermodulation that read as
                // "digital dirtiness". Drive is briefly richer during the
                // attack (Experiment C, driveTransientAmount).
                double shaped = osc;
                if (driveEffective > 0.0001)
                {
                    double k = 1.0 + driveEffective * 12.0;
                    shaped = std::tanh (osc * k) / std::tanh (k);
                }

                double warmthTerm = osc * osc - 0.5;
                voiced = shaped + warmthSnapshot * warmthTerm;
            }
        }
        else
        {
            double colorEffective = juce::jlimit (0.0, 1.0, colorSnapshot + colorEnvSnapshot * std::exp (-envT / colorDecaySecondsSnapshot));
            double x;
            double subOut = 0.0; // Analog's sub: mixed in AFTER Drive/Warmth, see below

            if (eng == BassEngine::Analog)
            {
                // saw -> square morph by Color, plus a sub-octave square
                double saw = 2.0 * phase - 1.0 - polyBlep (phase, inc);
                double half = phase + 0.5 >= 1.0 ? phase - 0.5 : phase + 0.5;
                double square = (phase < 0.5 ? 1.0 : -1.0) + polyBlep (phase, inc) - polyBlep (half, inc);

                subPhase += inc * 0.5;
                if (subPhase >= 1.0)
                    subPhase -= 1.0;
                double subHalf = subPhase + 0.5 >= 1.0 ? subPhase - 0.5 : subPhase + 0.5;
                double subSquare = (subPhase < 0.5 ? 1.0 : -1.0) + polyBlep (subPhase, inc * 0.5) - polyBlep (subHalf, inc * 0.5);

                x = 0.7 * (saw * (1.0 - colorEffective) + square * colorEffective);
                // kept out of the nonlinear stages: driven/squared together
                // with the main oscillator, the sub's products land on the
                // fundamental and cancel or reinforce it depending on the
                // note (measured: H2 louder than H1 on some notes)
                subOut = 0.7 * subSnapshot * subSquare;
            }
            else if (eng == BassEngine::PD)
            {
                // CZ-style: the phase runs fast up to the knee then slow - a
                // sine at knee 0.5 (Color 0), increasingly saw-like as the
                // knee moves toward 0
                double knee = 0.5 - 0.48 * colorEffective;
                double warped = phase < knee ? 0.5 * phase / knee : 0.5 + 0.5 * (phase - knee) / (1.0 - knee);
                x = -std::cos (twoPi * warped);
            }
            else // FM
            {
                modPhase += freqEffective * ratioSnapshot * dt;
                if (modPhase >= 1.0)
                    modPhase -= std::floor (modPhase);
                double modulator = std::sin (twoPi * modPhase + feedbackSnapshot * 1.5 * lastMod);
                lastMod = modulator;
                x = std::sin (twoPi * phase + colorEffective * 6.0 * modulator);
            }

            if (driveEffective > 0.0001)
            {
                double k = 1.0 + driveEffective * 12.0;
                x = std::tanh (x * k) / std::tanh (k);
            }

            // Warmth on any waveform: x + w*(x^2 - 0.5); the square's DC is
            // removed by a ~5 Hz blocker (pure tone engines have none to
            // remove, but saws/squares do)
            double warm = x + warmthSnapshot * (x * x - 0.5) + subOut;
            double blocked = warm - dcX + (1.0 - twoPi * 5.0 * dt) * dcY;
            dcX = warm;
            dcY = blocked;
            // fixed trim: sub + resonance peak ~3 dB over Classic at matched
            // loudness - keeps the new engines level with it, see engineTrim
            voiced = blocked * engineTrim;
        }

        // Filter Envelope: cutoff opens above baseCutoffSnapshot at note
        // onset and exponentially decays back down - same shape as the
        // pitch envelope above, a second facet of the same transient
        // behaviour, never touching the sustained cutoff once settled.
        // Recomputed every sample (unlike a static filter, which only
        // needs its coefficient once per trigger) because the cutoff
        // itself is moving during the note, not just at the start.
        double filterEnvHz = filterEnvAmountSnapshot * std::exp (-envT / filterEnvDecaySecondsSnapshot);
        double cutoffEffective = juce::jlimit (20.0, sampleRate * 0.45, baseCutoffSnapshot + filterEnvHz);
        svfF = 2.0 * std::sin (juce::MathConstants<double>::pi * cutoffEffective / sampleRate);
        // Clamped well below the Chamberlin SVF's hard instability
        // boundary (f=2) - see HiHatSynth::trigger's comment for the
        // full mechanism. Bass resets svfLow/svfBand on every fresh
        // trigger (unlike Snare/HiHat) so a divergence here can't lock up
        // future notes, but it would still blow up audibly for the
        // rest of the current note - not reachable with today's
        // Cutoff/Filter-Envelope ranges, but cheap insurance against it
        // becoming reachable later.
        svfF = juce::jmin (svfF, 1.9);

        double high = voiced - svfLow - svfQ * svfBand;
        svfBand += svfF * high;
        svfLow  += svfF * svfBand;

        // self-heal instead of blowing up for the rest of this note if
        // the filter ever DOES diverge - see HiHatSynth::renderAdd's
        // identical guard.
        if (! std::isfinite (svfLow) || ! std::isfinite (svfBand))
            svfLow = svfBand = 0.0;

        double filtered = svfLow;
        if (eng == BassEngine::Analog)
        {
            // second stage: 24 dB/oct overall, resonance from stage one only.
            // Its coefficient is capped: with this damping a Chamberlin SVF
            // goes unstable above f ~ 0.586 (~4 kHz at 44.1k) - only
            // reachable with high Cutoff on high notes (key tracking)
            double f2 = juce::jmin (svfF, 0.55);
            double high2 = svfLow - svf2Low - analogStage2Damping * svf2Band;
            svf2Band += f2 * high2;
            svf2Low  += f2 * svf2Band;
            if (! std::isfinite (svf2Low) || ! std::isfinite (svf2Band))
                svf2Low = svf2Band = 0.0;
            filtered = svf2Low;
        }

        if (choking)
        {
            // continue the SAME oscillator/filter (not reset) but force
            // amplitude into a fast, smooth (raised-cosine, no kink)
            // release to true silence, starting from wherever the
            // envelope actually was - never a jump, always a real stop.
            double blend = chokeT / chokeTau;
            double envMult = chokeStartAmp * (0.5 + 0.5 * std::cos (juce::MathConstants<double>::pi * blend));
            currentAmpEnv = envMult;

            out[i] += (float) (filtered * envMult * triggerGain * outputGain * vol);

            chokeT += dt;
            if (chokeT >= chokeTau)
                applyTrigger (pendingSemitoneOffset, pendingLevelGain, pendingOverrides);

            continue;
        }

        double ampEnv;
        if (t < attackTau)
        {
            // quadratic ease-out: steep initial rise (2x a linear ramp's
            // slope at t=0) instead of a symmetric S-curve's zero slope
            // at the very start - asserts itself immediately, still
            // lands with zero slope into the hold (no corner/click)
            double x = t / attackTau;
            ampEnv = 1.0 - (1.0 - x) * (1.0 - x);
        }
        else if (t < attackTau + holdSeconds)
        {
            ampEnv = 1.0;
        }
        else if (t < attackTau + holdSeconds + releaseTau)
        {
            // raised-cosine, same family as the attack curve: zero slope
            // at both ends, so it leaves Hold's flat 1.0 with no kink and
            // lands on exactly 0 with no kink either. A plain exponential
            // has maximum slope right at this boundary - a measured
            // derivative discontinuity (0 -> ~-10/s) that was audible as
            // a tick on every note reaching its natural release.
            double releaseProgress = (t - attackTau - holdSeconds) / releaseTau;
            ampEnv = 0.5 + 0.5 * std::cos (juce::MathConstants<double>::pi * releaseProgress);
        }
        else
        {
            ampEnv = 0.0;
        }

        currentAmpEnv = ampEnv;

        double sample = filtered * ampEnv * triggerGain * outputGain;
        out[i] += (float) (sample * vol);

        t += dt;
        envT += dt;
        if (t >= attackTau + holdSeconds + releaseTau)
        {
            active = false;
            break;
        }
    }
}
}
