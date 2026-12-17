#pragma once
#include "MixStrip.h"
#include <JuceHeader.h>
#include <atomic>
#include "ParamID.h"
#include "Sampler.h"

namespace RawDub
{
// -1 (default) on any field means "use the matching knob" - same sentinel
// convention as every other instrument.
struct LeadVoicingOverrides
{
    float tuneHz = -1.0f;
    float color = -1.0f;
    float colorEnv = -1.0f;
    float ratio = -1.0f;
    float cutoffHz = -1.0f;
    float resonance = -1.0f;
    float filterEnv = -1.0f;
    float attackMs = -1.0f;
    float lengthMs = -1.0f;
    float releaseMs = -1.0f;
    float glideMs = -1.0f;
    float vibratoCents = -1.0f;
    float vibratoHz = -1.0f;
    float drive = -1.0f;
};

// The melody voice - SOUND_PLAN.txt Phase 7: leads and horns. UK digital
// roots took its melodies from analog monos (a Yamaha CS01 is the classic
// story), FM, and the dated PCM flutes / melodicas / brass of rompler
// modules. Mono, with Legato + Glide and a delayed Vibrato (fades in after
// the attack, the way a player adds it to held notes).
//   Analog  - saw <-> square (Color, polyBLEP) through a 24 dB lowpass with
//             its own envelope (Filter Env). TNT Roots' lead measures as a
//             filtered saw with no vibrato.
//   FM      - 2 operators: Ratio, index from Color (+ Color Env) - flutes,
//             whistles (Jungle Dub's near-sine lead), FM brass.
//   Sampler - the user's own one-shots or noted folders (brass, winds,
//             melodica, marimba / Ikembe...), retuned by playback rate;
//             glide and vibrato retune it live.
// Amplitude: Attack -> hold for Length -> Release (all three in ms).
enum class LeadEngine { Analog = 0, FM, Sampler, Count };

class LeadSynth
{
public:
    void prepare (double sampleRate);
    void trigger (int semitoneOffset = 0, float levelGain = 1.0f, const LeadVoicingOverrides& overrides = {});
    void renderAdd (float* out, int numSamples, double vol = (double) defaultMixLevel (VoiceId::Lead));
    void resetToDefaults();
    std::atomic<float>* getParam (LeadParamID id);

    std::atomic<int> engine { (int) LeadEngine::Analog };
    std::atomic<bool> legato { true };
    std::atomic<float> tuneHz { 392.0f };       // root (G4) - steps move ±12 semitones around it
    std::atomic<float> color { 0.0f };          // Analog: saw (0) -> square (1); FM: index
    std::atomic<float> colorEnv { 0.0f };       // added to Color at the attack, decaying
    std::atomic<float> ratio { 1.0f };          // FM modulator ratio
    std::atomic<float> cutoffHz { 3000.0f };    // for a C4 - follows the note (key tracking)
    std::atomic<float> resonance { 0.2f };
    std::atomic<float> filterEnv { 1000.0f };   // Hz added to Cutoff at the attack, decaying
    std::atomic<float> attackMs { 50.0f };
    std::atomic<float> lengthMs { 200.0f };
    std::atomic<float> releaseMs { 80.0f };
    std::atomic<float> glideMs { 30.0f };
    std::atomic<float> vibratoCents { 0.0f };
    std::atomic<float> vibratoHz { 5.0f };
    std::atomic<float> drive { 0.1f };
    // Fader level, mute and the delay send live in AudioEngine's MixStrip
    // (MixStrip.h); renderAdd takes the gain. delaySendParam is only the
    // engine-wired pointer to that strip's send-0 value, so getParam
    // (DelaySend) keeps working for presets, project IO and the UI rows.
    std::atomic<float>* delaySendParam = nullptr;
    SampleSlot sample;

private:
    double polyBlep (double ph, double inc) const;

    double sampleRate = 44100.0;
    bool active = false;
    double phase = 0.0, modPhase = 0.0, vibPhase = 0.0;
    double freq = 392.0, glideFreq = 392.0;
    double t = 0.0;          // time in the amplitude envelope
    double envT = 0.0;       // time since the last (re)attack, for filter / colour envelopes and vibrato fade
    double ampStart = 0.0, currentAmp = 0.0;
    double attackSeconds = 0.05, holdSeconds = 0.2, releaseSeconds = 0.08;
    double glideCoeff = 1.0;
    double colorAmt = 0.0, colorEnvAmt = 0.0, ratioAmt = 1.0, cutoffAmt = 3000.0, resAmt = 0.2, filterEnvAmt = 1000.0;
    double vibratoCentsAmt = 0.0, vibratoHzAmt = 5.0, driveAmt = 0.1, triggerGain = 1.0;
    int engineSnapshot = 0;
    // two cascaded TPT (Zavalishin) state-variable lowpasses: stable at any
    // cutoff, unlike the Chamberlin SVF used elsewhere, which oscillates
    // at Nyquist once key tracking pushes the cutoff high (found by test)
    double ic1a = 0.0, ic2a = 0.0, ic1b = 0.0, ic2b = 0.0;
    SampleVoice sampleVoice;
    const Sample* playingZone = nullptr;
    std::vector<double> scratch;
};
}
