#pragma once
#include "MixStrip.h"
#include <JuceHeader.h>
#include <atomic>
#include <memory>
#include "ParamID.h"
#include "Sampler.h"
#include "CymbalCore.h"
#include "CymbalShapes.h"

namespace RawDub
{
// -1 (default) on any field means "use the matching knob" - same sentinel convention as the other drum engines.
struct CymbalVoicingOverrides
{
    float color = unsetParam;   // octaves, bipolar: -1 is a real value
    float attack = -1.0f;
    float decay = -1.0f;
    float drive = -1.0f;
    float sampleLevel = -1.0f;
    float sampleTune = unsetParam;
    float synthLevel = -1.0f;
    float bits = -1.0f;
    float crushHz = -1.0f;
};

// The ninth drum engine: a cymbal (CymbalCore.h) - 45 noise bands and damped rings rebuilt from the Alesis HR-16 sample. Character picks which of the five HR-16 cymbals it is
// (their spectrum and envelope); the knobs then shape it. Every hit of a Character is the same noise, like a sampler's; only the controls change it.
class CymbalSynth
{
public:
    CymbalSynth() : ownedLayers (std::make_unique<DrumLayers>()), layers (*ownedLayers) {}
    explicit CymbalSynth (DrumLayers& shared) : layers (shared) {}
    void prepare (double sampleRate);
    void trigger (float levelGain = 1.0f, const CymbalVoicingOverrides& overrides = {});
    void renderAdd (float* out, int numSamples, double vol = (double) defaultMixLevel (VoiceId::Snare));
    void resetToDefaults();
    void resetEngineToDefaults();
    void silence();
    std::atomic<float>* getParam (CymbalParamID id);

    // the shipped defaults are the first cymbal (Ride Cymbal) as fitted
    std::atomic<float> color { 0.0f };       // octaves
    std::atomic<float> attack { 1.0f };      // length of the swell, times the fitted one
    std::atomic<float> decay { 1.0f };       // length of the fall, times the fitted one
    std::atomic<float> drive { 0.0f };
    std::atomic<int> character { 0 };        // 0 Ride Cymbal, 1 Ride1, 2 Ride2, 3 Crash, 4 Crash Cymbal (cymbalShapes)
    std::atomic<int> seedOverride { -1 };    // tools only: another noise realisation of the same cymbal
    static constexpr int numCharacters = numCymbalShapes;

    // only a stand-alone engine owns its layers (tools, tests); the slots of the audio engine share their voice's, and keeping the unused set on the heap
    // keeps sizeof(AudioEngine) - 16 slots - out of the stack budget of the tests
    std::unique_ptr<DrumLayers> ownedLayers;
    DrumLayers& layers;

private:
    void renderSynth (double* out, int numSamples);
    CymbalCore core;
    CymbalShape shape {};   // a copy: the character can change while the voice rings
    std::vector<double> synthBuffer;
    double sampleRate = 44100.0;
    bool active = false;
    double driveAmt = 0.0, triggerGain = 1.0, t = 0.0;
    static constexpr double declickTau = 0.004;
    bool declickActive = false;
    double declickFromLevel = 0.0, lastOutputSample = 0.0;
};
}
