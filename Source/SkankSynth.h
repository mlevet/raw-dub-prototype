#pragma once
#include <JuceHeader.h>
#include <atomic>
#include <array>
#include "ParamID.h"
#include "Sampler.h"

namespace RawDub
{
// -1 (default) on any field means "use the matching knob" - same
// sentinel convention as the other instruments' voicing overrides.
// SawMix is deliberately absent - it's resolved through the generic
// curve/override system (SkankParamID::SawMix) and passed in via
// triggerChord's own sawMixOverride parameter instead, so it was never
// a candidate for this struct. Chord quality (minor/major) is discrete,
// not continuous, so it stays its own separate minorOverride param too.
struct SkankVoicingOverrides
{
    float tuneHz = -1.0f;
    float decayMs = -1.0f;
    float drive = -1.0f;
    float cutoffHz = -1.0f;
    float resonance = -1.0f;
    float color = -1.0f;
};

// Skank engines - SOUND_PLAN.txt Phase 5. UK digital roots took its
// offbeat chords from dated PCM keyboards/guitars and dry FM pianos:
//   Classic - the original sine<->saw triad (untouched: old projects
//             render the same).
//   Sampler - the user's own piano/guitar/clav/organ samples, one voice
//             per chord note, retuned by playback rate (Sampler.h).
//   FM      - dry 2-operator electric piano: 1:1 "bark" that settles,
//             plus a short high tine. Color = brightness (index).
//   Organ   - additive drawbars (16', 8', 4', 2 2/3', 2') + key click.
//             Color = how much of the upper drawbars.
// Every engine goes through the same Drive, decay envelope and a new
// lowpass (Cutoff/Resonance - off at its maximum, so Classic is
// unchanged). Voicing Open spreads the chord over two octaves the way
// Babylon's skank sits (G3 C4 G4 C5 Eb5 G5 for C minor): fifth below,
// root, fifth, octave root, octave third, octave fifth.
enum class SkankEngine { Classic = 0, Sampler, FM, Organ, Count };

class SkankSynth
{
public:
    void prepare (double sampleRate);
    // semitoneOffset transposes the whole chord's root - lets a pattern
    // move the chord around per step (progressions), without touching
    // chord shape/voicing.
    // sawMixOverride: -1 (default) means "use the sawMix knob" (manual
    // Trigger / unsequenced use); 0-1 means "use this instead for this
    // hit" - how the sequencer feeds in a value resolved from the
    // pattern's SawMix curve/override (see AudioEngine::advanceStep).
    // overrides: section-level voicing override, same -1 sentinel
    // convention (see SkankVoicingOverrides and BassSynth's
    // BassVoicingOverrides).
    // minorOverride: same convention again (-1 = use the minorChord knob,
    // 0 = force major, 1 = force minor) - this is how a sequenced step's
    // OWN chord quality gets applied (see SkankPatternSlot::chordIsMinor);
    // manual/unsequenced Trigger has no per-step data to read, so it
    // leaves this at -1 and gets the knob like every other manual hit.
    void triggerChord (int semitoneOffset = 0, float levelGain = 1.0f, float sawMixOverride = -1.0f,
                        const SkankVoicingOverrides& overrides = {}, int minorOverride = -1);
    void renderAdd (float* out, int numSamples);
    void resetToDefaults(); // for "New Project" - restores every param to its shipped default
    // the base knob for one continuous param, by id - see KickSynth::getParam
    std::atomic<float>* getParam (SkankParamID id);

    std::atomic<float> tuneHz  { 400.0f }; // root pitch - high-pitched by design
    std::atomic<float> sawMix  { 0.5f };   // 0 = pure sine, 1 = pure (naive, unfiltered) saw - manual/default value
    std::atomic<float> decayMs { 150.0f }; // short/choppy by design, no sustain stage
    std::atomic<float> drive   { 0.3f };   // tanh saturation, same shape as Kick/BassSynth
    std::atomic<bool>  minorChord { false }; // false = major triad, true = minor triad
    std::atomic<float> volume  { 1.0f };    // basic level balancing against Kick/Bass, 0-1, applied before the master limiter
    // Mute - see KickSynth.h's comment for the full reasoning (same
    // category as Volume, silences dry output AND Delay Send both).
    std::atomic<bool> muted { false };
    // Instrument-level send to DubDelay - "which instruments feed the
    // delay," resolved once per instrument, not per-step/per-pattern
    // yet (see AudioEngine::renderNextBlock and DELAY_FEEDBACK_LOOP_
    // ANALYSIS.txt). Off by default - the whole point is choosing which
    // instruments feed the loop, so nothing is routed there unopted-in.
    std::atomic<float> delaySend { 0.0f };

    // --- engines (see SkankEngine above) ---
    std::atomic<int> engine { (int) SkankEngine::Classic };
    std::atomic<bool> openVoicing { false };
    std::atomic<float> cutoffHz { 20000.0f }; // lowpass on the chord; 20000 = off
    std::atomic<float> resonance { 0.1f };
    std::atomic<float> color { 0.5f };        // FM brightness / Organ upper drawbars
    SampleSlot sample;                        // what the Sampler engine plays

    // The SawMix curve (points, not one-value-per-step) lives in the
    // instrument PATTERN (StepPattern::curves, keyed by SkankParamID::
    // SawMix), same as every other curve-capable param - a curve is
    // musical material, not synthesis state. This synth only ever
    // receives the already-resolved value via triggerChord's
    // sawMixOverride.

private:
    static constexpr int maxNotes = 6;
    struct Voice
    {
        double phase = 0.0;
        double freq = 400.0;
        double modPhase = 0.0, tinePhase = 0.0;
        std::array<double, 5> partialPhase {};
    };
    std::array<Voice, maxNotes> voices; // close voicing uses the first 3: root, third, fifth
    std::array<SampleVoice, maxNotes> sampleVoices;
    int numNotes = 3;

    void renderClassic (float* out, int numSamples, double vol);
    void renderEngines (float* out, int numSamples, double vol);

    double sampleRate = 44100.0;
    bool active = false;
    double t = 0.0;
    double decayTau = 0.15;
    double driveAmt = 0.3;
    double sawMixAmt = 0.5;
    double triggerGain = 1.0;

    int engineSnapshot = 0;
    double cutoffSnapshot = 20000.0, resonanceSnapshot = 0.1, colorSnapshot = 0.5;
    double svfLow = 0.0, svfBand = 0.0;
    juce::Random clickNoise { 0x5ca7 };
    std::vector<double> scratch;
};
}
