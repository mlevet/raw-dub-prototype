#pragma once
#include <JuceHeader.h>
#include <atomic>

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
};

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

    std::atomic<float> tuneHz  { 60.0f };   // start pitch of the pitch envelope
    std::atomic<float> punchMs { 40.0f };   // pitch envelope speed
    std::atomic<float> decayMs { 220.0f };  // amplitude decay
    std::atomic<float> drive   { 0.2f };    // saturation amount
    // Lowpass over the pitch-swept sine - same Chamberlin SVF as Bass/
    // Snare's Cutoff (low tap, like theirs - HiHat is the one instrument
    // using the high tap). Filtering is part of the synthesis here, not
    // a bolted-on tone control: it's what lets the body be damped/
    // rounded independently of Drive's saturation-based harmonic
    // shaping, the two previously being the only things touching tone
    // at all. Default sits high enough to be close to transparent, so
    // introducing this doesn't retroactively darken how Kick already
    // sounds - Cutoff only does something once it's actually pulled down.
    std::atomic<float> cutoffHz  { 8000.0f };
    std::atomic<float> resonance { 0.1f };  // filter resonance, 0-0.95 - same default as every other filtered instrument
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
    double sampleRate = 44100.0;
    bool active = false;
    double phase = 0.0;
    double t = 0.0;
    double startFreq = 60.0, endFreq = 40.0;
    double punchTau = 0.02, decayTau = 0.2;
    double driveAmt = 0.0;
    double triggerGain = 1.0;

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
    // sample - a real risk here since Kick's decay (220ms default) often
    // has audible amplitude left at the next 16th-note retrigger. Blends
    // from the old level into the new hit over 2ms instead.
    static constexpr double declickTau = 0.002;
    bool declickActive = false;
    double declickFromLevel = 0.0;
    double lastOutputSample = 0.0;
};
}