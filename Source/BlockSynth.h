#pragma once
#include "MixStrip.h"
#include <JuceHeader.h>
#include <atomic>
#include <memory>
#include "ParamID.h"
#include "Sampler.h"
#include "BlockCore.h"
#include "BlockShapes.h"

namespace RawDub
{
// -1 (default) on any field means "use the matching knob" - same sentinel convention as the other drum engines.
struct BlockVoicingOverrides
{
    float pitch = unsetParam;   // semitones, bipolar: -1 is a real value
    float decay = -1.0f;
    float click = -1.0f;
    float noise = -1.0f;
    float drive = -1.0f;
    float sampleLevel = -1.0f;
    float sampleTune = unsetParam;
    float synthLevel = -1.0f;
    float bits = -1.0f;
    float crushHz = -1.0f;
};

// The sixth drum engine: a wood or plastic block (BlockCore.h) - a few damped resonances, a click and a little noise. Character picks which of the eight
// Alesis HR-16 sounds it is (the blocks Loblock, Hiblock, Jam Block, Synth Block, then the rims Rim, Sidestick, Gated Sidestick, Hi Picolo Rim: their resonances,
// click and noise); the knobs then shape it. Every hit of a
// Character is the same noise, like a sampler's; only the controls change it.
class BlockSynth
{
public:
    BlockSynth() : ownedLayers (std::make_unique<DrumLayers>()), layers (*ownedLayers) {}
    explicit BlockSynth (DrumLayers& shared) : layers (shared) {}
    void prepare (double sampleRate);
    void trigger (float levelGain = 1.0f, const BlockVoicingOverrides& overrides = {}, int semitoneOffset = 0);   // the step's pitch lane adds to the Pitch knob
    void renderAdd (float* out, int numSamples, double vol = (double) defaultMixLevel (VoiceId::Snare));
    void resetToDefaults();
    void resetEngineToDefaults();
    void silence();
    std::atomic<float>* getParam (BlockParamID id);

    // the shipped defaults are the Loblock character as fitted
    std::atomic<float> pitch { 0.0f };       // semitones
    std::atomic<float> decay { 1.0f };       // length of the resonances and the noise, times the fitted one
    std::atomic<float> click { 1.0f };       // level of the stick click, times the fitted one
    std::atomic<float> noise { 1.0f };       // level of the body noise, times the fitted one
    std::atomic<float> drive { 0.0f };
    std::atomic<int> character { 0 };        // 0 Loblock, 1 Hiblock, 2 Jam Block, 3 Synth Block, 4 Rim, 5 Sidestick, 6 Gated Sidestick, 7 Hi Picolo Rim, 8 Hicow, 9 Locow, 10 Clave, 11 Hicon, 12 Locon, 13 Open Conga, 14 Conga Slap, 15 Ambient Bongo
    std::atomic<int> seedOverride { -1 };    // tools only: another noise realisation of the same block
    static constexpr int numCharacters = 16;

    // only a stand-alone engine owns its layers (tools, tests); the slots of the audio engine share their voice's, and keeping the unused set on the heap
    // keeps sizeof(AudioEngine) - 16 slots - out of the stack budget of the tests
    std::unique_ptr<DrumLayers> ownedLayers;
    DrumLayers& layers;

private:
    void renderSynth (double* out, int numSamples);
    BlockCore core;
    BlockShape shape {};
    std::vector<double> synthBuffer;
    double sampleRate = 44100.0;
    bool active = false;
    double driveAmt = 0.0, triggerGain = 1.0, t = 0.0;
    static constexpr double declickTau = 0.004;
    bool declickActive = false;
    double declickFromLevel = 0.0, lastOutputSample = 0.0;
};
}
