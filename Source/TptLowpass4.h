#pragma once
#include <algorithm>
#include <cmath>

namespace RawDub
{
// 4th-order Butterworth low-pass: two TPT (Zavalishin) state-variable sections in series. Generic (no knowledge of any voice).
// The coefficient may change on every control tick without a transient (a DF2T biquad pair spikes on large steps; Tools/analysis/arch_tone_design.py).
struct TptLowpass4
{
    void reset() { s1[0] = s1[1] = s2[0] = s2[1] = 0.0; }
    void set (double fc, double sampleRate)
    {
        g = std::tan (3.141592653589793 * std::min (fc, 0.45 * sampleRate) / sampleRate);
        for (int i = 0; i < 2; ++i)
            a1[i] = 1.0 / (1.0 + g * (g + kk[i]));
    }
    double tick (double x)
    {
        double v = x;
        for (int i = 0; i < 2; ++i)
        {
            const double v3 = v - s2[i], v1 = a1[i] * (s1[i] + g * v3), v2 = s2[i] + g * v1;
            s1[i] = 2.0 * v1 - s1[i];
            s2[i] = 2.0 * v2 - s2[i];
            v = v2;
        }
        return v;
    }

private:
    static constexpr double kk[2] = { 1.8477590650225735, 0.7653668647301796 };   // 1/Q of the two sections (Q 0.5412 and 1.3066)
    double s1[2] = { 0, 0 }, s2[2] = { 0, 0 }, g = 0, a1[2] = { 0, 0 };
};
}
