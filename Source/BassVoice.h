#pragma once
#include <JuceHeader.h>
#include "BassV2Dsp.h"
#include "BassDDsp.h"
#include "BassFDsp.h"
#include "BassEDsp.h"
#include "BassV2Mapping.h"
#include "TptLowpass4.h"
#include "ParamID.h"
#include "ParamInfo.h"
#include "MixStrip.h"
#include <array>
#include <atomic>

namespace RawDub
{
// Per-note values resolved by the engine (curve > section override > knob). A field equal to unsetParam means "use the live knob".
struct BassVoicingOverrides
{
    std::array<float, (size_t) BassParamID::Count> v;
    BassVoicingOverrides() { v.fill (unsetParam); }
    float& operator[] (BassParamID id) { return v[(size_t) id]; }
    float operator[] (BassParamID id) const { return v[(size_t) id]; }
};

// Per-sample values of the continuous Bass lanes for the chunk being rendered (the engine's control grid, ControlGrid.h): v[id] is null when that
// parameter has no lane, otherwise at least as many samples as the renderAdd call. The voice reads them where it starts a 32-sample tick.
struct BassLaneView
{
    std::array<const float*, (size_t) BassParamID::Count> v {};
};

// Bass V2 voice (P3): asymmetric shaped sine at a fixed 8x, polyphase decimation, one-cycle correlation Sub Lock and a 4th-order 25 Hz high-pass compensation
// (Source/BassV2Dsp.h, validated in Tools/bench against the offline prototype), followed by the note envelope and the step level.
// Gains are applied AFTER the lock (the lock must see the unscaled signal). One 32-sample tick of control, the same grid the lanes use.
// The six continuous rows come from the control-grid lanes (DRAW, P4), else the per-note curve/override value, else the live knob. Settle/Speed (pitch
// settle) and the accent amounts/decay (P5) are per-note values.
class BassVoice
{
public:
    BassVoice() { resetToDefaults(); }
    void prepare (double sampleRate);
    void trigger (int semitoneOffset, float levelGain, const BassVoicingOverrides& overrides = {}, bool accent = false);
    // lanes: the control-grid values of the continuous rows for this call (P4, DRAW). Null (stopped transport, tests): the per-note value or the knob.
    void renderAdd (float* out, int numSamples, double vol = (double) defaultMixLevel (VoiceId::Bass), const BassLaneView* lanes = nullptr);
    void resetToDefaults();
    std::atomic<float>* getParam (BassParamID id) { return &knobs[(size_t) id]; }

    // defaults: a clean, deep, round starting timbre (pattern C of E9b), no accent push, Drift 0, Accent decay 150 ms (D1, D11)
    static constexpr float defaultOf (BassParamID id)
    {
        switch (id)
        {
            case BassParamID::Tune:        return 43.65f;
            case BassParamID::Weight:      return 0.216f;   // bias 0.07 (Babylon)
            case BassParamID::Grit:        return 0.4f;
            case BassParamID::MetalRatio:  return 1.41f;
            case BassParamID::Speed:       return 100.0f;
            case BassParamID::Length:      return 2000.0f;
            case BassParamID::AccentDecay: return 150.0f;
            case BassParamID::Tone:        return 1.0f;     // Open
            case BassParamID::Release:     return 100.0f;
            default:                       return 0.0f;
        }
    }

    std::atomic<bool> legato { false };
    // D6: one constexpr, no control. E9 voice gain 0.209 (-6.6 dB re 0.5/A) plus the +6 dB approved after the P3 listening; a Normal step (0.85) plays at 0.209 * 1.9953.
    static constexpr double voiceGain = 0.209 * 1.9952623149688795 / 0.85;
    double latencySamples() const { return voice.latencySamples(); }   // engines A and D share the same decimation chain
    // level of engine D relative to A at the same slider travel (measured, Tools/analysis; see docs/architecture/BASS_V3_ENGINE_D.md)
    static constexpr float kEngineCGain = 0.8f;   // measured on an 8-note phrase: C Illbient peak -3.9 dB / RMS -11 dB (A: -4.7 / -9.9); resonance 0.8 is loud, see BASS_V3_ENGINE_C.md
    static constexpr float kEngineFGain = 1.0f;   // level of engine F relative to A, measured: see docs/architecture/BASS_V3_ENGINE_F.md
    static constexpr float kEngineEGain = 1.14f;   // level of engine E relative to A, measured: see docs/architecture/BASS_V3_ENGINE_E.md
    static constexpr float kEngineDGain = 3.5f;   // D peaks about 2 dB under A on the same notes (D crest 8.4 dB, A 4.2); equal RMS would push D to -2 dBFS

private:
    static constexpr double attackTau = 0.003, chokeTau = 0.008;
    double releaseTau = 0.1, decayDbPerSec = 0.0;   // per note (snapshot): Release and Decay
    static constexpr double kRegisterRefHz = 43.65; // Register: the pitch at which Weight and Grit are what their rows say (the lab's pd_ref)
    // the held level: 1 for a flat hold, else it falls at decayDbPerSec down to -60 dB (the lab's envelope, dec_db_s)
    double decayGain (double tt) const { return decayDbPerSec > 0.0 ? std::max (0.001, std::pow (10.0, -decayDbPerSec * tt / 20.0)) : 1.0; }
    void applyTrigger (int semitoneOffset, float levelGain, const BassVoicingOverrides& ov, bool accent);
    void snapshot (int semitoneOffset, float levelGain, const BassVoicingOverrides& ov);
    // lane (this call) > the per-note curve/override value > the live knob
    float knob (BassParamID id) const
    {
        if (lanesNow != nullptr && lanesNow->v[(size_t) id] != nullptr)
            return lanesNow->v[(size_t) id][laneIndex];
        const float o = noteOv[(size_t) id];
        return o > unsetParam * 0.5f ? o : knobs[(size_t) id].load();
    }
    void runTick();
    // the six continuous timbre knobs: lane (DRAW) > per-note value > live knob through the 5 ms one-pole smoother (stopped transport; while it runs the same smoothing sits in AudioEngine::evaluateLanes)
    float contKnob (BassParamID id)
    {
        if (lanesNow != nullptr && lanesNow->v[(size_t) id] != nullptr)
            return lanesNow->v[(size_t) id][laneIndex];
        const float o = noteOv[(size_t) id];
        if (o > unsetParam * 0.5f)
            return o;
        const float raw = knobs[(size_t) id].load();
        const float ms = bassv2::kKnobSmoothMs;
        float& s = smoothed[(size_t) id];
        if (ms <= 0.0f || ! smoothPrimed[(size_t) id]) { s = raw; smoothPrimed[(size_t) id] = true; return raw; }
        s += (1.0f - std::exp (-(float) bassv2::kTick / ((float) sampleRate * ms * 0.001f))) * (raw - s);
        return s;
    }
    std::array<float, (size_t) BassParamID::Count> smoothed {};
    std::array<bool, (size_t) BassParamID::Count> smoothPrimed {};
    double nextUni();

    double sampleRate = 44100.0;
    const BassLaneView* lanesNow = nullptr;
    int laneIndex = 0;
    bassv2::Voice<true> voice;                 // engine A
    bassv2::SawPulseVoice dVoice;              // engine D
    bassv2::SawPulseVoice cVoice;              // engine C: the same filter and tail as D with a triangle/square oscillator
    bassv2::AdditiveVoice fVoice;              // engine F
    bassv2::FmVoice eVoice;                    // engine E
    TptLowpass4 toneFilter;      // Tone: after the Sub Lock, before the envelope and gains
    double toneMix = 0.0;        // 0 = Open (untouched), 1 = filtered; 5 ms crossfade between the two
    std::array<std::atomic<float>, (size_t) BassParamID::Count> knobs;
    std::array<float, (size_t) BassParamID::Count> noteOv;
    float tickBuf[bassv2::kTick] {};
    int tickPos = bassv2::kTick;
    int engineNow = 0;           // the generator of the running note: fixed at its trigger (a legato retrigger keeps it, the generator state belongs to the note)
    bool active = false, choking = false;
    double t = 0, holdSeconds = 2.0, triggerGain = 1.0, gainNow = 1.0, gainStep = 0.0, currentAmpEnv = 0, chokeStartAmp = 0, chokeT = 0;
    double freq = 55.0, glideFreq = 55.0, glideSeconds = 0.0, driftCents = 0.0, driftTarget = 0, driftValue = 0, driftCountdown = 0;
    double ratio = 1.41;
    uint64_t rng = 0x2545F4914F6CDD1Dull;
    int pendingSemitone = 0; float pendingLevel = 1.0f; bool pendingAccent = false; BassVoicingOverrides pendingOv;
    // P5: pitch settle (per note) and the accent push (carried over between notes, D7 preference: it keeps decaying through the next notes)
    double settleCents = 0, settleTau = 0.1, noteAge = 0;
    bool accentOn = false; double accentAge = 0, accentTau = 0.15; float accentMF = 0, accentF = 0;
    // Accent pushes at amount 1, in the voice's internal units: the deepest settings of the experiments (E7): Metal index +0.50 (G5; G3 is amount 0.9 = +0.45),
    // Fold depth +0.12/0.9 (G3 at amount 0.9 = +0.12), Focus depth +0.25 (G4). Grit +0.25 (every E7 accent): driven by the same two amounts, full as soon as either
    // reaches 1/16 (so a Grit-only accent, the E7 G1, is a small amount, and Metal/Fold/Focus join as the amounts rise). All share the one AccentDecay.
    static constexpr float kAccentOpenOct = 2.0f, kAccentPulse = 0.6f;   // engines D and F: cutoff / rolloff octaves at full accent amount; D: Pulse-row push
    static constexpr float kAccentIndex = 3.0f;                          // engine E: index added at full "Accent Index"
    static constexpr float kAccentBrightDb = 8.0f;                       // engine F: tilt lowered by this many dB at full "Accent Bright"
    static constexpr float kAccentMetal = 0.50f, kAccentFold = 0.12f / 0.9f, kAccentFocus = 0.25f, kAccentGrit = 0.25f, kAccentGritRamp = 16.0f;
    float accentG = 0;
    void startAccent();
};
}
