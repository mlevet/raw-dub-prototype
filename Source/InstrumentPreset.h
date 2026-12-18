#pragma once
#include <vector>
#include "KickSynth.h"
#include "BassSynth.h"
#include "SkankSynth.h"
#include "SnareSynth.h"
#include "PercSynth.h"
#include "LeadSynth.h"
#include "ParamID.h"

namespace RawDub
{
// How a preset writes a value. Plain apply stores directly; the
// EditController passes its own setter so a preset is one undoable gesture.
struct DirectSet
{
    template <typename T>
    void operator() (std::atomic<T>& cell, T value) const { cell.store (value); }
};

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
    int engine = -1;  // instruments with engines (Bass): which one, -1 = leave as is
    int legato = -1;  // 0/1, -1 = leave as is
    int voicing = -1; // Skank: 0 close / 1 open, -1 = leave as is
    int modeSet = -1; // Snare / Perc: Resonator.h modeSets index, -1 = leave as is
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

// Bass presets (SOUND_PLAN.txt Phase 4): fitted with Tools/analysis/
// fit_bass.py to each reference bassline's H2..H5 - Analog within ~1 dB
// for four of them, PD 1.3 dB for Babylon (the old sine/tanh voice was
// ~100 dB off on all five). Resonance kept <= 0.5 in the fits: a sharper
// peak on the fundamental fits one note and breaks on the next. Cutoff is the
// cutoff for a C3 and follows the note (BassSynth key tracking), so the
// fits were rescaled to C3. Length / Legato / Glide / Drift / envelopes
// come from the transcriptions and listening notes, not from a fit. Tune
// is never touched - it is the line's own root.
inline const std::vector<InstrumentPreset>& bassPresets()
{
    using B = BassParamID;
    auto v = [] (B id, float value) { return PresetValue { (int) id, value }; };
    auto tone = [&v] (float color, float sub, float cutoff, float res, float warmth, float drive)
    {
        return std::vector<PresetValue> { v (B::Color, color), v (B::Sub, sub), v (B::Cutoff, cutoff), v (B::Resonance, res),
                                          v (B::Warmth, warmth), v (B::Drive, drive), v (B::ColorEnv, 0.0f), v (B::DriveTransientAmount, 0.0f) };
    };
    auto with = [] (std::vector<PresetValue> a, std::initializer_list<PresetValue> b) { a.insert (a.end(), b); return a; };
    constexpr int analog = (int) BassEngine::Analog, pd = (int) BassEngine::PD;
    static const std::vector<InstrumentPreset> presets {
        // the shipped Classic voice, as before engines existed
        { "Classic", { v (B::Drive, 0.15f), v (B::Cutoff, 1200.0f), v (B::Resonance, 0.1f), v (B::Length, 2000.0f), v (B::Warmth, 0.12f),
                       v (B::PitchEnvAmount, 0.5f), v (B::PitchEnvDecay, 100.0f), v (B::FilterEnvAmount, 300.0f), v (B::FilterEnvDecay, 60.0f),
                       v (B::DriveTransientAmount, 0.06f), v (B::Glide, 0.0f), v (B::Drift, 0.0f) }, (int) BassEngine::Classic, 0 },
        // PD at Color 0 = a sine, given its H2/H3 by Drive + Warmth; detached
        // 8ths with the measured +0.6 st attack blip
        { "Babylon", with (tone (0.0f, 0.0f, 167.0f, 0.1f, 1.0f, 0.3f),
                           { v (B::Length, 170.0f), v (B::PitchEnvAmount, 0.6f), v (B::PitchEnvDecay, 60.0f), v (B::FilterEnvAmount, 150.0f),
                             v (B::FilterEnvDecay, 60.0f), v (B::Glide, 0.0f), v (B::Drift, 0.0f) }), pd, 0 },
        // legato 16th roll on a pedal, warm, drifting ~20 cents
        { "Solomon", with (tone (0.07f, 0.17f, 207.0f, 0.0f, 1.0f, 0.2f),
                           { v (B::Length, 1000.0f), v (B::PitchEnvAmount, 0.0f), v (B::FilterEnvAmount, 120.0f), v (B::FilterEnvDecay, 80.0f),
                             v (B::Glide, 40.0f), v (B::Drift, 15.0f) }), analog, 1 },
        // deep, round, detached
        { "Mixman", with (tone (0.07f, 0.85f, 205.0f, 0.34f, 0.26f, 0.44f),
                          { v (B::Length, 180.0f), v (B::PitchEnvAmount, 0.3f), v (B::PitchEnvDecay, 60.0f), v (B::FilterEnvAmount, 100.0f),
                            v (B::FilterEnvDecay, 60.0f), v (B::Glide, 0.0f), v (B::Drift, 0.0f) }), analog, 0 },
        // bright (H2 -8 dB), legato rolls with short slides
        { "Nomadix", with (tone (0.49f, 0.07f, 269.0f, 0.0f, 0.08f, 0.0f),
                           { v (B::Length, 600.0f), v (B::PitchEnvAmount, 0.0f), v (B::FilterEnvAmount, 150.0f), v (B::FilterEnvDecay, 70.0f),
                             v (B::Glide, 20.0f), v (B::Drift, 5.0f) }), analog, 1 },
        // very low, long held legato notes (H2 -4 dB)
        { "TNT", with (tone (0.21f, 0.59f, 229.0f, 0.09f, 0.43f, 0.0f),
                       { v (B::Length, 2000.0f), v (B::PitchEnvAmount, 0.0f), v (B::FilterEnvAmount, 80.0f), v (B::FilterEnvDecay, 100.0f),
                         v (B::Glide, 60.0f), v (B::Drift, 8.0f) }), analog, 1 },
    };
    return presets;
}

template <typename Set = DirectSet>
inline void applyPreset (BassSynth& bass, const InstrumentPreset& preset, Set set = {})
{
    for (const auto& pv : preset.values)
        if (auto* param = bass.getParam ((BassParamID) pv.paramId))
            set (*param, pv.value);
    if (preset.engine >= 0)
        set (bass.engine, preset.engine);
    if (preset.legato >= 0)
        set (bass.legato, preset.legato != 0);
}

// Skank presets (SOUND_PLAN.txt Phase 5). Babylon (Classic) and Organ
// fitted with Tools/analysis/fit_skank.py to Babylon's skank brightness
// (centroid ~1375 Hz, 48/47/5 % in 350-1k / 1-3k / 3-8k) with the open
// C minor voicing it measured as; EP and Piano are starting points by
// design, no reference measured (Piano = the Sampler engine: load a
// piano - e.g. Ableton's Upright Home Piano folder - in the Sample row).
// Tune and chord quality are the song's, never touched.
inline const std::vector<InstrumentPreset>& skankPresets()
{
    using S = SkankParamID;
    auto v = [] (S id, float value) { return PresetValue { (int) id, value }; };
    static const std::vector<InstrumentPreset> presets {
        { "Classic", { v (S::SawMix, 0.5f), v (S::Decay, 150.0f), v (S::Drive, 0.3f), v (S::Cutoff, 20000.0f), v (S::Resonance, 0.1f) },
          (int) SkankEngine::Classic, -1, 0 },
        { "Babylon", { v (S::SawMix, 0.32f), v (S::Decay, 150.0f), v (S::Drive, 0.88f), v (S::Cutoff, 2490.0f), v (S::Resonance, 0.54f) },
          (int) SkankEngine::Classic, -1, 1 },
        { "Organ",   { v (S::Color, 0.94f), v (S::Decay, 180.0f), v (S::Drive, 1.0f), v (S::Cutoff, 2620.0f), v (S::Resonance, 0.7f) },
          (int) SkankEngine::Organ, -1, 1 },
        { "EP",      { v (S::Color, 0.6f), v (S::Decay, 250.0f), v (S::Drive, 0.3f), v (S::Cutoff, 6000.0f), v (S::Resonance, 0.2f) },
          (int) SkankEngine::FM, -1, 0 },
        { "Piano",   { v (S::Decay, 300.0f), v (S::Drive, 0.1f), v (S::Cutoff, 9000.0f), v (S::Resonance, 0.1f) },
          (int) SkankEngine::Sampler, -1, 1 },
    };
    return presets;
}

template <typename Set = DirectSet>
inline void applyPreset (SkankSynth& skank, const InstrumentPreset& preset, Set set = {})
{
    for (const auto& pv : preset.values)
        if (auto* param = skank.getParam ((SkankParamID) pv.paramId))
            set (*param, pv.value);
    if (preset.engine >= 0)
        set (skank.engine, preset.engine);
    if (preset.voicing >= 0)
        set (skank.openVoicing, preset.voicing != 0);
}

// Snare presets (SOUND_PLAN.txt Phase 6): the Modal engine fitted with
// Tools/analysis/fit_snare.py to each isolated reference snare - TNT
// (Wood modes, distance 3.5) and Jungle Dub (Ring modes, 7.1: right
// modes and early ring; Ring raised from the fitted 60 to 90 ms toward
// its long -40 dB tail, the "violent resonance" the user asked for -
// stored as Tune 406 / Ring 127 since the Ring set now starts at ratio 2,
// see Resonator.h).
inline const std::vector<InstrumentPreset>& snarePresets()
{
    using S = SnareParamID;
    auto v = [] (S id, float value) { return PresetValue { (int) id, value }; };
    static const std::vector<InstrumentPreset> presets {
        { "Classic", { v (S::Tune, 180.0f), v (S::NoiseMix, 0.6f), v (S::Cutoff, 3000.0f), v (S::Resonance, 0.15f), v (S::Decay, 150.0f),
                       v (S::Drive, 0.1f) }, 0 },
        { "Wood",    { v (S::Tune, 332.0f), v (S::Ring, 46.0f), v (S::Crack, 0.26f), v (S::NoiseMix, 0.19f), v (S::Decay, 295.0f),
                       v (S::Cutoff, 1780.0f), v (S::Resonance, 0.59f), v (S::Drive, 0.13f) }, 1, -1, -1, 0 },
        { "Ring",    { v (S::Tune, 406.0f), v (S::Ring, 127.0f), v (S::Crack, 0.34f), v (S::NoiseMix, 0.48f), v (S::Decay, 241.0f),
                       v (S::Cutoff, 1780.0f), v (S::Resonance, 0.57f), v (S::Drive, 0.06f) }, 1, -1, -1, 1 },
    };
    return presets;
}

template <typename Set = DirectSet>
inline void applyPreset (SnareSynth& snare, const InstrumentPreset& preset, Set set = {})
{
    for (const auto& pv : preset.values)
        if (auto* param = snare.getParam ((SnareParamID) pv.paramId))
            set (*param, pv.value);
    if (preset.engine >= 0)
        set (snare.engine, preset.engine);
    if (preset.modeSet >= 0)
        set (snare.modeSet, preset.modeSet);
}

// Perc presets (SOUND_PLAN.txt Phase 6). Block = TNT Roots' tuned click on
// the last 16th of each beat (1.05-1.4 kHz, ~20 ms, almost no noise) -
// measured: 20 ms, noise-free, but centroid ~1.15 kHz vs ~1.74 kHz there
// (its upper partials are stronger than the Block mode set's);
// the rest are classic tuned-percussion starting points, by design.
inline const std::vector<InstrumentPreset>& percPresets()
{
    using P = PercParamID;
    auto v = [] (P id, float value) { return PresetValue { (int) id, value }; };
    auto shape = [&v] (float tune, float ring, float crack, float noise, float decay, float drive, float cutoff)
    {
        return std::vector<PresetValue> { v (P::Tune, tune), v (P::Ring, ring), v (P::Crack, crack), v (P::NoiseMix, noise),
                                          v (P::Decay, decay), v (P::Drive, drive), v (P::Cutoff, cutoff) };
    };
    static const std::vector<InstrumentPreset> presets {
        { "Block",   shape (1100.0f, 8.0f, 0.35f, 0.0f, 20.0f, 0.1f, 20000.0f),  -1, -1, -1, 3 },
        { "Rim",     shape (900.0f, 8.0f, 0.6f, 0.2f, 20.0f, 0.2f, 20000.0f),    -1, -1, -1, 0 },
        { "Clave",   shape (2200.0f, 25.0f, 0.1f, 0.0f, 10.0f, 0.0f, 20000.0f),  -1, -1, -1, 3 },
        { "Bongo",   shape (380.0f, 70.0f, 0.15f, 0.05f, 30.0f, 0.1f, 20000.0f), -1, -1, -1, 2 },
        { "Cowbell", shape (560.0f, 120.0f, 0.05f, 0.0f, 20.0f, 0.3f, 6000.0f),  -1, -1, -1, 4 },
    };
    return presets;
}

template <typename Set = DirectSet>
inline void applyPreset (PercSynth& perc, const InstrumentPreset& preset, Set set = {})
{
    for (const auto& pv : preset.values)
        if (auto* param = perc.getParam ((PercParamID) pv.paramId))
            set (*param, pv.value);
    if (preset.modeSet >= 0)
        set (perc.modeSet, preset.modeSet);
}

// Lead presets (SOUND_PLAN.txt Phase 7). TNT and Jungle fitted with
// Tools/analysis/fit_bass.py --instrument lead to the reference leads'
// H2..H5, worst case over -7 / 0 / +7 semitones (TNT: Analog, 2.1 dB;
// Jungle: Analog, 0.6 dB), cutoffs in the C4 key-tracking reference. Flute / Melodica / Horns are by
// design (Horns: a brassy filter swell; or load real brass in Sampler).
// Tune is the melody's root - never touched.
inline const std::vector<InstrumentPreset>& leadPresets()
{
    using L = LeadParamID;
    auto v = [] (L id, float value) { return PresetValue { (int) id, value }; };
    auto voice = [&v] (float color, float ratio, float cutoff, float res, float filterEnv, float attack, float length, float release,
                       float glide, float vibrato, float drive)
    {
        return std::vector<PresetValue> { v (L::Color, color), v (L::ColorEnv, 0.0f), v (L::Ratio, ratio), v (L::Cutoff, cutoff),
                                          v (L::Resonance, res), v (L::FilterEnv, filterEnv), v (L::Attack, attack), v (L::Length, length),
                                          v (L::Release, release), v (L::Glide, glide), v (L::VibratoDepth, vibrato),
                                          v (L::VibratoRate, 5.0f), v (L::Drive, drive) };
    };
    constexpr int analog = (int) LeadEngine::Analog, fm = (int) LeadEngine::FM;
    static const std::vector<InstrumentPreset> presets {
        // harmonic-rich, no vibrato, organ-like envelope
        { "TNT",      voice (0.024f, 1.0f, 734.0f, 0.0f, 0.0f, 50.0f, 150.0f, 60.0f, 20.0f, 0.0f, 0.07f), analog, 1 },
        // near-sine whistle
        { "Jungle",   voice (0.17f, 1.0f, 444.0f, 0.03f, 0.0f, 20.0f, 120.0f, 60.0f, 15.0f, 0.0f, 0.74f), analog, 1 },
        { "Flute",    voice (0.15f, 1.0f, 3000.0f, 0.1f, 0.0f, 60.0f, 200.0f, 120.0f, 30.0f, 15.0f, 0.05f), fm, 1 },
        { "Melodica", voice (0.6f, 1.0f, 1500.0f, 0.1f, 300.0f, 30.0f, 150.0f, 60.0f, 0.0f, 0.0f, 0.2f), analog, 0 },
        { "Horns",    voice (0.1f, 1.0f, 600.0f, 0.2f, 2500.0f, 60.0f, 200.0f, 100.0f, 0.0f, 6.0f, 0.3f), analog, 0 },
    };
    return presets;
}

template <typename Set = DirectSet>
inline void applyPreset (LeadSynth& lead, const InstrumentPreset& preset, Set set = {})
{
    for (const auto& pv : preset.values)
        if (auto* param = lead.getParam ((LeadParamID) pv.paramId))
            set (*param, pv.value);
    if (preset.engine >= 0)
        set (lead.engine, preset.engine);
    if (preset.legato >= 0)
        set (lead.legato, preset.legato != 0);
}

template <typename Set = DirectSet>
inline void applyPreset (KickSynth& kick, const InstrumentPreset& preset, Set set = {})
{
    for (const auto& pv : preset.values)
        if (auto* param = kick.getParam ((KickParamID) pv.paramId))
            set (*param, pv.value);
}
}
