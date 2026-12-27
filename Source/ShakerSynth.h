#pragma once
#include "MixStrip.h"
#include <JuceHeader.h>
#include <atomic>
#include <memory>
#include "ParamID.h"
#include "Sampler.h"
#include "ShakerCore.h"
#include "ShakerShapes.h"

namespace RawDub
{
// -1 (default) on any field means "use the matching knob" - same sentinel convention as the other drum engines.
struct ShakerVoicingOverrides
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

// The seventh drum engine: a shaker (ShakerCore.h) - a bright noise that swells, peaks and dies away. Character picks which Alesis HR-16 shaker, maraca, cabasa or tambourine it is (their
// spectrum and envelope); the knobs then shape it. Every hit of a Character is the same noise, like a sampler's; only the controls change it.
class ShakerSynth
{
public:
    ShakerSynth() : ownedLayers (std::make_unique<DrumLayers>()), layers (*ownedLayers) {}
    explicit ShakerSynth (DrumLayers& shared) : layers (shared) {}
    void prepare (double sampleRate);
    void trigger (float levelGain = 1.0f, const ShakerVoicingOverrides& overrides = {});
    void renderAdd (float* out, int numSamples, double vol = (double) defaultMixLevel (VoiceId::Snare));
    void resetToDefaults();
    void resetEngineToDefaults();
    void silence();
    std::atomic<float>* getParam (ShakerParamID id);

    // the shipped defaults are the Shaker character as fitted
    std::atomic<float> color { 0.0f };       // octaves
    std::atomic<float> attack { 1.0f };      // length of the swell, times the fitted one
    std::atomic<float> decay { 1.0f };       // length of the fall, times the fitted one
    std::atomic<float> drive { 0.0f };
    std::atomic<int> character { 0 };        // 0 Shaker, 1 Mara1, 2 Mara2, 3 Cabasa A, 4 Cabasa B, 5 Fast Cabasa, 6 Tamb, 7 Tambourine (shakerShapes)
    std::atomic<int> seedOverride { -1 };    // tools only: another noise realisation of the same shaker
    static constexpr int numCharacters = 8;

    // only a stand-alone engine owns its layers (tools, tests); the slots of the audio engine share their voice's, and keeping the unused set on the heap
    // keeps sizeof(AudioEngine) - 16 slots - out of the stack budget of the tests
    std::unique_ptr<DrumLayers> ownedLayers;
    DrumLayers& layers;

private:
    void renderSynth (double* out, int numSamples);
    ShakerCore core;
    ShakerShape shape {};
    std::vector<double> synthBuffer;
    double sampleRate = 44100.0;
    bool active = false;
    double driveAmt = 0.0, triggerGain = 1.0, t = 0.0;
    static constexpr double declickTau = 0.004;
    bool declickActive = false;
    double declickFromLevel = 0.0, lastOutputSample = 0.0;
};
}
