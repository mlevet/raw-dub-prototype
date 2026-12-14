#pragma once
#include <JuceHeader.h>
#include <atomic>
#include <vector>

namespace RawDub
{
// A feedback loop, not a clean digital delay - see
// DELAY_FEEDBACK_LOOP_ANALYSIS.txt. Modelled on an old homemade rig
// (audio out -> piezo -> physical coupling -> piezo -> mic in ->
// software -> back to output): the point was never the echo itself, it
// was that everything passing through the loop got progressively
// darker and grittier, because the loop's own colouration (damping,
// saturation) sits INSIDE the feedback path and compounds every pass,
// not applied once to the final output. "Each repeat should sound less
// like a copy and more like something the signal survived."
//
// Signal flow per sample:
//   delay line (Time) -> Tone (one-pole lowpass, IN the loop)
//                      -> Drive (tanh saturation, IN the loop)
//                      -> x Feedback -> back into the delay line
// Input feeds the loop at a fixed level; Wet controls only how much of
// the loop's (already coloured) output returns to the main mix -
// keeps "how much reaches the loop" and "how much comes back" as one
// simple control rather than two, per the first-pass scope.
//
// A true send/return: process() takes a SEPARATE input buffer (the
// weighted sum of each instrument's own DelaySend amount - see
// AudioEngine::renderNextBlock) and adds the wet output into the main
// mix buffer - deliberately different shape from Kick/Bass/Skank's
// renderAdd (which only ever add their own generated voice), and from
// this class's own first pass (which read input and wrote output to
// the SAME buffer, tapping the whole mix rather than per-instrument
// sends - see project history for why that changed).
//
// Tempo sync (SOUND_PLAN.txt Phase 2): syncDivision picks a length in
// 16th notes - AudioEngine turns it into ms from the current tempo and
// passes that in, so this class still knows nothing about tempo. Free
// (0) keeps the manual Time knob. Explicitly NOT built here: stereo/
// ping-pong, multitap, shimmer, reverse, any modulation/wander.
// Feedback is deliberately capped well below 1.0 (not just under it) -
// tanh bounds amplitude but a saturating loop can still converge to a
// musically dead, unchanging drone at feedback near unity; capping
// lower keeps the loop inside territory that actually decays.
class DubDelay
{
public:
    void prepare (double sampleRate);
    // sendInput is the pre-mixed, pre-weighted send sum (see
    // AudioEngine::renderNextBlock) - read-only, this instrument's own
    // signal, not the main mix. mixOut is where the wet output gets
    // ADDED (never overwritten) - almost always the same buffer the
    // instruments already rendered their dry signal into.
    //
    // feedbackAmt/toneCutoffHz/driveAmt/wetAmt are the ALREADY-RESOLVED
    // values for this block (curve/override/base - see AudioEngine::
    // resolveDelayParams) - this class has no idea whether a value came
    // from a curve, an override, or is just the feedback/toneHz/drive/
    // wet knob passed through, same separation of concerns every synth's
    // trigger() already has. timeMsResolved is either the Time knob or
    // the tempo-synced length (AudioEngine::resolveDelayTimeMs) - never
    // curve-resolved, see ParamID.h's DelayParamID comment on why
    // animating Time isn't safe yet.
    void process (float* mixOut, const float* sendInput, int numSamples,
                  float feedbackAmt, float toneCutoffHz, float driveAmt, float wetAmt, float timeMsResolved);
    void resetToDefaults(); // for "New Project" - restores every param to its shipped default
    // Zeroes the delay line and filter state - called on New/Open
    // Project so old audio energy never lingers into a freshly loaded
    // project. Deliberately separate from resetToDefaults(): params and
    // buffer contents are different kinds of state, and some future
    // caller (e.g. a manual "clear delay" action) may want to reset one
    // without the other.
    //
    // Only REQUESTS the clear - callers (AudioEngine::resetToDefaults,
    // ProjectIO::load) run on the message thread, but buffer/writeIndex/
    // toneState are read and written every sample by process() on the
    // audio thread with no locking. Actually clearing here would be an
    // unsynchronized cross-thread mutation of that state (a real data
    // race, not hypothetical - see 2026-07-11 realtime-audio-safety
    // fix); instead this just sets a flag that process() consumes at the
    // start of its own next call, so the audio thread performs its own
    // mutation, same pattern AudioEngine::play()/stop() already use for
    // transport start/stop via pendingCommand. process() runs every
    // block regardless of transport state, so the actual clear still
    // lands within a few milliseconds - imperceptible for this purpose.
    void clearBuffer() { clearRequested.store (true); }

    std::atomic<float> timeMs   { 350.0f };  // delay length when Free, 10-2000ms
    // Tempo sync: index into syncDivisionSteps (0 = Free). Default is the
    // dotted quarter - Babylon's measured ~600 ms echo at 149 BPM.
    std::atomic<int> syncDivision { 5 };
    static constexpr int numSyncDivisions = 7;
    // length of each division in 16th notes; [0] (Free) unused
    static constexpr int syncDivisionSteps[numSyncDivisions] = { 0, 1, 2, 3, 4, 6, 8 };
    static constexpr const char* syncDivisionNames[numSyncDivisions] = { "Free", "1/16", "1/8", "1/8.", "1/4", "1/4.", "1/2" };
    static constexpr float maxTimeMs = 2000.0f; // a synced 1/2 at 60 BPM
    std::atomic<float> feedback { 0.4f };    // 0 - maxFeedback (capped well below 1.0, see maxFeedback)
    std::atomic<float> toneHz   { 3000.0f }; // lowpass cutoff INSIDE the loop - lower = darkens faster per repeat
    std::atomic<float> drive    { 0.15f };   // tanh saturation INSIDE the loop, 0-1 - same shaping curve BassSynth::drive uses
    std::atomic<float> wet      { 0.35f };   // 0-1, how much of the loop's output returns to the mix
    std::atomic<bool> bypass    { false };   // for A/B comparison during voicing - not a permanent feature

    // Capped well below 1.0 deliberately, not just under it - see class
    // comment. A saturating loop can sound "stuck" (a fixed, undecaying
    // drone) well before hitting genuine numerical instability, so the
    // safe range for "still musically decaying" is narrower than "won't
    // blow up."
    static constexpr float maxFeedback = 0.95f;

private:
    double sampleRate = 44100.0;
    std::vector<float> buffer;
    int writeIndex = 0;
    double toneState = 0.0; // one-pole lowpass filter state, lives inside the loop
    std::atomic<bool> clearRequested { false }; // see clearBuffer()
};
}
