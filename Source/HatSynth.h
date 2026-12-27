#pragma once
#include "MixStrip.h"
#include <JuceHeader.h>
#include <atomic>
#include <memory>
#include "ParamID.h"
#include "Sampler.h"
#include "HatCore.h"
#include "HatShapes.h"

namespace RawDub
{
// -1 (default) on any field means "use the matching knob" - same sentinel convention as the other drum engines.
struct HatVoicingOverrides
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

// The eighth drum engine: a hi-hat (HatCore.h) - noise, rings and a knock rebuilt from the Alesis HR-16 sample. Character picks which of the ten HR-16 hats it is (their
// spectrum and envelope); the knobs then shape it. Every hit of a Character is the same noise, like a sampler's; only the controls change it.
class HatSynth
{
public:
    HatSynth() : ownedLayers (std::make_unique<DrumLayers>()), layers (*ownedLayers) {}
    explicit HatSynth (DrumLayers& shared) : layers (shared) {}
    void prepare (double sampleRate);
    void trigger (float levelGain = 1.0f, const HatVoicingOverrides& overrides = {});
    void renderAdd (float* out, int numSamples, double vol = (double) defaultMixLevel (VoiceId::Snare));
    void resetToDefaults();
    void resetEngineToDefaults();
    void silence();
    std::atomic<float>* getParam (HatParamID id);

    // the shipped defaults are the first hat (Chh1) as fitted
    std::atomic<float> color { 0.0f };       // octaves
    std::atomic<float> attack { 1.0f };      // length of the swell, times the fitted one
    std::atomic<float> decay { 1.0f };       // length of the fall, times the fitted one
    std::atomic<float> drive { 0.0f };
    std::atomic<int> character { 0 };        // 0 Chh1, 1 Chh2, 2 Halfhat, 3 Ohh1, 4 Ohh2, 5 Closed Hihat, 6 R&B Closed Hat, 7 Mid Hihat, 8 Rock Hihat, 9 Open Hihat (hatShapes)
    std::atomic<int> seedOverride { -1 };    // tools only: another noise realisation of the same hat
    static constexpr int numCharacters = numHatShapes;

    // only a stand-alone engine owns its layers (tools, tests); the slots of the audio engine share their voice's, and keeping the unused set on the heap
    // keeps sizeof(AudioEngine) - 16 slots - out of the stack budget of the tests
    std::unique_ptr<DrumLayers> ownedLayers;
    DrumLayers& layers;

private:
    void renderSynth (double* out, int numSamples);
    HatCore core;
    HatShape shape {};   // a copy: the character can change while the voice rings
    std::vector<double> synthBuffer;
    double sampleRate = 44100.0;
    bool active = false;
    double driveAmt = 0.0, triggerGain = 1.0, t = 0.0;
    static constexpr double declickTau = 0.004;
    bool declickActive = false;
    double declickFromLevel = 0.0, lastOutputSample = 0.0;
};
}
