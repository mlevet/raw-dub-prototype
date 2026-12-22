// The common end of the oversampled bass engines D and F: 8x block of 256 samples -> three halfband stages -> 32 base-rate samples -> 4th-order 25 Hz high-pass.
// Engine A keeps its own copy inside bassv2::Voice (it has the Sub Lock between the decimation and the high-pass); no change there.
#pragma once
#include "BassV2Dsp.h"

namespace RawDub::bassv2
{
class Tail8
{
public:
    void prepare (double sampleRate, double protectHz = 16000.0)
    {
        const double fs = sampleRate;
        hb[0].design (8 * fs, protectHz, 100, 0.02, kBlock);
        hb[1].design (4 * fs, protectHz, 100, 0.02, kBlock / 2);
        hb[2].design (2 * fs, protectHz, 100, 0.02, kBlock / 4);
        tauOs = hb[0].c + 2 * hb[1].c + 4 * hb[2].c;
        hp[0].design (true, 25.0, fs, 0.54119610014619698);
        hp[1].design (true, 25.0, fs, 1.3065629648763766);
        reset();
    }
    void reset()
    {
        for (auto& h : hb) h.reset();
        hp[0].z1 = hp[0].z2 = hp[1].z1 = hp[1].z2 = 0;
    }
    double latencySamples() const { return (double) tauOs / kOS; }
    void process (const float* os256, float* out32)
    {
        alignas(16) float a[kBlock / 2], b[kBlock / 4], y[kTick];
        hb[0].process (os256, a, kBlock); hb[1].process (a, b, kBlock / 2); hb[2].process (b, y, kBlock / 4);
        for (int i = 0; i < kTick; ++i)
            out32[i] = (float) hp[1].tick (hp[0].tick ((double) y[i]));
    }

private:
    int tauOs = 0;
    Halfband hb[3];
    Biquad hp[2];
};
}
