#pragma once
#include <vector>
#include "KickSynth.h"
#include "ParamID.h"

namespace RawDub
{
// Factory presets: a name plus base-knob values by paramId. Applying one
// only sets the instrument's base knobs - pattern curves and section
// overrides still win over them during playback, exactly as they win over
// a knob moved by hand (see AudioEngine's resolveParam). Volume, Mute and
// Delay Send are mix decisions, not voicing, so presets leave them alone.
struct PresetValue
{
    int paramId;
    float value;
};

struct InstrumentPreset
{
    const char* name;
    std::vector<PresetValue> values;
};

// Babylon / Jungle / TNT were fitted with Tools/analysis/fit_kick.py against
// the averaged reference kicks (REFERENCE_MEASUREMENTS.txt), then rounded.
// Fit distances: Babylon 5.5, TNT 4.7 - close on every measured feature;
// Jungle 9.4 (body at 48 Hz and Drive 0 held fixed) - the closest the layers
// get: its short spike + lower tail is likely a processed sample, see
// SOUND_PLAN.txt Phase 3. Babylon and TNT fits land their body near 40 Hz
// with a long sweep: still ~58 Hz at 90 ms, as measured, then lower - part
// of that low tail may be bass residue in the references, so trust ears.
inline const std::vector<InstrumentPreset>& kickPresets()
{
    using K = KickParamID;
    auto v = [] (K id, float value) { return PresetValue { (int) id, value }; };
    static const std::vector<InstrumentPreset> presets {
        // The pre-layers RawDub kick (old defaults: 60 Hz start, 30 Hz body)
        { "Classic", { v (K::Tune, 30.0f), v (K::Sweep, 12.0f), v (K::Punch, 40.0f), v (K::Attack, 0.0f), v (K::Hold, 0.0f),
                       v (K::Decay, 220.0f), v (K::KnockLevel, 0.0f), v (K::KnockTune, 250.0f), v (K::KnockDecay, 25.0f),
                       v (K::Click, 0.0f), v (K::Drive, 0.2f), v (K::Asym, 0.0f), v (K::Cutoff, 8000.0f), v (K::Resonance, 0.1f) } },
        // also the shipped default (KickSynth's initial values / resetToDefaults)
        { "Babylon", { v (K::Tune, 40.0f), v (K::Sweep, 23.6f), v (K::Punch, 43.5f), v (K::Attack, 25.0f), v (K::Hold, 9.5f),
                       v (K::Decay, 59.5f), v (K::KnockLevel, 0.0f), v (K::KnockTune, 250.0f), v (K::KnockDecay, 25.0f),
                       v (K::Click, 0.07f), v (K::Drive, 0.15f), v (K::Asym, 0.12f), v (K::Cutoff, 8000.0f), v (K::Resonance, 0.1f) } },
        { "Jungle",  { v (K::Tune, 48.0f), v (K::Sweep, 8.5f), v (K::Punch, 60.0f), v (K::Attack, 37.5f), v (K::Hold, 2.5f),
                       v (K::Decay, 10.0f), v (K::KnockLevel, 0.92f), v (K::KnockTune, 106.0f), v (K::KnockDecay, 18.0f),
                       v (K::Click, 0.32f), v (K::Drive, 0.0f), v (K::Asym, 0.34f), v (K::Cutoff, 8000.0f), v (K::Resonance, 0.1f) } },
        { "TNT",     { v (K::Tune, 41.0f), v (K::Sweep, 12.5f), v (K::Punch, 47.0f), v (K::Attack, 5.0f), v (K::Hold, 54.0f),
                       v (K::Decay, 15.0f), v (K::KnockLevel, 0.12f), v (K::KnockTune, 284.0f), v (K::KnockDecay, 98.0f),
                       v (K::Click, 0.08f), v (K::Drive, 0.08f), v (K::Asym, 0.48f), v (K::Cutoff, 8000.0f), v (K::Resonance, 0.1f) } },
    };
    return presets;
}

inline void applyPreset (KickSynth& kick, const InstrumentPreset& preset)
{
    for (const auto& pv : preset.values)
        if (auto* param = kick.getParam ((KickParamID) pv.paramId))
            param->store (pv.value);
}
}
