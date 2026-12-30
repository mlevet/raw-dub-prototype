#pragma once
#include "MixStrip.h"
#include <JuceHeader.h>
#include <atomic>
#include "ParamID.h"
#include "Sampler.h"
#include "Resonator.h"
#include "SweepCore.h"

namespace RawDub
{
// -1 (default) on any field means "use the matching knob" - same
// sentinel convention as BassVoicingOverrides/KickVoicingOverrides.
struct SnareVoicingOverrides
{
    float tuneHz = -1.0f;
    float noiseMix = -1.0f;
    float cutoffHz = -1.0f;
    float resonance = -1.0f;
    float decayMs = -1.0f;
    float drive = -1.0f;
    float ringMs = -1.0f;
    float crack = -1.0f;
    float dropSt = -1.0f;     // Sweep engine: semitones the body falls
    float dropMs = -1.0f;     // Sweep engine: speed of the fall (time constant)
    float sampleLevel = -1.0f;
    float sampleTune = unsetParam;   // bipolar: -1 is a real value
    float synthLevel = -1.0f;
    float bits = -1.0f;
    float crushHz = -1.0f;
};

// Minimal synthesized snare - noise + a small tonal body, summed, then
// shaped by one resonant lowpass and one amplitude envelope. Same
// "small number of meaningful controls" philosophy as KickSynth/
// BassSynth: no separate attack stage, no independent filter per
// ingredient (noise and body share one Cutoff/Resonance, same as
// everything downstream of the mix shares one envelope) - the
// ingredients are noise and tonal body; filtering/envelope/drive are
// one thing each applied to their sum, not one thing per ingredient.
// Deliberately not modeled on any specific classic drum machine circuit.
class SnareSynth
{
public:
    // The sample layer and Machine stage belong to the drum voice slot (voice scope, D5),
    // not to the engine: a slot hands the same DrumLayers to all four of its engines.
    SnareSynth() : layers (ownedLayers) {}
    explicit SnareSynth (DrumLayers& shared) : layers (shared) {}
    void prepare (double sampleRate);
    void trigger (float levelGain = 1.0f, const SnareVoicingOverrides& overrides = {}, int semitoneOffset = 0);   // the step's pitch lane: the tune moves by that many semitones
    void renderAdd (float* out, int numSamples, double vol = (double) defaultMixLevel (VoiceId::Snare));
    void resetToDefaults(); // for "New Project" - restores every param to its shipped default
    void resetEngineToDefaults();   // everything but the voice-scope layers
    void silence();                 // audio thread: stop at once (engine change)
    // the base knob for one continuous param, by id - see KickSynth::getParam
    std::atomic<float>* getParam (SnareParamID id);

    std::atomic<float> tuneHz    { 180.0f }; // tonal body's pitch
    std::atomic<float> noiseMix  { 0.6f };   // 0 = all tonal body, 1 = all noise
    std::atomic<float> cutoffHz  { 3000.0f };// lowpass over the combined signal - same SVF as Bass's Cutoff
    std::atomic<float> resonance { 0.15f };  // filter resonance, 0-0.95
    std::atomic<float> decayMs   { 150.0f }; // single amplitude envelope, body and noise together
    std::atomic<float> drive     { 0.1f };   // saturation amount, applied after the filter
    // Fader level, mute and the sends live in AudioEngine's MixStrip (MixStrip.h);
    // renderAdd takes the gain.
    DrumLayers ownedLayers;   // used when constructed alone (tools, tests)
    DrumLayers& layers;

    // Modal engine (Resonator.h, SOUND_PLAN.txt Phase 6): the tonal body
    // becomes a bank of struck modes (Wood = TNT's snare, Ring = Jungle
    // Dub's) ringing for Ring ms, plus a hard Crack transient; Noise Mix
    // and Decay then only shape the noise (snare wires). Classic (0) is
    // the original sine + noise voice, untouched.
    std::atomic<int> engine { 0 };        // 0 Classic, 1 Modal, 2 Sweep
    std::atomic<int> modeSet { 0 };       // index into modeSets (Resonator.h)
    std::atomic<float> ringMs { 150.0f }; // mode ring time constant
    std::atomic<float> crack { 0.3f };    // 0-1
    // Sweep engine (SweepCore.h): a body that falls in pitch plus filtered noise. Tune = where the pitch lands, Drop = how many semitones it fell from,
    // Drop Time = how fast, Ring = how long the body lasts, Noise Mix = balance, Decay = how long the noise lasts, Cutoff = colour of the noise
    // (8000 = open, no filter), Drive after. Resonance and Crack do nothing here. The Snar5 anchor: Tune 111.7, Drop 9.8, Drop Time 71.8, Ring 61.4, Noise Mix 0.3, Decay 47.
    std::atomic<float> dropSt { 9.8f };
    std::atomic<float> dropMs { 72.0f };

private:
    void renderSynth (double* out, int numSamples); // the synthesized voice only, overwriting out
    ModalBank modal;
    CrackBurst crackBurst;
    bool modalSnapshot = false;
    SweepCore sweep;
    bool sweepSnapshot = false;
    static constexpr double sweepGain = 1.0;   // level of the Sweep engine relative to the others (calibrated, see docs/architecture/DRUM_SWEEP_ENGINE.md)
    static constexpr double modalGain = 0.5; // a struck bank of 3-5 unit modes, brought near the Classic voice's level
    std::vector<double> synthBuffer;
    double sampleRate = 44100.0;
    bool active = false;
    double phase = 0.0;
    double t = 0.0;
    double bodyFreq = 180.0;
    double noiseMixAmt = 0.6;
    double decayTau = 0.15;
    double driveAmt = 0.0;
    double triggerGain = 1.0;

    juce::Random noiseRandom { 0x5a5e }; // fixed seed: renders and tests are reproducible (the noise still differs hit to hit)

    // Chamberlin state-variable filter, lowpass tap - identical math to
    // BassSynth's own SVF (see BassSynth.cpp), reused here rather than
    // reinventing a different filter response for a second instrument.
    // svfF/svfQ (the resolved Cutoff/Resonance, as filter coefficients)
    // are snapshotted once at trigger time, same as every other voicing
    // param (curve/override resolution only happens once, at trigger) -
    // NOT re-read from the atomics every block like Volume, despite an
    // earlier version of this file doing exactly that before curves/
    // overrides existed for Snare.
    double svfLow = 0.0;
    double svfBand = 0.0;
    double svfF = 0.3;
    double svfQ = 0.5;

    // same declick approach as KickSynth: retriggering while a previous
    // hit is still decaying blends from the old sample into the new
    // hit's first 2ms, rather than jumping - see KickSynth.h's comment
    // on declickTau for the full reasoning.
    static constexpr double declickTau = 0.002;
    bool declickActive = false;
    double declickFromLevel = 0.0;
    double lastOutputSample = 0.0;
};
}
