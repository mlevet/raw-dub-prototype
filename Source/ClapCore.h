#pragma once
#include <algorithm>
#include <cmath>
#include <cstdint>

namespace RawDub
{
// A hand clap as it is heard on the drum machines of the 1980s: a short train of noise bursts (the hands), a noise body that follows, then a tail
// that either rings out or is cut by a gate. Independent of any voice, like SweepCore: ClapSynth maps the musical controls onto a ClapSpec.
//
// Derived, not from the DSP Integration Sheet (which has no hand-clap recipe; the closest entries are the impact model SYN-IMPACT-BARK-001 and the
// random-event model PROC-PHISEM-001). The model and its constants were fitted to two Alesis HR-16 claps (see docs/architecture/DRUM_CLAP_ENGINE.md):
//   output(t) = gate(t) * [ e0(t) * Snap(white) + sqrt(sum_{i>=1} e_i(t)^2) * Body(white) + tail(t) * Tail(white) ]
//   e_i(t) = a_i exp(-(t - i*spacing)/bodyTau) for t >= i*spacing          (one burst per hand)
//   tail(t) = level * exp(-(t - tailStart)/tailTau) for t >= tailStart
//   gate(t) = clamp((gateTime - t)/4 ms, 0, 1)                             (a hard cut with a 4 ms fade)
// Snap, Body and Tail are three spectral stages (a high-pass, a low-pass and thirteen peaking filters whose gains were solved by least squares on the
// smoothed spectrum of the matching part of the sample), each scaled to unit power in 0.8-9 kHz so that the envelopes alone set the levels.
// The bursts after the first share one noise stream: independent noises add in power, hence the square root of the summed squares.
constexpr int clapBankSize = 13;
constexpr int clapMaxHands = 6;
constexpr int clapNumStages = 3;   // snap, body, tail

// The data that makes one clap a clap: its three spectra, its burst pattern, where its tail starts and the noise it is made from.
struct ClapShape
{
    double gainsDb[clapNumStages][clapBankSize];
    double burstAmp[clapMaxHands];
    double tailStartInSpacings;   // the tail starts this many burst spacings after the first hand
    double outGain;               // brings the level to that of the sample at the default settings
    std::uint64_t seed;
};

struct ClapSpec
{
    const ClapShape* shape = nullptr;
    int hands = 6;
    double spacingS = 0.0105, bodyTauS = 0.0036, tailLevel = 0.28, tailTauS = 0.051, gateS = 0.196;
    double colorOctaves = 0.0;    // shifts the peaking filters of all three stages, -1..+1 octave
};

class ClapCore
{
public:
    void prepare (double sampleRate) { sr = sampleRate; silence(); }
    void silence() { active = false; }
    bool isRinging() const { return active; }

    void strike (const ClapSpec& s)
    {
        static constexpr double fc[clapBankSize] = { 140, 200, 280, 400, 560, 800, 1130, 1600, 2260, 3200, 4500, 6400, 9000 };
        const auto& shape = *s.shape;
        hands = std::max (1, std::min (clapMaxHands, s.hands));
        const double shift = std::pow (2.0, s.colorOctaves);
        for (int st = 0; st < clapNumStages; ++st)
        {
            Stage& stage = stages[st];
            int n = 0;
            stage.f[n++] = highpass (90.0, 0.5412);
            stage.f[n++] = highpass (90.0, 1.3066);
            stage.f[n++] = lowpass (std::min (14000.0, 0.45 * sr), 0.70711);
            for (int k = 0; k < clapBankSize; ++k)
                stage.f[n++] = peaking (std::min (0.45 * sr, fc[k] * shift), shape.gainsDb[st][k], 1.5);
            // unit power in 0.8-9 kHz
            double sum = 0.0;
            constexpr int points = 48;
            for (int p = 0; p < points; ++p)
            {
                const double hz = 800.0 * std::pow (9000.0 / 800.0, (double) p / (points - 1));
                double m2 = 1.0;
                for (int i = 0; i < stageSize; ++i)
                    m2 *= magnitudeSquared (stage.f[i], hz);
                sum += m2;
            }
            stage.unit = 1.0 / std::sqrt (sum / points);
            for (auto& b : stage.f) b.z1 = b.z2 = 0.0;
            rng[st] = shape.seed * 0x9E3779B97F4A7C15ull + (std::uint64_t) st * 0xD1B54A32D192ED03ull + 1ull;
        }
        spacing = std::max (1, (int) std::lround (s.spacingS * sr));
        for (int i = 0; i < clapMaxHands; ++i)
        {
            amp[i] = i < hands ? shape.burstAmp[i] : 0.0;
            env[i] = 0.0;
        }
        decayBurst = std::exp (-1.0 / (std::max (1.0e-4, s.bodyTauS) * sr));
        tailStart = (int) std::lround (shape.tailStartInSpacings * s.spacingS * sr);
        tailLevel = s.tailLevel;
        decayTail = std::exp (-1.0 / (std::max (1.0e-3, s.tailTauS) * sr));
        tailEnv = 0.0;
        gateSamples = std::max (1.0, s.gateS * sr);
        fadeSamples = std::max (1.0, 0.004 * sr);
        outGain = shape.outGain;
        index = 0;
        nextHand = 0;
        active = true;
    }

    double process()
    {
        if (! active)
            return 0.0;
        while (nextHand < hands && index >= nextHand * spacing)
            env[nextHand] = amp[nextHand], ++nextHand;
        if (index == tailStart)
            tailEnv = tailLevel;
        if ((double) index >= gateSamples)
        {
            active = false;
            return 0.0;
        }
        double bodyPower = 0.0;
        for (int i = 1; i < hands; ++i)
            bodyPower += env[i] * env[i];
        const double snap = stages[0].run (noise (0)), body = stages[1].run (noise (1)), tail = stages[2].run (noise (2));
        const double gate = std::min (1.0, ((double) gateSamples - (double) index) / fadeSamples);
        const double y = gate * (env[0] * snap + std::sqrt (bodyPower) * body + tailEnv * tail) * outGain;
        for (int i = 0; i < hands; ++i)
            env[i] *= decayBurst;
        if (index >= tailStart)
            tailEnv *= decayTail;
        ++index;
        if (nextHand >= hands && index > tailStart && bodyPowerLow() && tailEnv < 1.0e-5)
            active = false;
        return y;
    }

private:
    struct Biquad
    {
        double b0 = 1, b1 = 0, b2 = 0, a1 = 0, a2 = 0, z1 = 0, z2 = 0;
        double run (double x) { const double y = b0 * x + z1; z1 = b1 * x - a1 * y + z2; z2 = b2 * x - a2 * y; return y; }
    };
    static constexpr int stageSize = 3 + clapBankSize;
    struct Stage
    {
        Biquad f[stageSize];
        double unit = 1.0;
        double run (double x) { for (auto& b : f) x = b.run (x); return x * unit; }
    };

    Biquad design (double b0, double b1, double b2, double a0, double a1, double a2) const
    {
        Biquad b;
        b.b0 = b0 / a0; b.b1 = b1 / a0; b.b2 = b2 / a0; b.a1 = a1 / a0; b.a2 = a2 / a0;
        return b;
    }
    Biquad highpass (double hz, double q) const
    {
        const double w = 2.0 * 3.14159265358979323846 * hz / sr, c = std::cos (w), al = std::sin (w) / (2.0 * q);
        return design ((1 + c) / 2, -(1 + c), (1 + c) / 2, 1 + al, -2 * c, 1 - al);
    }
    Biquad lowpass (double hz, double q) const
    {
        const double w = 2.0 * 3.14159265358979323846 * hz / sr, c = std::cos (w), al = std::sin (w) / (2.0 * q);
        return design ((1 - c) / 2, 1 - c, (1 - c) / 2, 1 + al, -2 * c, 1 - al);
    }
    Biquad peaking (double hz, double gainDb, double q) const
    {
        const double A = std::pow (10.0, gainDb / 40.0), w = 2.0 * 3.14159265358979323846 * hz / sr, c = std::cos (w), al = std::sin (w) / (2.0 * q);
        return design (1 + al * A, -2 * c, 1 - al * A, 1 + al / A, -2 * c, 1 - al / A);
    }
    double magnitudeSquared (const Biquad& b, double hz) const
    {
        const double w = 2.0 * 3.14159265358979323846 * hz / sr, c1 = std::cos (w), s1 = std::sin (w), c2 = std::cos (2 * w), s2 = std::sin (2 * w);
        const double nr = b.b0 + b.b1 * c1 + b.b2 * c2, ni = -(b.b1 * s1 + b.b2 * s2);
        const double dr = 1.0 + b.a1 * c1 + b.a2 * c2, di = -(b.a1 * s1 + b.a2 * s2);
        return (nr * nr + ni * ni) / (dr * dr + di * di);
    }
    // unit-variance white noise (uniform), one xorshift64* stream per stage
    double noise (int stream)
    {
        auto& x = rng[stream];
        x ^= x >> 12; x ^= x << 25; x ^= x >> 27;
        const double u = (double) ((x * 0x2545F4914F6CDD1Dull) >> 11) * (1.0 / 9007199254740992.0);   // [0,1)
        return (u * 2.0 - 1.0) * 1.7320508075688772;
    }
    bool bodyPowerLow() const
    {
        for (int i = 0; i < hands; ++i)
            if (env[i] > 1.0e-5)
                return false;
        return true;
    }

    double sr = 44100.0;
    Stage stages[clapNumStages];
    std::uint64_t rng[clapNumStages] = { 1, 2, 3 };
    int hands = 6, spacing = 463, tailStart = 970, index = 0, nextHand = 0;
    double amp[clapMaxHands] = {}, env[clapMaxHands] = {};
    double decayBurst = 0.97, decayTail = 0.999, tailEnv = 0.0, tailLevel = 0.3, gateSamples = 8000.0, fadeSamples = 176.0, outGain = 1.0;
    bool active = false;
};
}
