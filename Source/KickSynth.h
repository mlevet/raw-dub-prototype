#pragma once
#include "MixStrip.h"
#include <JuceHeader.h>
#include <atomic>
#include "ParamID.h"
#include "Sampler.h"
#include "SweepCore.h"

namespace RawDub
{
// -1 (default) on any field means "use the matching knob" - same
// sentinel convention as BassVoicingOverrides, see its comment for the
// full reasoning. Volume is deliberately absent, same reason as Bass's.
struct KickVoicingOverrides
{
    float tuneHz = -1.0f;
    float punchMs = -1.0f;
    float decayMs = -1.0f;
    float drive = -1.0f;
    float cutoffHz = -1.0f;
    float resonance = -1.0f;
    float sweepSemitones = -1.0f;
    float attackMs = -1.0f;
    float holdMs = -1.0f;
    float knockLevel = -1.0f;
    float knockHz = -1.0f;
    float knockDecayMs = -1.0f;
    float clickLevel = -1.0f;
    float asym = -1.0f;
    float sweepPitchHz = -1.0f;
    float sweepNoise = -1.0f;
    float sweepNoiseDecayMs = -1.0f;
    float sweepTail = -1.0f;
    float sweepOvertone = -1.0f;
    float sweepOvertoneLevel = -1.0f;
    float sweepBodyShape = -1.0f;
    float sweepOvertoneDecay = -1.0f;
    float sweepHarmonics = -1.0f;
    float sweepSub = -1.0f;
    float sampleLevel = -1.0f;
    float sampleTune = unsetParam;   // bipolar: -1 is a real value
    float synthLevel = -1.0f;
    float bits = -1.0f;
    float crushHz = -1.0f;
};

// Kick, in layers - see SOUND_PLAN.txt Phase 1 and REFERENCE_MEASUREMENTS.txt.
//
// Body: the same pitch-swept sine as before, but the sweep is now
// decoupled from where it lands. Tune is the BODY pitch the sweep settles
// on (the references sit at ~48-57 Hz); Sweep is how far above it the hit
// starts, in semitones. The old kick always ended at start*0.5 - a 60 Hz
// "Tune" landed at 30 Hz, below what most systems reproduce, which is
// what measured as "no power" (99% of its energy under 45 Hz). The sweep
// itself keeps the old shape - exponential in Hz with Punch as its time
// constant - because Babylon's measured glide (191 -> 57 Hz) fits exactly
// that shape at ~28 ms; it was the coupling that was wrong, not the curve.
// Amplitude: Attack (soft sub onset) -> Hold (flat) -> exponential Decay,
// instead of decaying from the very first sample.
//
// Knock: band-passed noise burst, 100-800 Hz - the low-mid "wood/skin"
// component (Jungle Dub has the most of the references).
// Click: a ~1 ms high-passed noise transient (Jungle Dub's lo-fi attack).
// Both use a noise generator reseeded identically on every hit, so every
// hit is the same - a drum machine, not a random one.
//
// Character: Drive saturates the SUM of all layers (one body, not three
// separate sounds), and Asym adds even harmonics on top - tape/sampler-
// like (Jungle Dub's H2 is -10 dB). Asym works with or without Drive.
//
// Backward compatibility: with Sweep 12, Attack/Hold/Knock/Click/Asym 0,
// this renders exactly what the old kick rendered at Tune*2 - which is
// how ProjectIO migrates projects saved before these layers existed.
class KickSynth
{
public:
    // The sample layer and Machine stage belong to the drum voice slot (voice scope, D5),
    // not to the engine: a slot hands the same DrumLayers to all four of its engines.
    KickSynth() : layers (ownedLayers) {}
    explicit KickSynth (DrumLayers& shared) : layers (shared) {}
    void prepare (double sampleRate);
    // semitoneOffset exists for symmetry with BassSynth's trigger() and is
    // applied to the pitch envelope, but nothing in the UI drives it yet
    // (StepButton::hasPitch is false for Kick) - kept uniform so exposing
    // it later needs no data-model change.
    void trigger (int semitoneOffset = 0, float levelGain = 1.0f, const KickVoicingOverrides& overrides = {});
    double getDecayTauForTest() const { return decayTau; }
    void renderAdd (float* out, int numSamples, double vol = (double) defaultMixLevel (VoiceId::Kick));
    void resetToDefaults(); // for "New Project" - restores every param to its shipped default
    void resetEngineToDefaults();   // everything but the voice-scope layers
    void silence();                 // audio thread: stop at once (engine change)

    // The base knob for one continuous param, by id - what presets and
    // RawDubRender use so neither needs its own param-name table. nullptr
    // for ids without a float knob here (none today).
    std::atomic<float>* getParam (KickParamID id);

    // Defaults = the "Babylon" preset (InstrumentPreset.h) - keep in sync with resetToDefaults.
    std::atomic<float> tuneHz  { 40.0f };   // BODY pitch - where the sweep lands
    std::atomic<float> punchMs { 43.5f };   // sweep time constant ("Sweep Time" in the UI)
    std::atomic<float> decayMs { 59.5f };   // amplitude decay time constant, after Hold
    std::atomic<float> drive   { 0.15f };   // saturation amount, applied to the sum of all layers
    // Lowpass over the pitch-swept sine - same Chamberlin SVF as Bass/
    // Snare's Cutoff (low tap, like theirs - HiHat is the one instrument
    // using the high tap). Filtering is part of the synthesis here, not
    // a bolted-on tone control: it's what lets the body be damped/
    // rounded independently of Drive's saturation-based harmonic
    // shaping. Default sits high enough to be close to transparent -
    // Cutoff only does something once it's actually pulled down. Body
    // only: Knock and Click have their own band-limiting.
    std::atomic<float> cutoffHz  { 8000.0f };
    std::atomic<float> resonance { 0.1f };  // filter resonance, 0-0.95 - same default as every other filtered instrument
    std::atomic<float> sweepSemitones { 23.6f }; // how far above the body pitch each hit starts, 0-36
    std::atomic<float> attackMs { 25.0f };   // body fade-in (raised cosine), 0 = instant
    std::atomic<float> holdMs   { 9.5f };  // flat full level before Decay starts
    std::atomic<float> knockLevel   { 0.0f };   // 0-1
    std::atomic<float> knockHz      { 250.0f }; // knock band centre
    std::atomic<float> knockDecayMs { 25.0f };
    std::atomic<float> clickLevel   { 0.07f };   // 0-1
    std::atomic<float> asym { 0.12f };
    // Engine 1 = Sweep (SweepCore.h, the HR-16 study): a body that falls in pitch + a low band of noise. Pitch = where it lands (20-250 Hz, wider than Tune,
    // so toms fit), Sweep = Drop in semitones, Sweep Time = fall speed, Decay = body length, Noise / Noise Decay, Cutoff = noise colour (8000 = open).
    std::atomic<int> engine { 0 };
    std::atomic<float> sweepPitch { 60.0f };
    std::atomic<float> sweepNoise { 0.15f };
    std::atomic<float> sweepNoiseDecay { 40.0f };
    std::atomic<float> sweepTail { 0.0f };       // share of the drop that falls slowly (time constant 6x Drop Time)
    std::atomic<float> sweepSub { 0.0f };
    std::atomic<float> sweepHarmonics { 0.0f };
    std::atomic<float> sweepOvertoneDecay { 0.5f };
    std::atomic<float> sweepBodyShape { 1.0f };
    std::atomic<float> sweepOvertoneLevel { 0.15f };
    std::atomic<float> sweepOvertone { 2.0f };   // second partial / body; Click (existing knob) = the attack tick in Sweep
    // Sample layer + Machine stage (Sampler.h) - a user-loaded one-shot
    // blended with the synthesis, and the PCM drum-machine character
    // over both. Its knobs are layers.sampleLevel / sampleTune /
    // synthLevel / bits / crushHz (see getParam).
    DrumLayers ownedLayers;   // used when constructed alone (tools, tests)
    DrumLayers& layers;       // 0 = odd harmonics only (old Drive), 1 = strongly even/tape-like
    // Fader level, mute and the sends live in AudioEngine's MixStrip (MixStrip.h);
    // renderAdd takes the gain.

private:
    void renderSynth (double* out, int numSamples); // the synthesized kick only, overwriting out
    std::vector<double> synthBuffer;
    SweepCore sweepCore;
    bool sweepSnapshot = false;

    double sampleRate = 44100.0;
    bool active = false;
    double phase = 0.0;
    double t = 0.0;
    double startFreq = 155.0, bodyFreq = 40.0;
    double punchTau = 0.0435, decayTau = 0.0595;
    double attackSeconds = 0.025, holdSeconds = 0.0095;
    double driveAmt = 0.0, asymBias = 0.0; // asymBias = resolved Asym, 0-1
    double triggerGain = 1.0;

    double knockAmt = 0.0, knockDecayTau = 0.025;
    double clickAmt = 0.0;
    juce::Random noise;
    // Knock band-pass: same Chamberlin SVF, band tap, fixed moderate Q -
    // its length comes from knockDecayTau, not from ringing.
    double knockLow = 0.0, knockBand = 0.0, knockF = 0.1;
    // Click high-pass: one-pole, state reset per hit
    double clickLp = 0.0, clickCoeff = 0.2;
    // DC blocker after asymmetric saturation (even harmonics bring a DC
    // component). Only engaged when Asym > 0, so an Asym-0 kick stays
    // sample-identical to the pre-layers kick.
    double dcX = 0.0, dcY = 0.0, dcR = 0.999;
    bool dcBlockActive = false;

    // Chamberlin state-variable filter, LOWPASS tap (svfLow) - same
    // filter math as Bass/Snare's Cutoff, see SnareSynth.h's comment on
    // reusing it. svfF/svfQ snapshotted once at trigger time (Snare/
    // HiHat-style static coefficients, not Bass's per-sample recompute -
    // Kick's cutoff doesn't move within a note here, unlike Bass's
    // filter-envelope). State resets to 0 on every trigger (Bass-style,
    // not Snare/HiHat's carry-over) - Kick already fully restarts its
    // oscillator (phase/t) on every hit, so a clean filter restart keeps
    // consecutive retriggers equally punchy rather than letting
    // resonant ringing bleed between hits.
    double svfLow = 0.0;
    double svfBand = 0.0;
    double svfF = 0.3;
    double svfQ = 0.5;

    // same fix as BassSynth: retriggering while a previous hit is still
    // decaying used to jump straight to the new hit's value in one
    // sample - a real risk here since Kick's decay often has audible
    // amplitude left at the next 16th-note retrigger. Blends from the old
    // level into the new hit over 2ms instead.
    static constexpr double declickTau = 0.002;
    bool declickActive = false;
    double declickFromLevel = 0.0;
    double lastOutputSample = 0.0;
};
}
