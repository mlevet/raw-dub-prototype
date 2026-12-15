#include "LeadSynth.h"
#include <cmath>

namespace RawDub
{
namespace
{
constexpr double twoPi = 2.0 * juce::MathConstants<double>::pi;
constexpr double envelopeDecaySeconds = 0.15;  // Filter Env / Color Env fall back over this
constexpr double vibratoFadeSeconds = 0.25;    // vibrato fades in after the attack
constexpr double outputTrim = 0.6;
// Cutoff is the cutoff for a C4 and follows the note played (key
// tracking), so a filter set close to the line's harmonics stays there
// across a two-octave melody instead of choking its higher notes
constexpr double cutoffReferenceHz = 261.626;
}

void LeadSynth::prepare (double newSampleRate)
{
    sampleRate = newSampleRate;
    sampleVoice.prepare (sampleRate);
    scratch.assign (1024, 0.0);
}

void LeadSynth::resetToDefaults()
{
    engine.store ((int) LeadEngine::Analog);
    legato.store (true);
    tuneHz.store (392.0f);
    color.store (0.0f);
    colorEnv.store (0.0f);
    ratio.store (1.0f);
    cutoffHz.store (3000.0f);
    resonance.store (0.2f);
    filterEnv.store (1000.0f);
    attackMs.store (50.0f);
    lengthMs.store (200.0f);
    releaseMs.store (80.0f);
    glideMs.store (30.0f);
    vibratoCents.store (0.0f);
    vibratoHz.store (5.0f);
    drive.store (0.1f);
    volume.store (0.7f);
    muted.store (false);
    delaySend.store (0.25f);
    sample.clear();
}

std::atomic<float>* LeadSynth::getParam (LeadParamID id)
{
    switch (id)
    {
        case LeadParamID::Tune:         return &tuneHz;
        case LeadParamID::Color:        return &color;
        case LeadParamID::ColorEnv:     return &colorEnv;
        case LeadParamID::Ratio:        return &ratio;
        case LeadParamID::Cutoff:       return &cutoffHz;
        case LeadParamID::Resonance:    return &resonance;
        case LeadParamID::FilterEnv:    return &filterEnv;
        case LeadParamID::Attack:       return &attackMs;
        case LeadParamID::Length:       return &lengthMs;
        case LeadParamID::Release:      return &releaseMs;
        case LeadParamID::Glide:        return &glideMs;
        case LeadParamID::VibratoDepth: return &vibratoCents;
        case LeadParamID::VibratoRate:  return &vibratoHz;
        case LeadParamID::Drive:        return &drive;
        case LeadParamID::DelaySend:    return &delaySend;
        case LeadParamID::Count:        break;
    }
    return nullptr;
}

double LeadSynth::polyBlep (double ph, double inc) const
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

void LeadSynth::trigger (int semitoneOffset, float levelGain, const LeadVoicingOverrides& overrides)
{
    auto pick = [] (float overrideValue, const std::atomic<float>& knob) { return (double) (overrideValue >= 0.0f ? overrideValue : knob.load()); };

    freq = pick (overrides.tuneHz, tuneHz) * std::pow (2.0, semitoneOffset / 12.0);
    colorAmt = juce::jlimit (0.0, 1.0, pick (overrides.color, color));
    colorEnvAmt = juce::jlimit (0.0, 1.0, pick (overrides.colorEnv, colorEnv));
    ratioAmt = juce::jlimit (0.25, 16.0, pick (overrides.ratio, ratio));
    cutoffAmt = juce::jlimit (40.0, 20000.0, pick (overrides.cutoffHz, cutoffHz));
    resAmt = juce::jlimit (0.0, 0.95, pick (overrides.resonance, resonance));
    filterEnvAmt = juce::jlimit (0.0, 10000.0, pick (overrides.filterEnv, filterEnv));
    attackSeconds = juce::jmax (0.001, pick (overrides.attackMs, attackMs) / 1000.0);
    holdSeconds = juce::jmax (0.0, pick (overrides.lengthMs, lengthMs) / 1000.0);
    releaseSeconds = juce::jmax (0.002, pick (overrides.releaseMs, releaseMs) / 1000.0);
    double glideSeconds = juce::jmax (0.0, pick (overrides.glideMs, glideMs) / 1000.0);
    glideCoeff = glideSeconds > 0.0 ? 1.0 - std::exp (-1.0 / (glideSeconds / 3.0 * sampleRate)) : 1.0;
    vibratoCentsAmt = juce::jlimit (0.0, 200.0, pick (overrides.vibratoCents, vibratoCents));
    vibratoHzAmt = juce::jlimit (0.1, 15.0, pick (overrides.vibratoHz, vibratoHz));
    driveAmt = juce::jlimit (0.0, 1.0, pick (overrides.drive, drive));
    triggerGain = (double) levelGain;

    bool holding = active && t < attackSeconds + holdSeconds;
    if (legato.load() && holding)
    {
        // legato: keep sounding, slide to the new pitch, restart the hold
        t = attackSeconds;
        envT = 0.0;
        return;
    }

    // a fresh attack starts from wherever the amplitude is (no click, no
    // choke gap), on its own pitch - Glide is for legato notes only
    engineSnapshot = juce::jlimit (0, (int) LeadEngine::Count - 1, engine.load());
    ampStart = active ? currentAmp : 0.0;
    if (! active)
    {
        phase = modPhase = vibPhase = 0.0;
        ic1a = ic2a = ic1b = ic2b = 0.0;
    }
    glideFreq = freq;
    t = 0.0;
    envT = 0.0;
    active = true;

    playingZone = nullptr;
    if (engineSnapshot == (int) LeadEngine::Sampler)
        if (const auto* set = sample.set.load())
            if ((playingZone = set->zoneFor (freq)) != nullptr)
                sampleVoice.start (playingZone, SampleSlot::speedFor (*playingZone, freq), 1.0f, 0.0);
}

void LeadSynth::renderAdd (float* out, int numSamples)
{
    if (! active)
        return;

    const double dt = 1.0 / sampleRate;
    const double vol = muted.load() ? 0.0 : (double) volume.load();
    const auto eng = (LeadEngine) engineSnapshot;

    for (int done = 0; done < numSamples && active;)
    {
        int len = juce::jmin (numSamples - done, (int) scratch.size());
        std::fill (scratch.begin(), scratch.begin() + len, 0.0);
        if (eng == LeadEngine::Sampler && playingZone != nullptr)
        {
            // retune per block for glide / vibrato (block-rate is plenty for both)
            double vib = vibratoCentsAmt * juce::jlimit (0.0, 1.0, (envT - attackSeconds) / vibratoFadeSeconds) * std::sin (twoPi * vibPhase);
            sampleVoice.setSpeed (SampleSlot::speedFor (*playingZone, glideFreq * std::pow (2.0, vib / 1200.0)));
            sampleVoice.renderAdd (scratch.data(), len);
        }

        for (int i = 0; i < len; ++i)
        {
            if (glideFreq != freq)
                glideFreq += (freq - glideFreq) * glideCoeff;

            vibPhase += vibratoHzAmt * dt;
            if (vibPhase >= 1.0)
                vibPhase -= 1.0;
            double vibAmount = vibratoCentsAmt * juce::jlimit (0.0, 1.0, (envT - attackSeconds) / vibratoFadeSeconds);
            double f = vibAmount > 0.0 ? glideFreq * std::pow (2.0, vibAmount * std::sin (twoPi * vibPhase) / 1200.0) : glideFreq;
            double inc = f * dt;
            double envDecay = std::exp (-envT / envelopeDecaySeconds);
            double colorNow = juce::jlimit (0.0, 1.0, colorAmt + colorEnvAmt * envDecay);

            double x = 0.0;
            if (eng == LeadEngine::Sampler)
            {
                x = scratch[(size_t) i];
            }
            else
            {
                phase += inc;
                if (phase >= 1.0)
                    phase -= 1.0;
                if (eng == LeadEngine::Analog)
                {
                    double saw = 2.0 * phase - 1.0 - polyBlep (phase, inc);
                    double half = phase + 0.5 >= 1.0 ? phase - 0.5 : phase + 0.5;
                    double square = (phase < 0.5 ? 1.0 : -1.0) + polyBlep (phase, inc) - polyBlep (half, inc);
                    x = saw * (1.0 - colorNow) + square * colorNow;
                }
                else // FM
                {
                    modPhase += inc * ratioAmt;
                    if (modPhase >= 1.0)
                        modPhase -= std::floor (modPhase);
                    x = std::sin (twoPi * phase + colorNow * 6.0 * std::sin (twoPi * modPhase));
                }
            }

            // 24 dB lowpass (two SVF stages), cutoff + decaying Filter Env
            double cutoff = juce::jlimit (20.0, sampleRate * 0.45, cutoffAmt * glideFreq / cutoffReferenceHz + filterEnvAmt * envDecay);
            double g = std::tan (juce::MathConstants<double>::pi * cutoff / sampleRate);
            auto tptLowpass = [g] (double in, double damping, double& ic1, double& ic2)
            {
                double a1 = 1.0 / (1.0 + g * (g + damping)), a2 = g * a1, a3 = g * a2;
                double v3 = in - ic2;
                double v1 = a1 * ic1 + a2 * v3;
                double v2 = ic2 + a2 * ic1 + a3 * v3;
                ic1 = 2.0 * v1 - ic1;
                ic2 = 2.0 * v2 - ic2;
                return v2;
            };
            double low = tptLowpass (tptLowpass (x, 2.0 - 2.0 * resAmt, ic1a, ic2a), 1.414, ic1b, ic2b);
            if (! std::isfinite (low))
            {
                ic1a = ic2a = ic1b = ic2b = 0.0;
                low = 0.0;
            }
            x = cutoffAmt >= 19999.0 && filterEnvAmt <= 0.0 ? x : low;

            if (driveAmt > 0.0001)
            {
                double k = 1.0 + driveAmt * 8.0;
                x = std::tanh (x * k) / std::tanh (k);
            }

            // Attack (from wherever the last note left the level) -> hold -> release
            double amp;
            if (t < attackSeconds)
                amp = ampStart + (1.0 - ampStart) * (0.5 - 0.5 * std::cos (juce::MathConstants<double>::pi * t / attackSeconds));
            else if (t < attackSeconds + holdSeconds)
                amp = 1.0;
            else if (t < attackSeconds + holdSeconds + releaseSeconds)
                amp = 0.5 + 0.5 * std::cos (juce::MathConstants<double>::pi * (t - attackSeconds - holdSeconds) / releaseSeconds);
            else
                amp = 0.0;
            currentAmp = amp;

            out[done + i] += (float) (x * amp * triggerGain * vol * outputTrim);

            t += dt;
            envT += dt;
            if (t >= attackSeconds + holdSeconds + releaseSeconds)
            {
                active = false;
                sampleVoice.stop();
                break;
            }
        }
        done += len;
    }
}
}
