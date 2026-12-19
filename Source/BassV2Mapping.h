#pragma once
#include "BassV2Tables.h"
#include <algorithm>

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

// Metal index 0..3 and Instability 0..1 from their tapers.
inline float metalIndex (float u)  { return taper (kMetalTaper, u); }
inline float instability (float u) { return taper (kInstabTaper, u); }
}
