#include "SkankSynth.h"
#include <cmath>

namespace RawDub
{
namespace
{
constexpr double twoPi = 2.0 * juce::MathConstants<double>::pi;
constexpr double filterOffHz = 19999.0;          // Cutoff at/above this = no filter
constexpr double organRatios[5] = { 0.5, 1.0, 2.0, 3.0, 4.0 }; // 16', 8', 4', 2 2/3', 2'
constexpr double samplerMakeup = 2.0;           // +6 dB: recorded instruments sit well below a full-scale synth chord
}

void SkankSynth::prepare (double newSampleRate)
{
    sampleRate = newSampleRate;
    for (auto& v : sampleVoices)
        v.prepare (sampleRate);
    scratch.assign (1024, 0.0);
}

void SkankSynth::resetToDefaults()
{
    tuneHz.store (400.0f);
    sawMix.store (0.5f);
    decayMs.store (150.0f);
    drive.store (0.3f);
    minorChord.store (false);
    volume.store (1.0f);
    muted.store (false);
    delaySend.store (0.0f);
    engine.store ((int) SkankEngine::Classic);
    openVoicing.store (false);
    cutoffHz.store (20000.0f);
    resonance.store (0.1f);
    color.store (0.5f);
    sample.clear();
}

std::atomic<float>* SkankSynth::getParam (SkankParamID id)
{
    switch (id)
    {
        case SkankParamID::Tune:      return &tuneHz;
        case SkankParamID::Decay:     return &decayMs;
        case SkankParamID::Drive:     return &drive;
        case SkankParamID::DelaySend: return &delaySend;
        case SkankParamID::SawMix:    return &sawMix;
        case SkankParamID::Cutoff:    return &cutoffHz;
        case SkankParamID::Resonance: return &resonance;
        case SkankParamID::Color:     return &color;
        case SkankParamID::Count:     break;
    }
    return nullptr;
}

void SkankSynth::triggerChord (int semitoneOffset, float levelGain, float sawMixOverride,
                                const SkankVoicingOverrides& overrides, int minorOverride)
{
    active = true;
    t = 0.0;

    float tuneKnob = (overrides.tuneHz >= 0.0f) ? overrides.tuneHz : tuneHz.load();
    double root = (double) tuneKnob * std::pow (2.0, semitoneOffset / 12.0);
    bool minor = (minorOverride >= 0) ? (minorOverride != 0) : minorChord.load();
    double thirdSemitones = minor ? 3.0 : 4.0;

    // close: root, third, fifth (the original triad)
    // open: Babylon's measured spread - fifth below, root, fifth, octave
    // root, octave third, octave fifth (G3 C4 G4 C5 Eb5 G5 for C minor)
    const double closeSemis[3] = { 0.0, thirdSemitones, 7.0 };
    const double openSemis[6] = { 0.0, 7.0, -5.0, 12.0, 12.0 + thirdSemitones, 19.0 };
    bool open = openVoicing.load();
    numNotes = open ? 6 : 3;
    for (int n = 0; n < maxNotes; ++n)
    {
        auto& v = voices[(size_t) n];
        v.phase = v.modPhase = v.tinePhase = 0.0;
        v.partialPhase.fill (0.0);
        double semis = open ? openSemis[n] : (n < 3 ? closeSemis[n] : 0.0);
        v.freq = n == 0 ? root : root * std::pow (2.0, semis / 12.0);
    }

    float decayKnob = (overrides.decayMs >= 0.0f) ? overrides.decayMs : decayMs.load();
    decayTau = juce::jmax (0.02, (double) decayKnob / 1000.0);
    float driveKnob = (overrides.drive >= 0.0f) ? overrides.drive : drive.load();
    driveAmt = (double) driveKnob;
    sawMixAmt = (sawMixOverride >= 0.0f) ? (double) sawMixOverride : (double) sawMix.load();
    triggerGain = (double) levelGain;

    auto pick = [] (float overrideValue, const std::atomic<float>& knob) { return (double) (overrideValue >= 0.0f ? overrideValue : knob.load()); };
    engineSnapshot = juce::jlimit (0, (int) SkankEngine::Count - 1, engine.load());
    cutoffSnapshot = juce::jlimit (40.0, 20000.0, pick (overrides.cutoffHz, cutoffHz));
    resonanceSnapshot = juce::jlimit (0.0, 0.95, pick (overrides.resonance, resonance));
    colorSnapshot = juce::jlimit (0.0, 1.0, pick (overrides.color, color));

    // Sampler: one voice per chord note, nearest zone, retuned by rate
    const auto* set = sample.set.load();
    for (int n = 0; n < maxNotes; ++n)
    {
        auto& sv = sampleVoices[(size_t) n];
        const Sample* zone = (engineSnapshot == (int) SkankEngine::Sampler && set != nullptr && n < numNotes)
                                 ? set->zoneFor (voices[(size_t) n].freq) : nullptr;
        if (zone != nullptr)
            sv.start (zone, SampleSlot::speedFor (*zone, voices[(size_t) n].freq), 1.0f, 0.0);
        else
            sv.stop();
    }
}

void SkankSynth::renderAdd (float* out, int numSamples)
{
    if (! active)
        return;

    const double vol = muted.load() ? 0.0 : (double) volume.load();
    if (engineSnapshot == (int) SkankEngine::Classic && numNotes == 3 && cutoffSnapshot >= filterOffHz)
        renderClassic (out, numSamples, vol);
    else
        renderEngines (out, numSamples, vol);
}

// The original voice, exactly as it always rendered.
void SkankSynth::renderClassic (float* out, int numSamples, double vol)
{
    const double dt = 1.0 / sampleRate;

    for (int i = 0; i < numSamples; ++i)
    {
        double mix = 0.0;
        for (int n = 0; n < 3; ++n)
        {
            auto& v = voices[(size_t) n];
            v.phase += v.freq * dt;
            if (v.phase >= 1.0)
                v.phase -= 1.0;

            double sine = std::sin (twoPi * v.phase);
            // naive, unfiltered saw - deliberately not anti-aliased. At
            // this register the resulting aliasing is a feature, not a
            // bug, for a "dry/metallic/raw/digital" character
            double saw = 2.0 * v.phase - 1.0;
            mix += sine * (1.0 - sawMixAmt) + saw * sawMixAmt;
        }
        mix /= 3.0;

        if (driveAmt > 0.0001)
        {
            double k = 1.0 + driveAmt * 10.0;
            mix = std::tanh (mix * k) / std::tanh (k);
        }

        double ampEnv = std::exp (-t / decayTau);
        out[i] += (float) (mix * ampEnv * triggerGain * vol * 0.7);

        t += dt;
        if (ampEnv < 0.001)
        {
            active = false;
            break;
        }
    }
}

// Every other engine / open voicing / filter on: the chord into scratch,
// then Drive -> decay envelope -> lowpass, chunk by chunk.
void SkankSynth::renderEngines (float* out, int numSamples, double vol)
{
    const double dt = 1.0 / sampleRate;
    const auto eng = (SkankEngine) engineSnapshot;
    // more notes, same loudness: 3 notes / 3 like Classic, 6 notes / 4.5
    const double norm = 1.0 / (3.0 + 0.5 * (numNotes - 3));
    const bool filterOn = cutoffSnapshot < filterOffHz;
    double svfF = juce::jmin (2.0 * std::sin (juce::MathConstants<double>::pi * juce::jmin (cutoffSnapshot, sampleRate * 0.45) / sampleRate), 1.9);
    double svfQ = 1.0 - resonanceSnapshot;

    for (int done = 0; done < numSamples && active;)
    {
        int len = juce::jmin (numSamples - done, (int) scratch.size());
        std::fill (scratch.begin(), scratch.begin() + len, 0.0);

        if (eng == SkankEngine::Sampler)
        {
            for (int n = 0; n < numNotes; ++n)
                sampleVoices[(size_t) n].renderAdd (scratch.data(), len);
            for (int i = 0; i < len; ++i)
                scratch[(size_t) i] *= samplerMakeup;
        }

        for (int i = 0; i < len; ++i)
        {
            double mix = scratch[(size_t) i];

            if (eng != SkankEngine::Sampler)
            {
                for (int n = 0; n < numNotes; ++n)
                {
                    auto& v = voices[(size_t) n];
                    v.phase += v.freq * dt;
                    if (v.phase >= 1.0)
                        v.phase -= 1.0;

                    if (eng == SkankEngine::Classic)
                    {
                        double sine = std::sin (twoPi * v.phase);
                        double saw = 2.0 * v.phase - 1.0;
                        mix += sine * (1.0 - sawMixAmt) + saw * sawMixAmt;
                    }
                    else if (eng == SkankEngine::FM)
                    {
                        // 1:1 bark that settles + a short high tine
                        v.modPhase += v.freq * dt;
                        if (v.modPhase >= 1.0)
                            v.modPhase -= 1.0;
                        v.tinePhase += v.freq * 14.0 * dt;
                        if (v.tinePhase >= 1.0)
                            v.tinePhase -= std::floor (v.tinePhase);
                        double index = colorSnapshot * (0.6 + 3.0 * std::exp (-t / 0.03));
                        double carrier = std::sin (twoPi * v.phase + index * std::sin (twoPi * v.modPhase));
                        double tine = 0.25 * colorSnapshot * std::exp (-t / 0.015) * std::sin (twoPi * v.tinePhase);
                        mix += carrier + tine;
                    }
                    else // Organ
                    {
                        const double weights[5] = { 0.5, 1.0, 0.2 + 0.6 * colorSnapshot, 0.5 * colorSnapshot, 0.4 * colorSnapshot };
                        double sum = 0.0, weightSum = 0.0;
                        for (int p = 0; p < 5; ++p)
                        {
                            auto& ph = v.partialPhase[(size_t) p];
                            ph += v.freq * organRatios[p] * dt;
                            if (ph >= 1.0)
                                ph -= std::floor (ph);
                            sum += weights[p] * std::sin (twoPi * ph);
                            weightSum += weights[p];
                        }
                        mix += sum / weightSum;
                    }
                }
                if (eng == SkankEngine::Organ && t < 0.004) // key click
                    mix += 0.15 * (clickNoise.nextDouble() * 2.0 - 1.0) * (1.0 - t / 0.004);
            }

            mix *= norm;

            if (driveAmt > 0.0001)
            {
                double k = 1.0 + driveAmt * 10.0;
                mix = std::tanh (mix * k) / std::tanh (k);
            }

            double ampEnv = std::exp (-t / decayTau);
            double x = mix * ampEnv;

            if (filterOn)
            {
                double high = x - svfLow - svfQ * svfBand;
                svfBand += svfF * high;
                svfLow  += svfF * svfBand;
                if (! std::isfinite (svfLow) || ! std::isfinite (svfBand))
                    svfLow = svfBand = 0.0;
                x = svfLow;
            }

            out[done + i] += (float) (x * triggerGain * vol * 0.7);

            t += dt;
            if (ampEnv < 0.001)
            {
                active = false;
                for (auto& sv : sampleVoices)
                    sv.stop();
                break;
            }
        }
        done += len;
    }
}
}
