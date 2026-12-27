#pragma once
#include <algorithm>
#include <cmath>
#include <cstdint>

namespace RawDub
{
// A wood or plastic block (and the rims, and the cowbells) as the 1980s drum machines played it: a few damped sinusoids (the resonances of the block), a very short wide-band click
// (the stick) and a short two-slope noise (the air and the body around the hit). Independent of any voice, like SweepCore and ClapCore: BlockSynth maps
// the musical controls onto a BlockSpec.
//
// Derived, not from the DSP Integration Sheet (which has no block recipe; the closest entry is the modal resonator family). The model and its constants
// were fitted to four Alesis HR-16 blocks (Loblock, Hiblock, Jam Block, Synth Block; see docs/architecture/DRUM_BLOCK_ENGINE.md), the partial
// frequencies from the measured spectrum of each sample, the decays, the click and the noise by a least-squares fit on a 33-band time-frequency map
// (150 Hz-18 kHz), then adjusted by ear in six listening rounds:
//   y(t) = sum_k a_k exp(-t/tau_k) sin(2 pi f_k t + phi_k)
//        + click * exp(-t/clickTau) * BP(white; clickHp, clickLp)
//        + noise * [(1-w2) exp(-t/n1) + w2 exp(-t/(n1 r2))] * BP(white; noiseHp, noiseLp)
// BP is a 4th-order band-pass (a high-pass and a low-pass, 2nd order each).
constexpr int blockMaxModes = 8;   // a cowbell rings with eight partials; the blocks and rims use two to four

struct BlockShape
{
    int numModes;
    double hz[blockMaxModes], amp[blockMaxModes], tauS[blockMaxModes], phase[blockMaxModes];
    double clickAmp, clickTauS, clickHp, clickLp;
    double noiseAmp, noiseTauS, noiseW2, noiseR2, noiseHp, noiseLp;
    double outGain;           // brings the level to that of the sample at the default settings
    std::uint64_t seed;
    double gateS = 0.0;       // > 0: the sound is cut at this time (4 ms fade), like the sample that ends there; 0 = rings out on its own
};

struct BlockSpec
{
    const BlockShape* shape = nullptr;
    double pitchSemitones = 0.0, decayScale = 1.0, clickScale = 1.0, noiseScale = 1.0;
};

class BlockCore
{
public:
    void prepare (double sampleRate) { sr = sampleRate; silence(); }
    void silence() { active = false; }
    bool isRinging() const { return active; }

    void strike (const BlockSpec& s)
    {
        const auto& sh = *s.shape;
        const double ratio = std::pow (2.0, s.pitchSemitones / 12.0), decay = std::max (0.05, s.decayScale);
        numModes = 0;
        for (int k = 0; k < sh.numModes && k < blockMaxModes; ++k)
        {
            const double hz = sh.hz[k] * ratio;
            if (hz >= 0.45 * sr)
                continue;
            const double w = 2.0 * pi * hz / sr;
            m[numModes].cw = std::cos (w);
            m[numModes].sw = std::sin (w);
            m[numModes].s = std::sin (sh.phase[k]);
            m[numModes].c = std::cos (sh.phase[k]);
            m[numModes].env = sh.amp[k];
            m[numModes].decay = std::exp (-1.0 / (sh.tauS[k] * decay * sr));
            ++numModes;
        }
        const double hiLimit = 0.45 * sr;
        clickF[0] = highpass (sh.clickHp, 0.70711);
        clickF[1] = lowpass (std::min (hiLimit, sh.clickLp), 0.70711);
        noiseF[0] = highpass (sh.noiseHp, 0.70711);
        noiseF[1] = lowpass (std::min (hiLimit, sh.noiseLp), 0.70711);
        clickEnv = sh.clickAmp * s.clickScale;
        clickDecay = std::exp (-1.0 / (sh.clickTauS * sr));
        noiseEnv1 = sh.noiseAmp * s.noiseScale * (1.0 - sh.noiseW2);
        noiseEnv2 = sh.noiseAmp * s.noiseScale * sh.noiseW2;
        noiseDecay1 = std::exp (-1.0 / (sh.noiseTauS * decay * sr));
        noiseDecay2 = std::exp (-1.0 / (sh.noiseTauS * sh.noiseR2 * decay * sr));
        outGain = sh.outGain;
        gateSamples = sh.gateS > 0.0 ? sh.gateS * sr : 0.0;
        fadeSamples = std::max (1.0, 0.004 * sr);
        index = 0;
        rng[0] = sh.seed * 0x9E3779B97F4A7C15ull + 1ull;
        rng[1] = sh.seed * 0x9E3779B97F4A7C15ull + 0xD1B54A32D192ED03ull;
        active = true;
    }

    double process()
    {
        if (! active)
            return 0.0;
        if (gateSamples > 0.0 && (double) index >= gateSamples)
        {
            active = false;
            return 0.0;
        }
        double y = 0.0, peak = 0.0;
        for (int k = 0; k < numModes; ++k)
        {
            auto& mode = m[k];
            y += mode.env * mode.s;
            const double s = mode.s * mode.cw + mode.c * mode.sw;
            mode.c = mode.c * mode.cw - mode.s * mode.sw;
            mode.s = s;
            mode.env *= mode.decay;
            peak = std::max (peak, mode.env);
        }
        const double click = clickF[1].run (clickF[0].run (noise (0)));
        const double body = noiseF[1].run (noiseF[0].run (noise (1)));
        y += clickEnv * click + (noiseEnv1 + noiseEnv2) * body;
        clickEnv *= clickDecay;
        noiseEnv1 *= noiseDecay1;
        noiseEnv2 *= noiseDecay2;
        peak = std::max ({ peak, clickEnv, noiseEnv1 + noiseEnv2 });
        if (peak < 1.0e-5)
            active = false;
        double gate = 1.0;
        if (gateSamples > 0.0)
            gate = std::min (1.0, (gateSamples - (double) index) / fadeSamples);
        ++index;
        return y * outGain * gate;
    }

private:
    static constexpr double pi = 3.14159265358979323846;
    struct Biquad
    {
        double b0 = 1, b1 = 0, b2 = 0, a1 = 0, a2 = 0, z1 = 0, z2 = 0;
        double run (double x) { const double y = b0 * x + z1; z1 = b1 * x - a1 * y + z2; z2 = b2 * x - a2 * y; return y; }
    };
    struct Mode { double s = 0, c = 1, cw = 1, sw = 0, env = 0, decay = 0.99; };

    Biquad design (double b0, double b1, double b2, double a0, double a1, double a2) const
    {
        Biquad b;
        b.b0 = b0 / a0; b.b1 = b1 / a0; b.b2 = b2 / a0; b.a1 = a1 / a0; b.a2 = a2 / a0;
        return b;
    }
    Biquad highpass (double hz, double q) const
    {
        const double w = 2.0 * pi * hz / sr, c = std::cos (w), al = std::sin (w) / (2.0 * q);
        return design ((1 + c) / 2, -(1 + c), (1 + c) / 2, 1 + al, -2 * c, 1 - al);
    }
    Biquad lowpass (double hz, double q) const
    {
        const double w = 2.0 * pi * hz / sr, c = std::cos (w), al = std::sin (w) / (2.0 * q);
        return design ((1 - c) / 2, 1 - c, (1 - c) / 2, 1 + al, -2 * c, 1 - al);
    }
    // unit-variance white noise (uniform), one xorshift64* stream for the click and one for the body
    double noise (int stream)
    {
        auto& x = rng[stream];
        x ^= x >> 12; x ^= x << 25; x ^= x >> 27;
        const double u = (double) ((x * 0x2545F4914F6CDD1Dull) >> 11) * (1.0 / 9007199254740992.0);
        return (u * 2.0 - 1.0) * 1.7320508075688772;
    }

    double sr = 44100.0;
    Mode m[blockMaxModes];
    int numModes = 0;
    Biquad clickF[2], noiseF[2];
    double clickEnv = 0, clickDecay = 0.99, noiseEnv1 = 0, noiseEnv2 = 0, noiseDecay1 = 0.99, noiseDecay2 = 0.99, outGain = 1.0;
    std::uint64_t rng[2] = { 1, 2 };
    double gateSamples = 0.0, fadeSamples = 176.0;
    int index = 0;
    bool active = false;
};
}
