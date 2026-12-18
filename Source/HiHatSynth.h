#pragma once
#include "MixStrip.h"
#include <JuceHeader.h>
#include <atomic>
#include "ParamID.h"
#include "Sampler.h"

namespace RawDub
{
// -1 (default) on any field means "use the matching knob" - same
// sentinel convention as the other instruments' voicing overrides.
struct HiHatVoicingOverrides
{
    float cutoffHz = -1.0f;
    float resonance = -1.0f;
    float decayMs = -1.0f;
    float drive = -1.0f;
    float sampleLevel = -1.0f;
    float sampleTune = unsetParam;   // bipolar: -1 is a real value
    float synthLevel = -1.0f;
    float bits = -1.0f;
    float crushHz = -1.0f;
};

// Closed hi-hat - the simplest voice in the instrument: noise shaped by
// one resonant highpass and one amplitude envelope, no tonal body at
// all (SnareSynth has one, this deliberately doesn't - "even simpler"
// than Snare, per the same three-drums-different-weight design as Kick/
// Snare/HiHat generally). Highpass rather than Snare's lowpass: a
// closed hat's whole identity is high-frequency noise, so cutting lows
// rather than keeping them is what actually gets there with the fewest
// controls - not a nod to any specific classic drum machine circuit.
class HiHatSynth
{
public:
    // The sample layer and Machine stage belong to the drum voice slot (voice scope, D5),
    // not to the engine: a slot hands the same DrumLayers to all four of its engines.
    HiHatSynth() : layers (ownedLayers) {}
    explicit HiHatSynth (DrumLayers& shared) : layers (shared) {}
    void prepare (double sampleRate);
    void trigger (float levelGain = 1.0f, const HiHatVoicingOverrides& overrides = {});
    void renderAdd (float* out, int numSamples, double vol = (double) defaultMixLevel (VoiceId::HiHat));
    void resetToDefaults(); // for "New Project" - restores every param to its shipped default
    void resetEngineToDefaults();   // everything but the voice-scope layers
    void silence();                 // audio thread: stop at once (engine change)
    // the base knob for one continuous param, by id - see KickSynth::getParam
    std::atomic<float>* getParam (HiHatParamID id);

    std::atomic<float> cutoffHz  { 6000.0f }; // highpass over the noise - same SVF as Bass/Snare's Cutoff, high tap instead of low
    std::atomic<float> resonance { 0.1f };    // filter resonance, 0-0.95
    std::atomic<float> decayMs   { 60.0f };   // single amplitude envelope - short by default, a closed hat's defining trait
    std::atomic<float> drive     { 0.1f };    // saturation amount, applied after the filter
    // Fader level, mute and the sends live in AudioEngine's MixStrip (MixStrip.h);
    // renderAdd takes the gain.
    DrumLayers ownedLayers;   // used when constructed alone (tools, tests)
    DrumLayers& layers;

private:
    void renderSynth (double* out, int numSamples); // the synthesized voice only, overwriting out
    std::vector<double> synthBuffer;
    double sampleRate = 44100.0;
    bool active = false;
    double t = 0.0;
    double decayTau = 0.06;
    double driveAmt = 0.0;
    double triggerGain = 1.0;

    juce::Random noiseRandom { 0x5a5e }; // fixed seed: renders and tests are reproducible (the noise still differs hit to hit)

    // Chamberlin state-variable filter, HIGHPASS tap this time (Snare
    // and Bass both tap the lowpass output) - see SnareSynth.h's comment
    // on reusing the same filter math for the reasoning. svfF/svfQ
    // snapshotted once at trigger time, same as SnareSynth - see its
    // header comment for why (curve/override resolution happens once,
    // at trigger, not by re-reading the atomics every block).
    double svfLow = 0.0;
    double svfBand = 0.0;
    double svfF = 0.3;
    double svfQ = 0.5;

    // same declick approach as Kick/Snare - see KickSynth.h's comment on
    // declickTau for the full reasoning.
    static constexpr double declickTau = 0.002;
    bool declickActive = false;
    double declickFromLevel = 0.0;
    double lastOutputSample = 0.0;
};
}
