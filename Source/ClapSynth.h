#pragma once
#include "MixStrip.h"
#include <JuceHeader.h>
#include <atomic>
#include <memory>
#include "ParamID.h"
#include "Sampler.h"
#include "ClapCore.h"
#include "ClapShapes.h"

namespace RawDub
{
// -1 (default) on any field means "use the matching knob" - same sentinel convention as the other drum engines.
struct ClapVoicingOverrides
{
    float color = unsetParam;   // bipolar: -1 is a real value
    float hands = -1.0f;
    float spreadMs = -1.0f;
    float bodyMs = -1.0f;
    float tail = -1.0f;
    float tailLenMs = -1.0f;
    float gateMs = -1.0f;
    float drive = -1.0f;
    float sampleLevel = -1.0f;
    float sampleTune = unsetParam;
    float synthLevel = -1.0f;
    float bits = -1.0f;
    float crushHz = -1.0f;
};

// The fifth drum engine: a hand clap (ClapCore.h) - a few hands, a noise body, a tail the gate can cut. The tail belongs to the voice (decided with the
// user): Gate cuts it, the top of its range leaves it to die on its own. Character picks which of the two HR-16 claps it is (their spectra and burst
// patterns); the knobs then shape it. Every hit of a Character is the same noise, like a sampler's; only the controls change it.
class ClapSynth
{
public:
    ClapSynth() : ownedLayers (std::make_unique<DrumLayers>()), layers (*ownedLayers) {}
    explicit ClapSynth (DrumLayers& shared) : layers (shared) {}
    void prepare (double sampleRate);
    void trigger (float levelGain = 1.0f, const ClapVoicingOverrides& overrides = {});
    void renderAdd (float* out, int numSamples, double vol = (double) defaultMixLevel (VoiceId::Snare));
    void resetToDefaults();
    void resetEngineToDefaults();
    void silence();
    std::atomic<float>* getParam (ClapParamID id);

    // the shipped defaults are the Clap character as fitted
    std::atomic<float> color { 0.0f };
    std::atomic<float> hands { 6.0f };
    std::atomic<float> spreadMs { 10.45f };
    std::atomic<float> bodyMs { 3.63f };
    std::atomic<float> tail { 0.276f };
    std::atomic<float> tailLenMs { 51.0f };
    std::atomic<float> gateMs { 196.0f };
    std::atomic<float> drive { 0.0f };
    std::atomic<int> character { 0 };        // 0 Clap, 1 Gated (clapShapes)
    std::atomic<int> seedOverride { -1 };    // tools only: another noise realisation of the same clap
    static constexpr int numCharacters = 2;

    // only a stand-alone engine owns its layers (tools, tests); the slots of the audio engine share their voice's, and keeping the unused set on the heap
    // keeps sizeof(AudioEngine) - 16 slots - out of the stack budget of the tests
    std::unique_ptr<DrumLayers> ownedLayers;
    DrumLayers& layers;

private:
    void renderSynth (double* out, int numSamples);
    ClapCore core;
    ClapShape shape {};
    std::vector<double> synthBuffer;
    double sampleRate = 44100.0;
    bool active = false;
    double driveAmt = 0.0, triggerGain = 1.0, t = 0.0;
    static constexpr double declickTau = 0.002;
    bool declickActive = false;
    double declickFromLevel = 0.0, lastOutputSample = 0.0;
};
}
