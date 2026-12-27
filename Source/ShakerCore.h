#pragma once
#include <algorithm>
#include <cmath>
#include <cstdint>

namespace RawDub
{
// A shaker as the 1980s drum machines played it: a bright noise whose level swells, peaks and dies away. Independent of any voice, like SweepCore,
// ClapCore and BlockCore: ShakerSynth maps the musical controls onto a ShakerSpec.
//
// Derived, not from the DSP Integration Sheet (which has no shaker recipe; the closest entry is the random-event model PROC-PHISEM-001, whose grains this
// does not reproduce). Fitted to the Alesis HR-16 "Shaker" (see docs/architecture/DRUM_SHAKER_ENGINE.md):
//   y(t) = env(u(t)) * Filter(white)
// Filter = a 4th-order high-pass at 600 Hz, a 2nd-order low-pass at 19 kHz and fifteen peaking filters (Q 1.5, 800 Hz-17.5 kHz, 1/3 octave apart) whose
// gains were solved by least squares on the smoothed spectrum of the sample (with a smoothness penalty against a comb of neighbouring +/-17 dB gains),
// scaled to unit power. The tambourines add up to 32 damped sinusoids (the jingles' rings: frequency, amplitude and decay time each measured on the
// sample from the narrow components that persist in its spectrogram), with the noise's envelope taken from what the rings do not explain. env is the sample's envelope, read every 5 ms and interpolated linearly in amplitude. u(t) stretches time: the rise (before the
// peak) by `attack`, the fall (after it) by `decay`.
constexpr int shakerBankSize = 15;
constexpr int shakerMaxPoints = 192;
constexpr int shakerMaxModes = 32;

struct ShakerShape
{
    double gainsDb[shakerBankSize];
    int numPoints;
    double stepS;                       // time between two envelope points
    double env[shakerMaxPoints];        // linear amplitude, peak = 1
    double outGain;                     // brings the level to that of the sample at the default settings
    std::uint64_t seed;
    // Tambourines only: the jingles' rings, damped sinusoids added to the noise (none for the shakers, maracas and cabasas). Amplitudes are in the unit
    // of the sample they were measured on; `noiseLevel` is the noise's amplitude in that same unit (the envelope peaks at 1).
    int numModes = 0;
    double modeHz[shakerMaxModes] = {}, modeAmp[shakerMaxModes] = {}, modeTauS[shakerMaxModes] = {};
    double noiseLevel = 1.0;
};

struct ShakerSpec
{
    const ShakerShape* shape = nullptr;
    double colorOctaves = 0.0;          // shifts the peaking filters, -1..+1 octave
    double attackScale = 1.0, decayScale = 1.0;
};

class ShakerCore
{
public:
    void prepare (double sampleRate) { sr = sampleRate; silence(); }
    void silence() { active = false; }
    bool isRinging() const { return active; }

    void strike (const ShakerSpec& s)
    {
        static constexpr double fc[shakerBankSize] = { 800, 1000, 1260, 1600, 2000, 2500, 3150, 4000, 5000, 6300, 8000, 10000, 12500, 15000, 17500 };
        const auto& shape = *s.shape;
        const double shift = std::pow (2.0, s.colorOctaves);
        int n = 0;
        f[n++] = highpass (600.0, 0.5412);
        f[n++] = highpass (600.0, 1.3066);
        f[n++] = lowpass (std::min (19000.0, 0.45 * sr), 0.70711);
        for (int k = 0; k < shakerBankSize; ++k)
            f[n++] = peaking (std::min (0.45 * sr, fc[k] * shift), shape.gainsDb[k], 1.5);
        // unit power for white noise of unit variance: the mean of |H|^2 over the whole band (linear frequency)
        double sum = 0.0;
        constexpr int points = 1024;
        for (int p = 0; p < points; ++p)
        {
            const double hz = (p + 0.5) * 0.5 * sr / points;
            double m2 = 1.0;
            for (int i = 0; i < filterSize; ++i)
                m2 *= magnitudeSquared (f[i], hz);
            sum += m2;
        }
        unit = 1.0 / std::sqrt (sum / points);
        for (auto& b : f) b.z1 = b.z2 = 0.0;
        rng = shape.seed * 0x9E3779B97F4A7C15ull + 1ull;
        numPoints = std::max (2, std::min (shakerMaxPoints, shape.numPoints));
        step = shape.stepS;
        for (int i = 0; i < numPoints; ++i)
            env[i] = shape.env[i];
        peakIndex = 0;
        for (int i = 1; i < numPoints; ++i)
            if (env[i] > env[peakIndex])
                peakIndex = i;
        peakTime = peakIndex * step;
        attack = std::max (0.05, s.attackScale);
        decay = std::max (0.05, s.decayScale);
        outGain = shape.outGain;
        noiseLevel = shape.noiseLevel;
        noiseEnd = peakTime * attack + ((numPoints - 1) * step - peakTime) * decay;
        endTime = noiseEnd;
        numModes = std::min (shakerMaxModes, shape.numModes);
        int m = 0;
        for (int k = 0; k < numModes; ++k)
        {
            const double hz = shape.modeHz[k] * shift;
            if (hz >= 0.45 * sr)
                continue;
            const double tau = shape.modeTauS[k] * decay, w = 2.0 * pi * hz / sr, r = std::exp (-1.0 / (sr * tau));
            const double phase = 2.0 * pi * (double) ((rng = rng * 6364136223846793005ull + 1442695040888963407ull) >> 11) * (1.0 / 9007199254740992.0);
            mz[m] = shape.modeAmp[k] * std::sin (phase); mw[m] = shape.modeAmp[k] * std::cos (phase);   // z = amp e^{i phase}: its imaginary part is the sine
            mr[m] = r * std::cos (w); mi[m] = r * std::sin (w);
            endTime = std::max (endTime, 9.2 * tau);                                                    // until the ring is 80 dB down
            ++m;
        }
        numModes = m;
        index = 0;
        active = true;
    }

    double process()
    {
        if (! active)
            return 0.0;
        const double t = (double) index / sr;
        if (t >= endTime)
        {
            active = false;
            return 0.0;
        }
        // time warp: the rise is stretched by `attack`, the fall by `decay`
        const double u = t < peakTime * attack ? t / attack : peakTime + (t - peakTime * attack) / decay;
        const double pos = u / step;
        const int i0 = std::min (numPoints - 2, (int) pos);
        const double frac = std::min (1.0, pos - i0);
        const double a = t < noiseEnd ? env[i0] + (env[i0 + 1] - env[i0]) * frac : 0.0;
        double x = noise();
        for (auto& b : f)
            x = b.run (x);
        double y = x * unit * a * noiseLevel;
        for (int k = 0; k < numModes; ++k)
        {
            y += mz[k];                                               // the sine part of the rotating phasor
            const double re = mw[k] * mr[k] - mz[k] * mi[k], im = mw[k] * mi[k] + mz[k] * mr[k];
            mw[k] = re; mz[k] = im;
        }
        ++index;
        return y * outGain;
    }

private:
    static constexpr double pi = 3.14159265358979323846;
    static constexpr int filterSize = 3 + shakerBankSize;
    struct Biquad
    {
        double b0 = 1, b1 = 0, b2 = 0, a1 = 0, a2 = 0, z1 = 0, z2 = 0;
        double run (double x) { const double y = b0 * x + z1; z1 = b1 * x - a1 * y + z2; z2 = b2 * x - a2 * y; return y; }
    };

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
    Biquad peaking (double hz, double gainDb, double q) const
    {
        const double A = std::pow (10.0, gainDb / 40.0), w = 2.0 * pi * hz / sr, c = std::cos (w), al = std::sin (w) / (2.0 * q);
        return design (1 + al * A, -2 * c, 1 - al * A, 1 + al / A, -2 * c, 1 - al / A);
    }
    double magnitudeSquared (const Biquad& b, double hz) const
    {
        const double w = 2.0 * pi * hz / sr, c1 = std::cos (w), s1 = std::sin (w), c2 = std::cos (2 * w), s2 = std::sin (2 * w);
        const double nr = b.b0 + b.b1 * c1 + b.b2 * c2, ni = -(b.b1 * s1 + b.b2 * s2);
        const double dr = 1.0 + b.a1 * c1 + b.a2 * c2, di = -(b.a1 * s1 + b.a2 * s2);
        return (nr * nr + ni * ni) / (dr * dr + di * di);
    }
    // unit-variance white noise (uniform), xorshift64*
    double noise()
    {
        rng ^= rng >> 12; rng ^= rng << 25; rng ^= rng >> 27;
        const double u = (double) ((rng * 0x2545F4914F6CDD1Dull) >> 11) * (1.0 / 9007199254740992.0);
        return (u * 2.0 - 1.0) * 1.7320508075688772;
    }

    double sr = 44100.0;
    Biquad f[filterSize];
    double unit = 1.0, env[shakerMaxPoints] = {}, step = 0.005, peakTime = 0.08, attack = 1.0, decay = 1.0, endTime = 0.2, noiseEnd = 0.2, outGain = 1.0, noiseLevel = 1.0;
    double mz[shakerMaxModes] = {}, mw[shakerMaxModes] = {}, mr[shakerMaxModes] = {}, mi[shakerMaxModes] = {};   // each ring: a damped phasor (mw + i mz) rotated by (mr + i mi) every sample
    int numPoints = 2, numModes = 0, peakIndex = 0, index = 0;
    std::uint64_t rng = 1;
    bool active = false;
};
}
