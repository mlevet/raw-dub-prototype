#pragma once
#include "BassV2Tables.h"
#include <algorithm>
#include <cmath>

// Bass V2 slider -> internal value maps (D2). Everything here is a fixed, pure function of the NORMALISED 0..1 slider value that is stored in projects and curves.
// Tuning a table later changes the sound of old stored values: treat these as frozen once a project format that stores them ships.
// Tables come from Tools/analysis/e8b_tapers.py (bite-based, tested offline at C2); Weight and Grit are not table-fitted (see comments).
namespace RawDub::bassv2
{
inline float taper (const float (&t)[33], float u)
{
    u = std::min (1.0f, std::max (0.0f, u));
    const float pos = u * 32.0f;
    const int i = std::min (31, (int) pos);
    return t[i] + (t[i + 1] - t[i]) * (pos - (float) i);
}

// Weight: bias b = 1.5 u^2. Reference biases: Salvation 0.02 (u 0.115), Babylon 0.07 (u 0.22), the others 0.22 to 0.90 (u 0.38 to 0.77). A true zero at u = 0.
inline float weightBias (float u) { u = std::min (1.0f, std::max (0.0f, u)); return 1.5f * u * u; }

// Grit: M5 (E2). The slider is g itself.
inline float gritK (float g)
{
    g = std::min (1.0f, std::max (0.0f, g));
    int i = (int) (std::upper_bound (kGritG, kGritG + kGritKnots, g) - kGritG) - 1;
    i = std::min (kGritKnots - 2, std::max (0, i));
    return kGritK[i] + (kGritK[i + 1] - kGritK[i]) * (g - kGritG[i]) / (kGritG[i + 1] - kGritG[i]);
}

// Fold: the slider IS the fold depth w in [0,1] (strictly linear: the experiments' sweeps are linear in w, and one slider step is about 1 dB at 0.01 and 0.2 dB at 0.002 all along the travel);  G = pi/2 + (24 - pi/2) w and mix m = min(1, 8 w) as in the offline voice.
inline float foldDepth (float u) { return std::min (1.0f, std::max (0.0f, u)); }
inline float foldGain (float w)  { return 1.57079633f + (24.0f - 1.57079633f) * w; }
inline float foldMix (float w)   { return std::min (1.0f, 8.0f * w); }

// Focus: the slider IS the VPS depth f in [0,1], VPS parameter v = 0.5 + 5 f (linear, like Fold; the E3 non-monotone bite regions are part of the instrument).
inline float focusDepth (float u) { return std::min (1.0f, std::max (0.0f, u)); }
inline float focusV (float u)     { return 0.5f + 5.0f * focusDepth (u); }

// The live Bass knobs (a hand on a slider) reach the voice through a one-pole smoother, 5 ms: it takes the staircase out of a drag. Lanes that follow a curve, a section override or
// a programmed accent are never smoothed (their edges are the music).
inline constexpr float kKnobSmoothMs = 5.0f;

// Tone (Bass V3): the stored value u in [0,1] is continuous and normalised. Physical value: log taper 80 Hz .. 12.8 kHz over [0, kToneOpen]; u >= kToneOpen is Open
// (the filter is out of the path, bit-exact with a voice without Tone). The UI shows Hz through the same pair of functions (Docs: RAWDUB_PARAMETER_CONTROL_CONVENTION.md).
inline constexpr float kToneOpen = 0.98f, kToneLoHz = 80.0f, kToneHiHz = 12800.0f;
inline double toneHz (double u) { return (double) kToneLoHz * std::pow ((double) kToneHiHz / (double) kToneLoHz, std::min (1.0, std::max (0.0, u) / (double) kToneOpen)); }
inline double toneU (double hz)  { return (double) kToneOpen * std::log (std::max (1.0e-3, hz) / (double) kToneLoHz) / std::log ((double) kToneHiHz / (double) kToneLoHz); }
inline bool toneIsOpen (float u) { return u >= kToneOpen; }

// Engines (Bass V3): the stored Engine value is rounded to an index; an index past the engines that exist plays engine 0 (A).
inline constexpr int kEngineA = 0, kEngineD = 1, kEngineF = 2, kEngineC = 3, kEngineE = 4;
inline constexpr int kEngineCount = 5;
inline int engineIndex (float v) { const int i = (int) std::lround (v); return i >= 0 && i < kEngineCount ? i : 0; }
inline int engineIndexOfSlider (double v) { return (int) std::lround (std::min (4.0, std::max (0.0, v))); }   // the raw slot, for display (names exist for the engines not built yet)

// Engine D (saw / pulse subtractive, lab arch 4): the six continuous rows are re-read as its controls, so lanes, curves and presets work on every engine.
//   Weight -> Cutoff (log 50 Hz..3 kHz)   Grit -> Sweep (filter envelope, 0..3 octaves)   Focus -> Pulse (0 = pure saw .. 1 = pure pulse)
//   Fold -> Resonance (0..0.8)   Metal -> Width (pulse width 0.05..0.5)   Instability -> Width sweep (0..0.3, decays in 100 ms)   Speed (ms) -> Sweep time
// Ranges are those of the lab fits (arch_fit.SPACE); every anchor and refit value sits inside them.
inline double dCutoffHz (double u)   { return 50.0 * std::pow (60.0, std::min (1.0, std::max (0.0, u))); }
inline double dSweepOct (double u)   { return 3.0 * std::min (1.0, std::max (0.0, u)); }
inline double dSawMix (double u)     { return 1.0 - std::min (1.0, std::max (0.0, u)); }
inline double dResonance (double u)  { return 0.8 * std::min (1.0, std::max (0.0, u)); }
inline double dWidth (double u)      { return 0.05 + 0.45 * std::min (1.0, std::max (0.0, u)); }
inline double dWidthSweep (double u) { return 0.3 * std::min (1.0, std::max (0.0, u)); }
inline double dCutoffU (double hz)   { return std::log (std::max (1.0, hz) / 50.0) / std::log (60.0); }   // inverse of dCutoffHz (presets, tests)

// Engine C (triangle / square through the same two-cell filter as D, lab arch 3): Weight -> Cutoff, Grit -> Sweep, Focus -> Square (triangle amount = 1 - u, the lab's mixC = u),
// Fold -> Resonance, Metal -> Key track (0..1.2, free on C because there is no pulse width), Instability does nothing (hidden), Speed -> sweep time.
inline double cKeyTrack (double u) { return 1.2 * std::min (1.0, std::max (0.0, u)); }
inline double cKeyTrackU (double k) { return std::min (1.0, std::max (0.0, k / 1.2)); }

// Engine F (additive, lab arch 6): eight harmonics with a tilt, an even/odd balance, a slower decay of the upper ones, a rolloff that can follow pitch.
//   Weight -> Tilt (0..40 dB per octave of harmonic number)   Grit -> Even (-30..+6 dB on harmonics 2, 4, 6, 8)   Focus -> Hi decay (0..40 dB/s, the more the higher the harmonic)
//   Fold -> Rolloff (100 Hz..3 kHz, log, 4th order on the harmonic ladder)   Metal -> Hi delay (0..200 ms before harmonics 2..8 appear)   Instability -> Rolloff track (0..1)
// Ranges are those of the lab fits (arch_fit.SPACE).
inline double fTiltDb (double u)        { return 40.0 * std::min (1.0, std::max (0.0, u)); }
inline double fEvenDb (double u)        { return -30.0 + 36.0 * std::min (1.0, std::max (0.0, u)); }
inline double fHiDecayDbS (double u)    { return 40.0 * std::min (1.0, std::max (0.0, u)); }
inline double fRolloffHz (double u)     { return 100.0 * std::pow (30.0, std::min (1.0, std::max (0.0, u))); }
inline double fHiDelayMs (double u)     { return 200.0 * std::min (1.0, std::max (0.0, u)); }
inline double fRolloffTrack (double u)  { return std::min (1.0, std::max (0.0, u)); }
inline double fRolloffU (double hz)     { return std::log (std::max (1.0, hz) / 100.0) / std::log (30.0); }
inline double fEvenU (double db)        { return (db + 30.0) / 36.0; }

// Engine E (FM, lab arch 5): Weight -> Index (start of the note, 0..8), Grit -> Sustain (the index it falls to, 0..4), Focus -> Ratio (modulator / carrier, 0.5..4, log: 0.5 = 1.414),
// Fold -> Index decay (10..600 ms, log), Metal -> Key track (0..1.2: how much higher notes lose index). Instability and Speed do nothing (hidden). Ranges are those of the lab fits.
inline double eIndex (double u)        { return 8.0 * std::min (1.0, std::max (0.0, u)); }
inline double eSustain (double u)      { return 4.0 * std::min (1.0, std::max (0.0, u)); }
inline double eRatio (double u)        { return 0.5 * std::pow (8.0, std::min (1.0, std::max (0.0, u))); }
inline double eDecayMs (double u)      { return 10.0 * std::pow (60.0, std::min (1.0, std::max (0.0, u))); }
inline double eKeyTrack (double u)     { return 1.2 * std::min (1.0, std::max (0.0, u)); }
inline double eRatioU (double r)       { return std::log (std::max (0.01, r) / 0.5) / std::log (8.0); }
inline double eDecayU (double ms)      { return std::log (std::max (1.0, ms) / 10.0) / std::log (60.0); }

// Metal index 0..3 and Instability 0..1 from their tapers.
inline float metalIndex (float u)  { return taper (kMetalTaper, u); }
inline float instability (float u) { return taper (kInstabTaper, u); }
}
