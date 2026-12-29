#pragma once
#include "ParamID.h"
#include "VoiceId.h"
#include <array>

namespace RawDub
{
// Per-parameter metadata, one constexpr table per ParamID enum, one row
// per id, in enum order (indexed by (int) id; the static_asserts below
// tie each table's size to the enum's Count). S1 of the voice plan: the
// min/max here are the ONLY place a curve's normalised 0-1 range gets
// its real-world meaning - AudioEngine's resolve functions read them
// from here instead of carrying literals. Values are `float` on
// purpose: resolveParam computes in float, so these stay bit-identical
// to the literals they replaced.
//
// The UI sliders in MainComponent.cpp still carry their own copies of
// these ranges (kept in sync by hand, "must match resolve*" comments);
// a later stage can read them from here.
// trigger: resolved once per trigger/step. continuous: evaluated on the engine's
// control grid (ControlGrid.h) and smoothed per sample; no parameter uses it yet.
enum class ParamRate  { trigger, continuous };
enum class ParamScope { engine, voice };  // engine: reset on engine change; voice: survives it

struct ParamInfo
{
    const char* name;
    float min;
    float max;
    bool curveCapable;
    ParamRate rate;
    ParamScope scope;
};

namespace detail
{
constexpr ParamInfo row (const char* name, float lo, float hi)
{
    return { name, lo, hi, true, ParamRate::trigger, ParamScope::engine };
}
constexpr ParamInfo contRow (const char* name, float lo, float hi)
{
    return { name, lo, hi, true, ParamRate::continuous, ParamScope::engine };
}
constexpr ParamInfo voiceRow (const char* name, float lo, float hi)
{
    return { name, lo, hi, true, ParamRate::trigger, ParamScope::voice };
}
}

// DubDelay::maxFeedback (DubDelay.h) is 0.95f; that header pulls in JUCE so
// it is not included here. RawDubTests asserts the two stay equal.
inline constexpr float delayMaxFeedback = 0.95f;

using detail::row;
using detail::voiceRow;

inline constexpr std::array<ParamInfo, (size_t) DelayParamID::Count> kDelayParams {{
    row ("Feedback", 0.0f,   delayMaxFeedback),
    row ("Tone",     200.0f, 8000.0f),
    row ("Drive",    0.0f,   1.0f),
    row ("Wet",      0.0f,   1.0f),
}};

// Bass V2 table (see BassParamID). Six continuous rows (Weight, Grit, Focus, Fold, Metal, Instability) become control-grid lanes at the cut-over.
inline constexpr std::array<ParamInfo, (size_t) BassParamID::Count> kBassParams {{
    row ("Tune",            30.0f,  120.0f),
    detail::contRow ("Weight",      0.0f, 1.0f),
    detail::contRow ("Grit",        0.0f, 1.0f),
    detail::contRow ("Focus",       0.0f, 1.0f),
    detail::contRow ("Fold",        0.0f, 1.0f),
    detail::contRow ("Metal",       0.0f, 1.0f),
    row ("MetalRatio",      1.0f,   8.0f),
    detail::contRow ("Instability", 0.0f, 1.0f),
    row ("Settle",          -100.0f, 100.0f),   // cents, bipolar; provisional (E4 inconclusive)
    row ("Speed",           20.0f,  500.0f),    // ms; provisional
    row ("Length",          50.0f,  4000.0f),
    row ("Glide",           0.0f,   300.0f),
    row ("Drift",           0.0f,   50.0f),
    row ("AccentMetalFold", 0.0f,   1.0f),
    row ("AccentFocus",     0.0f,   1.0f),
    row ("AccentDecay",     20.0f,  1000.0f),
    detail::contRow ("Tone",        0.0f, 1.0f),        // Bass V3: post low-pass, 1.0 = Open
    row ("Engine",          0.0f,   4.0f),      // Bass V3: generator index per note: 0 A, 1 D, 2 F, 3 C, 4 E (FM); values past the engines that exist play A
    row ("Decay",           0.0f,   60.0f),     // dB/s, frame envelope
    row ("Release",         20.0f,  400.0f),    // ms, frame envelope
    row ("Register Weight", -1.0f,  1.0f),      // engine A, per octave above 43.65 Hz (lab pdW)
    row ("Register Grit",   -1.0f,  1.0f),      // engine A, per octave above 43.65 Hz (lab pdG)
}};

inline constexpr std::array<ParamInfo, (size_t) KickParamID::Count> kKickParams {{
    row ("Tune",        15.0f,   120.0f),
    row ("Punch",       5.0f,    120.0f),
    row ("Decay",       10.0f,   800.0f),
    row ("Drive",       0.0f,    1.0f),
    row ("Cutoff",      40.0f,   10000.0f),
    row ("Resonance",   0.0f,    0.95f),
    row ("Sweep",       0.0f,    36.0f),
    row ("Attack",      0.0f,    50.0f),
    row ("Hold",        0.0f,    300.0f),
    row ("KnockLevel",  0.0f,    1.0f),
    row ("KnockTune",   100.0f,  800.0f),
    row ("KnockDecay",  5.0f,    100.0f),
    row ("Click",       0.0f,    1.0f),
    row ("Asym",        0.0f,    1.0f),
    row ("SweepPitch",      20.0f,   250.0f),
    row ("SweepNoise",      0.0f,    1.0f),
    row ("SweepNoiseDecay", 5.0f,    300.0f),
    row ("SweepTail",       0.0f,    1.0f),
    row ("SweepOvertone",   1.2f,    4.0f),
    row ("SweepOvertoneLevel", 0.0f, 0.5f),
    row ("SweepBodyShape",  1.0f,    3.0f),
    row ("SweepOvertoneDecay", 0.3f, 3.0f),
    row ("SweepHarmonics",  0.0f,    0.3f),
    row ("SweepSub",        0.0f,    0.5f),
}};

inline constexpr std::array<ParamInfo, (size_t) SkankParamID::Count> kSkankParams {{
    row ("Tune",      200.0f, 800.0f),
    row ("Decay",     30.0f,  500.0f),
    row ("Drive",     0.0f,   1.0f),
    row ("SawMix",    0.0f,   1.0f),
    row ("Cutoff",    200.0f, 20000.0f),
    row ("Resonance", 0.0f,   0.95f),
    row ("Color",     0.0f,   1.0f),
}};

inline constexpr std::array<ParamInfo, (size_t) SnareParamID::Count> kSnareParams {{
    row ("Tune",        50.0f,   500.0f),
    row ("NoiseMix",    0.0f,    1.0f),
    row ("Cutoff",      200.0f,  8000.0f),
    row ("Resonance",   0.0f,    0.95f),
    row ("Decay",       30.0f,   500.0f),
    row ("Drive",       0.0f,    1.0f),
    row ("Ring",        5.0f,    1500.0f),
    row ("Crack",       0.0f,    1.0f),
    row ("Drop",        0.0f,    24.0f),
    row ("DropTime",    5.0f,    400.0f),
}};

inline constexpr std::array<ParamInfo, (size_t) HiHatParamID::Count> kHiHatParams {{
    row ("Cutoff",      2000.0f, 14000.0f),
    row ("Resonance",   0.0f,    0.95f),
    row ("Decay",       20.0f,   400.0f),
    row ("Drive",       0.0f,    1.0f),
}};

inline constexpr std::array<ParamInfo, (size_t) PercParamID::Count> kPercParams {{
    row ("Tune",        60.0f,   4000.0f),
    row ("Ring",        3.0f,    1500.0f),
    row ("Crack",       0.0f,    1.0f),
    row ("NoiseMix",    0.0f,    1.0f),
    row ("Decay",       5.0f,    500.0f),
    row ("Drive",       0.0f,    1.0f),
    row ("Cutoff",      200.0f,  20000.0f),
}};

inline constexpr std::array<ParamInfo, (size_t) ClapParamID::Count> kClapParams {{
    row ("Color",       -1.0f,   1.0f),
    row ("Hands",       1.0f,    6.0f),
    row ("Spread",      3.0f,    25.0f),
    row ("Body",        1.0f,    20.0f),
    row ("Tail",        0.0f,    1.0f),
    row ("TailLen",     10.0f,   400.0f),
    row ("Gate",        40.0f,   500.0f),
    row ("Drive",       0.0f,    1.0f),
}};

inline constexpr std::array<ParamInfo, (size_t) BlockParamID::Count> kBlockParams {{
    row ("Pitch",       -12.0f,  12.0f),
    row ("Decay",       0.25f,   4.0f),
    row ("Click",       0.0f,    2.0f),
    row ("Noise",       0.0f,    2.0f),
    row ("Drive",       0.0f,    1.0f),
}};

inline constexpr std::array<ParamInfo, (size_t) ShakerParamID::Count> kShakerParams {{
    row ("Color",       -1.0f,   1.0f),
    row ("Attack",      0.25f,   4.0f),
    row ("Decay",       0.25f,   4.0f),
    row ("Drive",       0.0f,    1.0f),
}};

inline constexpr std::array<ParamInfo, (size_t) HatParamID::Count> kHatParams {{
    row ("Color",       -1.0f,   1.0f),
    row ("Attack",      0.25f,   4.0f),
    row ("Decay",       0.25f,   4.0f),
    row ("Drive",       0.0f,    1.0f),
}};

inline constexpr std::array<ParamInfo, (size_t) LeadParamID::Count> kLeadParams {{
    row ("Tune",         100.0f,  1000.0f),
    row ("Color",        0.0f,    1.0f),
    row ("ColorEnv",     0.0f,    1.0f),
    row ("Ratio",        0.5f,    8.0f),
    row ("Cutoff",       100.0f,  20000.0f),
    row ("Resonance",    0.0f,    0.95f),
    row ("FilterEnv",    0.0f,    8000.0f),
    row ("Attack",       1.0f,    500.0f),
    row ("Length",       10.0f,   3000.0f),
    row ("Release",      5.0f,    1000.0f),
    row ("Glide",        0.0f,    300.0f),
    row ("VibratoDepth", 0.0f,    100.0f),
    row ("VibratoRate",  0.5f,    10.0f),
    row ("Drive",        0.0f,    1.0f),
}};

inline constexpr std::array<ParamInfo, (size_t) VoiceParamID::Count> kVoiceParams {{
    voiceRow ("Send0", 0.0f, 1.0f),   // delay send (return 0)
    voiceRow ("Send1", 0.0f, 1.0f),   // reserved send (return 1, inert)
    voiceRow ("SampleLevel", 0.0f,    1.0f),
    voiceRow ("SampleTune",  -24.0f,  24.0f),
    voiceRow ("SynthLevel",  0.0f,    1.0f),
    voiceRow ("Bits",        4.0f,    16.0f),
    voiceRow ("Crush",       2000.0f, 48000.0f),
}};

// The engine-scope table of a voice. A drum voice's table is its ACTIVE drum
// engine's; voice -1 is the delay. The sample layer is not in these tables
// (voice scope, kVoiceParams).
struct ParamTable { const ParamInfo* rows; int count; };
inline constexpr std::array<ParamInfo, (size_t) CymbalParamID::Count> kCymbalParams {{
    row ("Color",       -1.0f,   1.0f),
    row ("Attack",      0.25f,   4.0f),
    row ("Decay",       0.25f,   4.0f),
    row ("Drive",       0.0f,    1.0f),
}};

template <size_t N>
constexpr ParamTable tableOf (const std::array<ParamInfo, N>& a) { return { a.data(), (int) N }; }
inline ParamTable drumEngineTable (DrumEngine e)
{
    switch (e)
    {
        case DrumEngine::Kick:  return tableOf (kKickParams);
        case DrumEngine::Snare: return tableOf (kSnareParams);
        case DrumEngine::HiHat: return tableOf (kHiHatParams);
        case DrumEngine::Perc:  return tableOf (kPercParams);
        case DrumEngine::Clap:  return tableOf (kClapParams);
        case DrumEngine::Block: return tableOf (kBlockParams);
        case DrumEngine::Shaker: return tableOf (kShakerParams);
        case DrumEngine::Hat: return tableOf (kHatParams);
        case DrumEngine::Cymbal: return tableOf (kCymbalParams);
        case DrumEngine::Count: break;
    }
    return { nullptr, 0 };
}
inline ParamTable engineParamTable (int voice, DrumEngine drumEngine)
{
    if (voice < 0)
        return tableOf (kDelayParams);
    switch ((VoiceId) voice)
    {
        case VoiceId::Bass:  return tableOf (kBassParams);
        case VoiceId::Skank: return tableOf (kSkankParams);
        case VoiceId::Lead:  return tableOf (kLeadParams);
        default: break;
    }
    return drumEngineTable (drumEngine);
}

// Lookup by id. Plain array index - safe on the audio thread.
constexpr const ParamInfo& info (DelayParamID id) { return kDelayParams[(size_t) id]; }
constexpr const ParamInfo& info (BassParamID id)  { return kBassParams[(size_t) id]; }
constexpr const ParamInfo& info (KickParamID id)  { return kKickParams[(size_t) id]; }
constexpr const ParamInfo& info (SkankParamID id) { return kSkankParams[(size_t) id]; }
constexpr const ParamInfo& info (SnareParamID id) { return kSnareParams[(size_t) id]; }
constexpr const ParamInfo& info (HiHatParamID id) { return kHiHatParams[(size_t) id]; }
constexpr const ParamInfo& info (PercParamID id)  { return kPercParams[(size_t) id]; }
constexpr const ParamInfo& info (ShakerParamID id) { return kShakerParams[(size_t) id]; }
constexpr const ParamInfo& info (HatParamID id) { return kHatParams[(size_t) id]; }
constexpr const ParamInfo& info (CymbalParamID id) { return kCymbalParams[(size_t) id]; }
constexpr const ParamInfo& info (BlockParamID id) { return kBlockParams[(size_t) id]; }
constexpr const ParamInfo& info (ClapParamID id)  { return kClapParams[(size_t) id]; }
constexpr const ParamInfo& info (LeadParamID id)  { return kLeadParams[(size_t) id]; }
constexpr const ParamInfo& info (VoiceParamID id) { return kVoiceParams[(size_t) id]; }
}
