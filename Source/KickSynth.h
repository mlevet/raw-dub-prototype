#pragma once
#include <JuceHeader.h>
#include <atomic>
#include "ParamID.h"
#include "Sampler.h"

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
    float sampleLevel = -1.0f;
    float sampleTune = -1.0f;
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
    void prepare (double sampleRate);
    // semitoneOffset exists for symmetry with BassSynth's trigger() and is
    // applied to the pitch envelope, but nothing in the UI drives it yet
    // (StepButton::hasPitch is false for Kick) - kept uniform so exposing
    // it later needs no data-model change.
    void trigger (int semitoneOffset = 0, float levelGain = 1.0f, const KickVoicingOverrides& overrides = {});
    void renderAdd (float* out, int numSamples);
    void resetToDefaults(); // for "New Project" - restores every param to its shipped default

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
    // Sample layer + Machine stage (Sampler.h) - a user-loaded one-shot
    // blended with the synthesis, and the PCM drum-machine character
    // over both. Its knobs are layers.sampleLevel / sampleTune /
    // synthLevel / bits / crushHz (see getParam).
    DrumLayers layers;       // 0 = odd harmonics only (old Drive), 1 = strongly even/tape-like
    std::atomic<float> volume  { 1.0f };    // basic level balancing against Bass, 0-1, applied before the master limiter
    // Mute - a discrete performance toggle, same category as Volume
    // (continuously-read per-block mixing control, not a trigger-time
    // voicing param - see Volume's own comment), just binary. Silences
    // this instrument completely, dry output AND its Delay Send both
    // (same as dialing Volume to 0 already does) - the plain, least-
    // surprising reading of "mute," not a dub-mixer "keep the repeats
    // ringing" send-preserving mute; that's a real, separable follow-up
    // idea if it's ever wanted; not built here.
    std::atomic<bool> muted { false };
    // Instrument-level send to DubDelay - "which instruments feed the
    // delay," resolved once per instrument, not per-step/per-pattern
    // yet (see AudioEngine::renderNextBlock and DELAY_FEEDBACK_LOOP_
    // ANALYSIS.txt). Off by default - the whole point is choosing which
    // instruments feed the loop, so nothing is routed there unopted-in.
    std::atomic<float> delaySend { 0.0f };

private:
    void renderSynth (double* out, int numSamples); // the synthesized kick only, overwriting out
    std::vector<double> synthBuffer;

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
