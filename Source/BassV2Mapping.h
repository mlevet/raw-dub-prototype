#pragma once
#include "BassV2Tables.h"
#include "BassV2TablesAlt.h"
#include <algorithm>
#include <cstdlib>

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

// ---- INVESTIGATION SCAFFOLDING (Fold/Focus mapping study, to be removed once a mapping is chosen) --------------------------------------------------------------
// RAWDUB_BASS_MAPPING = A (the shipped taper, default), B (depth = slider, strictly linear) or C (slider travel proportional to the audible change, 129 knots).
// RAWDUB_BASS_SMOOTH_MS = time constant of the one-pole smoother on the live Bass knobs (0 = none, the shipped behaviour); lanes (DRAW) are never smoothed.
inline int& mappingSet()
{
    static int m = [] { const char* e = std::getenv ("RAWDUB_BASS_MAPPING"); return e == nullptr ? 0 : (e[0] == 'B' || e[0] == 'b') ? 1 : (e[0] == 'C' || e[0] == 'c') ? 2 : 0; }();
    return m;
}
inline float& knobSmoothMs()
{
    static float s = [] { const char* e = std::getenv ("RAWDUB_BASS_SMOOTH_MS"); return e == nullptr ? 0.0f : (float) std::atof (e); }();
    return s;
}
inline float taper129 (const float (&t)[129], float u)
{
    u = std::min (1.0f, std::max (0.0f, u));
    const float pos = u * 128.0f;
    const int i = std::min (127, (int) pos);
    return t[i] + (t[i + 1] - t[i]) * (pos - (float) i);
}
inline float depthMapped (const float (&a)[33], const float (&c)[129], float u)
{
    switch (mappingSet())
    {
        case 1:  return std::min (1.0f, std::max (0.0f, u));
        case 2:  return taper129 (c, u);
        default: return taper (a, u);
    }
}

// Fold: w in [0,1] from the taper; G = pi/2 + (24 - pi/2) w and mix m = min(1, 8 w) as in the offline voice.
inline float foldDepth (float u) { return depthMapped (kFoldTaper, kFoldC, u); }
inline float foldGain (float w)  { return 1.57079633f + (24.0f - 1.57079633f) * w; }
inline float foldMix (float w)   { return std::min (1.0f, 8.0f * w); }

// Focus: VPS parameter v = 0.5 + 5 f, f from the taper (compresses the physical non-monotone regions of the bite, see the findings; they are not removed).
inline float focusDepth (float u) { return depthMapped (kFocusTaper, kFocusC, u); }
inline float focusV (float u)     { return 0.5f + 5.0f * focusDepth (u); }

// slider value whose depth is nearest the wanted one under the active mapping (presets are written as depths, so they stay faithful to the gallery under any mapping)
inline float sliderForDepth (float (*fn) (float), float depth)
{
    float lo = 0.0f, hi = 1.0f;
    for (int i = 0; i < 40; ++i) { const float mid = 0.5f * (lo + hi); if (fn (mid) < depth) lo = mid; else hi = mid; }
    return 0.5f * (lo + hi);
}
inline float foldSlider (float depth)  { return sliderForDepth (foldDepth, depth); }
inline float focusSlider (float depth) { return sliderForDepth (focusDepth, depth); }

// Metal index 0..3 and Instability 0..1 from their tapers.
inline float metalIndex (float u)  { return taper (kMetalTaper, u); }
inline float instability (float u) { return taper (kInstabTaper, u); }
}
