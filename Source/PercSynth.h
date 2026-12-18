#pragma once
#include "MixStrip.h"
#include <JuceHeader.h>
#include <atomic>
#include "ParamID.h"
#include "Resonator.h"
#include "Sampler.h"

namespace RawDub
{
// -1 (default) on any field means "use the matching knob" - same
// sentinel convention as every other instrument's voicing overrides.
struct PercVoicingOverrides
{
    float tuneHz = -1.0f;
    float ringMs = -1.0f;
    float crack = -1.0f;
    float noiseMix = -1.0f;
    float decayMs = -1.0f;
    float drive = -1.0f;
    float cutoffHz = -1.0f;
    float sampleLevel = -1.0f;
    float sampleTune = unsetParam;   // bipolar: -1 is a real value
    float synthLevel = -1.0f;
    float bits = -1.0f;
    float crushHz = -1.0f;
};

// Tuned percussion - SOUND_PLAN.txt Phase 6: woodblocks, rims, claves,
// bongos, cowbells. TNT Roots plays a short tuned click (1.05-1.4 kHz,
// ~20 ms) on the last 16th of every beat; the UK digital-roots palette is
// full of these. Built from the same struck mode bank as the Snare's
// Modal engine (Resonator.h) - Modes picks the instrument family, Tune
// its pitch, Ring how long it sounds - plus a little noise and a crack,
// then the usual Drive and an optional lowpass. Has the drums' Sample
// layer + Machine stage too (Ableton's Bongo / Conga / Misc Percussion
// one-shots fit here).
class PercSynth
{
public:
    // The sample layer and Machine stage belong to the drum voice slot (voice scope, D5),
    // not to the engine: a slot hands the same DrumLayers to all four of its engines.
    PercSynth() : layers (ownedLayers) {}
    explicit PercSynth (DrumLayers& shared) : layers (shared) {}
    void prepare (double sampleRate);
    // semitoneOffset: the step's pitch, applied to the struck modes (Tune). 0 = the voice exactly as it was.
    void trigger (float levelGain = 1.0f, const PercVoicingOverrides& overrides = {}, int semitoneOffset = 0);
    void renderAdd (float* out, int numSamples, double vol = (double) defaultMixLevel (VoiceId::Perc));
    void resetToDefaults();
    void resetEngineToDefaults();   // everything but the voice-scope layers
    void silence();                 // audio thread: stop at once (engine change)
    std::atomic<float>* getParam (PercParamID id);

    std::atomic<float> tuneHz   { 1050.0f };
    std::atomic<float> ringMs   { 12.0f };
    std::atomic<float> crack    { 0.2f };
    std::atomic<float> noiseMix { 0.0f };
    std::atomic<float> decayMs  { 40.0f };    // noise decay
    std::atomic<float> drive    { 0.1f };
    std::atomic<float> cutoffHz { 20000.0f }; // 20000 = no filter
    std::atomic<int> modeSet { 3 };           // Block
    // Fader level, mute and the sends live in AudioEngine's MixStrip (MixStrip.h);
    // renderAdd takes the gain.
    DrumLayers ownedLayers;   // used when constructed alone (tools, tests)
    DrumLayers& layers;

private:
    void renderSynth (double* out, int numSamples);
    std::vector<double> synthBuffer;
    ModalBank modal;
    CrackBurst crackBurst;
    juce::Random noise { 0x9e7c };
    double sampleRate = 44100.0;
    bool active = false;
    double t = 0.0;
    double noiseAmt = 0.0, noiseTau = 0.04, driveAmt = 0.1, triggerGain = 1.0;
    bool filterOn = false;
    // TPT state-variable low-pass (Zavalishin), damping 0.7: stable at every cutoff.
    double svfA1 = 0.5, svfA2 = 0.2, svfA3 = 0.1, svfLow = 0.0, svfBand = 0.0;
    static constexpr double modalGain = 0.6;
};
}
