#pragma once
#include <vector>
#include "KickSynth.h"
#include "BassVoice.h"
#include "SkankSynth.h"
#include "SnareSynth.h"
#include "PercSynth.h"
#include "BlockSynth.h"
#include "ShakerSynth.h"
#include "HatSynth.h"
#include "CymbalSynth.h"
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
        // Sweep engine (SweepCore.h): anchors fitted on Alesis HR-16 samples (kicks and toms; the samples themselves are never copied).
        // Landing pitch, drop (st), drop time (ms), tail share, body (ms), overtone ratio, click, noise, noise decay (ms), noise colour (Hz).
        // Pitch curve, overtone and click are MEASURED on the sample (pitch track, spectral peaks, first 4 ms); body and noise by band-spectrogram fit.
        { "Bd9", { v (K::SweepPitch, 38.9f), v (K::Sweep, 18.7f), v (K::Punch, 15.9f), v (K::SweepTail, 0.83f), v (K::Decay, 48.2f), v (K::SweepBodyShape, 1.36f), v (K::SweepOvertone, 2.00f),
                       v (K::SweepOvertoneLevel, 0.00f), v (K::SweepOvertoneDecay, 1.18f), v (K::SweepHarmonics, 0.059f), v (K::SweepSub, 0.00f), v (K::Click, 0.15f), v (K::SweepNoise, 0.46f),
                       v (K::SweepNoiseDecay, 5.0f), v (K::Cutoff, 2650.0f), v (K::Drive, 0.0f) }, 1 },
        { "Rap Kick", { v (K::SweepPitch, 51.2f), v (K::Sweep, 23.9f), v (K::Punch, 9.0f), v (K::SweepTail, 0.08f), v (K::Decay, 51.4f), v (K::SweepBodyShape, 1.00f), v (K::SweepOvertone, 2.89f),
                       v (K::SweepOvertoneLevel, 0.30f), v (K::SweepOvertoneDecay, 0.30f), v (K::SweepHarmonics, 0.189f), v (K::SweepSub, 0.00f), v (K::Click, 0.28f), v (K::SweepNoise, 0.30f),
                       v (K::SweepNoiseDecay, 13.5f), v (K::Cutoff, 4020.0f), v (K::Drive, 0.0f) }, 1 },
        { "Bd1", { v (K::SweepPitch, 60.2f), v (K::Sweep, 10.2f), v (K::Punch, 133.9f), v (K::SweepTail, 0.16f), v (K::Decay, 51.6f), v (K::SweepBodyShape, 1.00f), v (K::SweepOvertone, 1.63f),
                       v (K::SweepOvertoneLevel, 0.30f), v (K::SweepOvertoneDecay, 0.67f), v (K::SweepHarmonics, 0.067f), v (K::SweepSub, 0.00f), v (K::Click, 0.12f), v (K::SweepNoise, 0.12f),
                       v (K::SweepNoiseDecay, 28.1f), v (K::Cutoff, 3010.0f), v (K::Drive, 0.0f) }, 1 },
        { "Tom5", { v (K::SweepPitch, 48.3f), v (K::Sweep, 30.0f), v (K::Punch, 7.9f), v (K::SweepTail, 0.40f), v (K::Decay, 125.0f), v (K::SweepBodyShape, 1.18f), v (K::SweepOvertone, 2.00f),
                       v (K::SweepOvertoneLevel, 0.00f), v (K::SweepOvertoneDecay, 0.74f), v (K::SweepHarmonics, 0.051f), v (K::SweepSub, 0.11f), v (K::Click, 0.06f), v (K::SweepNoise, 0.24f),
                       v (K::SweepNoiseDecay, 32.0f), v (K::Cutoff, 8000.0f), v (K::Drive, 0.0f) }, 1 },
        { "Tom1", { v (K::SweepPitch, 128.0f), v (K::Sweep, 8.7f), v (K::Punch, 14.8f), v (K::SweepTail, 0.25f), v (K::Decay, 176.7f), v (K::SweepBodyShape, 1.00f), v (K::SweepOvertone, 1.95f),
                       v (K::SweepOvertoneLevel, 0.20f), v (K::SweepOvertoneDecay, 0.30f), v (K::SweepHarmonics, 0.000f), v (K::SweepSub, 0.06f), v (K::Click, 0.30f), v (K::SweepNoise, 1.20f),
                       v (K::SweepNoiseDecay, 28.0f), v (K::Cutoff, 2370.0f), v (K::Drive, 0.0f) }, 1 },
        { "Tight", { v (K::SweepPitch, 99.8f), v (K::Sweep, 14.8f), v (K::Punch, 4.2f), v (K::SweepTail, 0.01f), v (K::Decay, 22.3f), v (K::SweepBodyShape, 1.00f), v (K::SweepOvertone, 2.93f),
                       v (K::SweepOvertoneLevel, 0.05f), v (K::SweepOvertoneDecay, 1.20f), v (K::SweepHarmonics, 0.271f), v (K::SweepSub, 0.00f), v (K::Click, 0.30f), v (K::SweepNoise, 0.43f),
                       v (K::SweepNoiseDecay, 15.3f), v (K::Cutoff, 2750.0f), v (K::Drive, 0.0f) }, 1 },
        { "Bd10", { v (K::SweepPitch, 40.6f), v (K::Sweep, 24.3f), v (K::Punch, 4.0f), v (K::SweepTail, 0.36f), v (K::Decay, 79.9f), v (K::SweepBodyShape, 1.26f), v (K::SweepOvertone, 2.00f),
                       v (K::SweepOvertoneLevel, 0.00f), v (K::SweepOvertoneDecay, 0.89f), v (K::SweepHarmonics, 0.066f), v (K::SweepSub, 0.00f), v (K::Click, 0.00f), v (K::SweepNoise, 0.44f),
                       v (K::SweepNoiseDecay, 34.2f), v (K::Cutoff, 6580.0f), v (K::Drive, 0.0f) }, 1 },
    };
    return presets;
}

// Bass V2 presets. Values are the NORMALISED sliders (Fold and Focus sliders are the internal depths of the experiments) (see BassV2Mapping.h); Tune is never touched (the line's own root).
// The seven gallery sounds of the offline experiments (E7) are reproduced faithfully (Tools/analysis/parity_*.py, docs/architecture/BASS_V2_PARITY_AUDIT.md):
//   Round = G1 (round core, Grit-only accent), Snap = G3 (accent pushes Metal+Fold), Bite = G4 (accent pushes Focus), Hint = G6 (steady hint of Metal/Fold/Focus/Instability),
//   Rust = C5, Rattle = C6 (+ Instability), Wreck = C7 (the destroyed end). Edge is G6 with the G3 accent. Heavy and Glide are plain voicings.
// Accent amounts: the first few percent of either amount open Grit on accents (full at 1/16); Metal/Fold/Focus join as it rises (BassVoice.h), so "Grit-only" is 0.06.
// Length is 400 ms in the gallery presets (the experiments' notes last 0.2 to 0.6 s; the per-step Decay scale reaches 0.1 to 1.6 s from there).
inline const std::vector<InstrumentPreset>& bassPresets()
{
    using B = BassParamID;
    auto v = [] (B id, float value) { return PresetValue { (int) id, value }; };
    auto base = [&v] { return std::vector<PresetValue> { v (B::Weight, BassVoice::defaultOf (B::Weight)), v (B::Grit, BassVoice::defaultOf (B::Grit)), v (B::Focus, 0.0f),
                                                          v (B::Fold, 0.0f), v (B::Metal, 0.0f), v (B::MetalRatio, BassVoice::defaultOf (B::MetalRatio)), v (B::Instability, 0.0f),
                                                          v (B::Length, 400.0f), v (B::Glide, 0.0f),
                                                          v (B::AccentMetalFold, 0.0f), v (B::AccentFocus, 0.06f), v (B::AccentDecay, 100.0f), v (B::Tone, 1.0f), v (B::Engine, 0.0f),
                                                          v (B::Speed, BassVoice::defaultOf (B::Speed)), v (B::Decay, 0.0f), v (B::Release, BassVoice::defaultOf (B::Release)),
                                                          v (B::RegisterWeight, 0.0f), v (B::RegisterGrit, 0.0f) }; };
    auto with = [] (std::vector<PresetValue> a, std::initializer_list<PresetValue> b) { for (const auto& x : b) { for (auto& y : a) if (y.paramId == x.paramId) { y.value = x.value; goto next; } a.push_back (x); next:; } return a; };
    static const std::vector<InstrumentPreset> presets {
        { "Round",  base(), -1, 0 },                                                                                                                            // G1
        { "Snap",   with (base(), { v (B::AccentMetalFold, 0.9f), v (B::AccentFocus, 0.0f), v (B::AccentDecay, 120.0f) }), -1, 0 },                          // G3
        { "Bite",   with (base(), { v (B::AccentFocus, 1.0f), v (B::AccentDecay, 120.0f) }), -1, 0 },                                                         // G4
        { "Hint",   with (base(), { v (B::Metal, 0.0258f), v (B::Fold, 0.04f), v (B::Instability, 0.3618f), v (B::Focus, 0.06f) }), -1, 0 },             // G6
        { "Rust",   with (base(), { v (B::Metal, 0.6102f), v (B::Fold, 0.198f) }), -1, 0 },                                                                  // C5
        { "Rattle", with (base(), { v (B::Metal, 0.6102f), v (B::Fold, 0.198f), v (B::Instability, 0.8239f) }), -1, 0 },                                     // C6
        { "Wreck",  with (base(), { v (B::Metal, 0.8454f), v (B::Fold, 0.466f), v (B::Instability, 1.0f), v (B::MetalRatio, 2.76f) }), -1, 0 },             // C7
        { "Edge",   with (base(), { v (B::Metal, 0.0258f), v (B::Fold, 0.04f), v (B::Instability, 0.3618f), v (B::Focus, 0.06f), v (B::AccentMetalFold, 0.5f), v (B::AccentFocus, 0.0f), v (B::AccentDecay, 150.0f) }), -1, 0 },
        { "Heavy",  with (base(), { v (B::Weight, 0.5f), v (B::Grit, 0.6f), v (B::Length, 2000.0f) }), -1, 0 },
        { "Glide",  with (base(), { v (B::Length, 1000.0f), v (B::Glide, 40.0f) }), -1, 1 },
        // Elastic: the frozen anchor "B_elastic_legato" (test 38/39, "tres beau facon Move You Run"): Register (Weight +0.72 / Grit -0.16 per octave) with Tone 190.9 Hz, legato with a 70 ms glide
        { "Elastic", with (base(), { v (B::Weight, 0.2117f), v (B::Grit, 0.6496f), v (B::Fold, 0.4762f), v (B::Focus, 0.1078f), v (B::Metal, 0.3722f), v (B::MetalRatio, 2.9832f),
                                     v (B::RegisterWeight, 0.7205f), v (B::RegisterGrit, -0.1576f), v (B::Tone, 0.1679f), v (B::Glide, 70.0f), v (B::Release, 160.0f), v (B::Length, 1000.0f) }), -1, 1 },
        // Engine D (saw / pulse). Rows read as Cutoff, Sweep, Pulse, Resonance, Width, Width sweep (+ Speed = sweep time): values from the lab refits through BassV2Mapping.h
        { "D Sub",   with (base(), { v (B::Engine, 1.0f), v (B::Weight, 0.2571f), v (B::Grit, 0.1159f), v (B::Focus, 0.3559f), v (B::Fold, 0.0f), v (B::Metal, 0.0833f), v (B::Instability, 0.855f),
                                      v (B::Speed, 490.0f), v (B::Decay, 24.0f), v (B::Release, 118.0f) }), -1, 0 },          // the "fascinating" Truth sub (anchor D_truth_fascinating)
        { "D Round", with (base(), { v (B::Engine, 1.0f), v (B::Weight, 0.2552f), v (B::Grit, 0.132f), v (B::Focus, 0.19f), v (B::Fold, 0.0f), v (B::Metal, 0.3333f), v (B::Instability, 0.7333f),
                                      v (B::Speed, 100.0f), v (B::Decay, 6.0f), v (B::Release, 95.0f) }), -1, 0 },            // Babylon, reduced refit
        { "D Reso",  with (base(), { v (B::Engine, 1.0f), v (B::Weight, 0.229f), v (B::Grit, 0.0087f), v (B::Focus, 0.283f), v (B::Fold, 0.4163f), v (B::Metal, 0.3333f), v (B::Instability, 0.7333f),
                                      v (B::Speed, 100.0f), v (B::Decay, 0.8f), v (B::Release, 47.0f) }), -1, 0 },            // Prowling Lion, reduced refit
        // Engine F (additive). Rows read as Tilt, Even, Hi decay, Rolloff, Hi delay, Rolloff track (BassV2Mapping.h)
        { "F Truth", with (base(), { v (B::Engine, 2.0f), v (B::Weight, 0.2930f), v (B::Grit, 0.8663f), v (B::Focus, 0.5808f), v (B::Fold, 0.2361f), v (B::Metal, 0.2250f), v (B::Instability, 0.3000f),
                                      v (B::Decay, 8.4f), v (B::Release, 158.0f) }), -1, 0 },   // Truth, reduced refit
        { "F Babylon", with (base(), { v (B::Engine, 2.0f), v (B::Weight, 0.2421f), v (B::Grit, 0.5421f), v (B::Focus, 1.0000f), v (B::Fold, 0.3022f), v (B::Metal, 0.2250f), v (B::Instability, 0.3000f),
                                      v (B::Decay, 0.0f), v (B::Release, 88.0f) }), -1, 0 },   // Babylon, reduced refit
        { "F Prowl", with (base(), { v (B::Engine, 2.0f), v (B::Weight, 0.2877f), v (B::Grit, 0.9340f), v (B::Focus, 0.8147f), v (B::Fold, 0.1388f), v (B::Metal, 0.2250f), v (B::Instability, 0.3000f),
                                      v (B::Decay, 0.0f), v (B::Release, 200.0f) }), -1, 0 },   // Prowling Lion, reduced refit
        { "F TNT", with (base(), { v (B::Engine, 2.0f), v (B::Weight, 0.3945f), v (B::Grit, 0.5429f), v (B::Focus, 0.1009f), v (B::Fold, 0.5608f), v (B::Metal, 0.2250f), v (B::Instability, 0.3000f),
                                      v (B::Decay, 0.0f), v (B::Release, 103.0f) }), -1, 0 },   // TNT, reduced refit (the dark one)
        // Engine E (FM). Rows read as Index, Sustain, Ratio, Index decay, Key track (BassV2Mapping.h): the lab fits (phrases 3, 1 and the "warming" fit), ratio 1.414 or 1
        { "E Snap", with (base(), { v (B::Engine, 4.0f), v (B::Weight, 1.0000f), v (B::Grit, 0.0783f), v (B::Focus, 0.5000f), v (B::Fold, 0.0000f), v (B::Metal, 0.1933f),
                                      v (B::Decay, 0.0f), v (B::Release, 160.0f) }), -1, 0 },   // phrase 3 fit: a hard first 10 ms, then nearly a sine
        { "E Pluck", with (base(), { v (B::Engine, 4.0f), v (B::Weight, 0.9020f), v (B::Grit, 0.0110f), v (B::Focus, 0.5000f), v (B::Fold, 0.1311f), v (B::Metal, 0.2358f),
                                      v (B::Decay, 0.0f), v (B::Release, 160.0f) }), -1, 0 },   // phrase 1 fit: a little longer, 17 ms
        { "E Sub", with (base(), { v (B::Engine, 4.0f), v (B::Weight, 0.0000f), v (B::Grit, 0.0508f), v (B::Focus, 0.3333f), v (B::Fold, 0.5505f), v (B::Metal, 0.8475f),
                                      v (B::Decay, 1.2f), v (B::Release, 60.0f) }), -1, 0 },   // "warming" fit: ratio 1, a whisper of index that follows pitch
        // Engine C (triangle / square). Rows read as Cutoff, Sweep, Square, Resonance, Key track (+ Speed = sweep time): the lab settings of the two illbient anchors and the Babylon fit
        { "C Illbient", with (base(), { v (B::Engine, 3.0f), v (B::Weight, 0.1541f), v (B::Grit, 0.4880f), v (B::Focus, 1.0000f), v (B::Fold, 1.0000f), v (B::Metal, 0.6833f),
                                      v (B::Speed, 89.0f), v (B::Decay, 0.0f), v (B::Release, 60.0f) }), -1, 0 },   // mechanical digital roots, the illbient anchor
        { "C Primitive", with (base(), { v (B::Engine, 3.0f), v (B::Weight, 0.1660f), v (B::Grit, 0.6963f), v (B::Focus, 0.7030f), v (B::Fold, 1.0000f), v (B::Metal, 0.8458f),
                                      v (B::Speed, 109.0f), v (B::Decay, 10.0f), v (B::Release, 200.0f) }), -1, 0 },   // primitive heavyweight, the second illbient anchor
        { "C Babylon", with (base(), { v (B::Engine, 3.0f), v (B::Weight, 0.1943f), v (B::Grit, 0.2957f), v (B::Focus, 1.0000f), v (B::Fold, 0.0000f), v (B::Metal, 0.3583f),
                                      v (B::Speed, 500.0f), v (B::Decay, 12.8f), v (B::Release, 95.0f) }), -1, 0 },   // Babylon fit (square, no resonance)
    };
    return presets;
}

template <typename Set = DirectSet>
inline void applyPreset (BassVoice& bass, const InstrumentPreset& preset, Set set = {})
{
    for (const auto& pv : preset.values)
        if (auto* param = bass.getParam ((BassParamID) pv.paramId))
            set (*param, pv.value);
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
        // Sweep engine (SweepCore.h): the Snar5 anchor, the Alesis HR-16A snare heard in the Aswad "Wrapped Up" stems - the body lands at 111.7 Hz after falling 9.8 semitones in 72 ms,
        // lasts 61 ms, with a little bright noise (Noise Mix 0.3, Decay 47 ms, colour open = 8000)
        { "Snar5",   { v (S::Tune, 111.7f), v (S::Drop, 9.79f), v (S::DropTime, 71.8f), v (S::Ring, 61.4f), v (S::NoiseMix, 0.3f), v (S::Decay, 47.0f),
                       v (S::Cutoff, 8000.0f), v (S::Resonance, 0.15f), v (S::Drive, 0.0f) }, 2 },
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

// Clap presets: the two Alesis HR-16 claps, fitted (ClapShapes.h): Clap (HR16A) and Gated (HR16B "Gated Claps"). `engine` here is the Character.
inline const std::vector<InstrumentPreset>& clapPresets()
{
    using C = ClapParamID;
    auto v = [] (C id, float value) { return PresetValue { (int) id, value }; };
    static const std::vector<InstrumentPreset> presets {
        { "Clap",  { v (C::Color, 0.0f), v (C::Hands, 6.0f), v (C::Spread, 10.45f), v (C::Body, 3.63f), v (C::Tail, 0.276f), v (C::TailLen, 51.0f), v (C::Gate, 196.0f), v (C::Drive, 0.0f) }, 0 },
        { "Gated", { v (C::Color, 0.0f), v (C::Hands, 6.0f), v (C::Spread, 5.66f), v (C::Body, 8.08f), v (C::Tail, 0.343f), v (C::TailLen, 49.4f), v (C::Gate, 236.0f), v (C::Drive, 0.0f) }, 1 },
    };
    return presets;
}

template <typename Set = DirectSet>
inline void applyPreset (ClapSynth& clap, const InstrumentPreset& preset, Set set = {})
{
    for (const auto& pv : preset.values)
        if (auto* param = clap.getParam ((ClapParamID) pv.paramId))
            set (*param, pv.value);
    if (preset.engine >= 0)
        set (clap.character, preset.engine);
}

// Block presets: the four Alesis HR-16 blocks and the four rims, fitted (BlockShapes.h). `engine` here is the Character. Every knob at its fitted value (Pitch 0, Decay 1,
// Click 1, Noise 1): the preset is the block.
inline const std::vector<InstrumentPreset>& blockPresets()
{
    using B = BlockParamID;
    auto v = [] (B id, float value) { return PresetValue { (int) id, value }; };
    auto fitted = [&] (const char* name, int character) { return InstrumentPreset { name, { v (B::Pitch, 0.0f), v (B::Decay, 1.0f), v (B::Click, 1.0f), v (B::Noise, 1.0f), v (B::Drive, 0.0f) }, character }; };
    static const std::vector<InstrumentPreset> presets { fitted ("Loblock", 0), fitted ("Hiblock", 1), fitted ("Jam Block", 2), fitted ("Synth Block", 3),
                                                           fitted ("Rim", 4), fitted ("Sidestick", 5), fitted ("Gated Sidestick", 6), fitted ("Hi Picolo Rim", 7), fitted ("Hicow", 8), fitted ("Locow", 9), fitted ("Clave", 10),
                                                           fitted ("Hicon", 11), fitted ("Locon", 12), fitted ("Open Conga", 13), fitted ("Conga Slap", 14),
                                                           fitted ("Ambient Bongo", 15) };
    return presets;
}

// Shaker presets: the Alesis HR-16 shakers, fitted (ShakerShapes.h). `engine` here is the Character.
inline const std::vector<InstrumentPreset>& shakerPresets()
{
    using S = ShakerParamID;
    auto v = [] (S id, float value) { return PresetValue { (int) id, value }; };
    auto fitted = [&] (const char* name, int character) { return InstrumentPreset { name, { v (S::Color, 0.0f), v (S::Attack, 1.0f), v (S::Decay, 1.0f), v (S::Drive, 0.0f) }, character }; };
    static const std::vector<InstrumentPreset> presets { fitted ("Shaker", 0), fitted ("Mara1", 1), fitted ("Mara2", 2), fitted ("Cabasa A", 3), fitted ("Cabasa B", 4), fitted ("Fast Cabasa", 5), fitted ("Tamb", 6), fitted ("Tambourine", 7) };
    return presets;
}

template <typename Set = DirectSet>
inline void applyPreset (ShakerSynth& shaker, const InstrumentPreset& preset, Set set = {})
{
    for (const auto& pv : preset.values)
        if (auto* param = shaker.getParam ((ShakerParamID) pv.paramId))
            set (*param, pv.value);
    if (preset.engine >= 0)
        set (shaker.character, preset.engine);
}

// Hat presets: the ten Alesis HR-16 hats, fitted (HatShapes.h). `engine` here is the Character.
inline const std::vector<InstrumentPreset>& hatPresets()
{
    using S = HatParamID;
    auto v = [] (S id, float value) { return PresetValue { (int) id, value }; };
    auto fitted = [&] (const char* name, int character) { return InstrumentPreset { name, { v (S::Color, 0.0f), v (S::Attack, 1.0f), v (S::Decay, 1.0f), v (S::Drive, 0.0f) }, character }; };
    static const std::vector<InstrumentPreset> presets { fitted ("Chh1", 0), fitted ("Chh2", 1), fitted ("Halfhat", 2), fitted ("Ohh1", 3), fitted ("Ohh2", 4), fitted ("Closed Hihat", 5),
                                                         fitted ("R&B Closed Hat", 6), fitted ("Mid Hihat", 7), fitted ("Rock Hihat", 8), fitted ("Open Hihat", 9) };
    return presets;
}

// Cymbal presets: the five Alesis HR-16 cymbals, fitted (CymbalShapes.h). `engine` here is the Character.
inline const std::vector<InstrumentPreset>& cymbalPresets()
{
    using S = CymbalParamID;
    auto v = [] (S id, float value) { return PresetValue { (int) id, value }; };
    auto fitted = [&] (const char* name, int character) { return InstrumentPreset { name, { v (S::Color, 0.0f), v (S::Attack, 1.0f), v (S::Decay, 1.0f), v (S::Drive, 0.0f) }, character }; };
    static const std::vector<InstrumentPreset> presets { fitted ("Ride Cymbal", 0), fitted ("Ride1", 1), fitted ("Ride2", 2), fitted ("Crash", 3), fitted ("Crash Cymbal", 4) };
    return presets;
}

template <typename Set = DirectSet>
inline void applyPreset (CymbalSynth& cymbal, const InstrumentPreset& preset, Set set = {})
{
    for (const auto& pv : preset.values)
        if (auto* param = cymbal.getParam ((CymbalParamID) pv.paramId))
            set (*param, pv.value);
    if (preset.engine >= 0)
        set (cymbal.character, preset.engine);
}

template <typename Set = DirectSet>
inline void applyPreset (HatSynth& hat, const InstrumentPreset& preset, Set set = {})
{
    for (const auto& pv : preset.values)
        if (auto* param = hat.getParam ((HatParamID) pv.paramId))
            set (*param, pv.value);
    if (preset.engine >= 0)
        set (hat.character, preset.engine);
}

template <typename Set = DirectSet>
inline void applyPreset (BlockSynth& block, const InstrumentPreset& preset, Set set = {})
{
    for (const auto& pv : preset.values)
        if (auto* param = block.getParam ((BlockParamID) pv.paramId))
            set (*param, pv.value);
    if (preset.engine >= 0)
        set (block.character, preset.engine);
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
    set (kick.engine, juce::jmax (0, preset.engine));   // a preset without an engine is a Classic one
}
}
