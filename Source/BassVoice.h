#pragma once
#include "BassV2Mapping.h"
#include "ParamID.h"
#include "ParamInfo.h"
#include <array>
#include <atomic>

namespace RawDub
{
// Bass V2 voice, stage P2: SKELETON ONLY. It holds the sixteen knobs with their defaults and renders silence. It is not owned by AudioEngine, not serialised and not
// audible; the old BassSynth still renders the Bass voice. The DSP (8x shaper, halfband decimation, corr Sub Lock, 20 Hz compensation) is the one validated in
// Tools/bench (bassv2_voice.h) and arrives in P3 together with the cut-over, the project format version 3 and the golden re-record (with consent).
class BassVoice
{
public:
    void prepare (double sampleRate) { this->sampleRate = sampleRate; }
    void trigger (int /*semitoneOffset*/, float /*levelGain*/, bool /*accent*/) {}
    void renderAdd (float* /*out*/, int /*numSamples*/, double /*vol*/ = 1.0) {}   // silent until P3

    // defaults: a clean, deep, round starting timbre (pattern C of E9b), no accent push, Drift 0, Accent decay 150 ms (D1, D11)
    static constexpr float defaultOf (BassV2ParamID id)
    {
        switch (id)
        {
            case BassV2ParamID::Tune:            return 43.65f;
            case BassV2ParamID::Weight:          return 0.216f;   // bias 0.07 (Babylon)
            case BassV2ParamID::Grit:            return 0.4f;
            case BassV2ParamID::MetalRatio:      return 1.41f;
            case BassV2ParamID::Speed:           return 100.0f;
            case BassV2ParamID::Length:          return 2000.0f;
            case BassV2ParamID::AccentDecay:     return 150.0f;
            default:                             return 0.0f;
        }
    }
    void resetToDefaults()
    {
        for (int i = 0; i < (int) BassV2ParamID::Count; ++i)
            knobs[(size_t) i].store (defaultOf ((BassV2ParamID) i));
        legato.store (false);
    }
    BassVoice() { resetToDefaults(); }
    std::atomic<float>& getParam (BassV2ParamID id) { return knobs[(size_t) id]; }
    std::atomic<bool> legato { false };

private:
    double sampleRate = 44100.0;
    std::array<std::atomic<float>, (size_t) BassV2ParamID::Count> knobs;
};
}
