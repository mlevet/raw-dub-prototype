#pragma once
#include <algorithm>
#include <cmath>
#include <cstdint>

namespace RawDub
{
// A cymbal as the Alesis HR-16 sampled it, rebuilt from measurements. Independent of any voice, like HatCore: CymbalSynth maps the musical controls onto a CymbalSpec.
//
// Derived, not from the DSP Integration Sheet (no cymbal recipe in it). Fitted to the five HR-16 cymbals (docs/architecture/DRUM_CYMBAL_ENGINE.md). A hit is two parts:
//   bands   45 independent white-noise sources, each through a 4th-order band-pass (two RBJ biquads, 1/6-octave spacing from 150 Hz), each with its own gain
//           curve over time (one value every 4 ms, linear interpolation): the time-varying spectrum of the sample without its tonal peaks;
//   rings   damped sinusoids (frequency, amplitude, decay time, an extra decay rate after 0.3 s that darkens the tail, phase): the tonal peaks of the sample, rising over 3 ms.
constexpr int cymBands = 45;
constexpr double cymBandF0 = 150.0;
constexpr double cymBandOctaves = 0.1618;     // spacing of the band centres
constexpr double cymBandWidthOctaves = 0.35;  // -3 dB width of each of the two cascaded band-pass sections
constexpr int cymMaxRings = 160;

struct CymbalRing
{
    float hz, amp, tau, rate2, phase;
};

struct CymbalShape
{
    int numFrames;
    const float* gains;               // [frame][band]: amplitude gain of a unit-variance noise in the band
    int numRings;
    const CymbalRing* rings;
    float frameDt;                    // seconds between two frames
    float peakTime;                   // seconds: where Attack / Decay split the hit
    float duration;                   // seconds
    float endFade;                    // seconds: the cosine fade that closes the hit
    double outGain;                   // set by the calibration pass
    std::uint64_t seed;
};

struct CymbalSpec
{
    const CymbalShape* shape = nullptr;
    double colorOctaves = 0.0;        // moves the rings and the noise spectrum, -1..+1 octave
    double attackScale = 1.0, decayScale = 1.0;
};

class CymbalCore
{
public:
    void prepare (double sampleRate) { sr = sampleRate; designed = false; silence(); }
    void silence() { active = false; }
    bool isRinging() const { return active; }

    void strike (const CymbalSpec& s)
    {
        shape = s.shape;
        const auto& sh = *shape;
        const double shift = std::pow (2.0, s.colorOctaves);
        shiftBands = s.colorOctaves / cymBandOctaves;
        attack = std::max (0.05, s.attackScale);
        decay = std::max (0.05, s.decayScale);
        if (! designed)
        {
            for (int b = 0; b < cymBands; ++b)
            {
                const double fc = std::min (cymBandF0 * std::pow (2.0, b * cymBandOctaves), 0.47 * sr);
                const double w0 = 2.0 * pi * fc / sr, al = std::sin (w0) / (2.0 * (1.0 / (2.0 * std::sinh (std::log (2.0) / 2.0 * cymBandWidthOctaves))));
                const double a0 = 1.0 + al;
                bpB0[b] = al / a0; bpA1[b] = -2.0 * std::cos (w0) / a0; bpA2[b] = (1.0 - al) / a0;
            }
            designed = true;
        }
        for (int b = 0; b < cymBands; ++b)
        {
            z[b][0] = z[b][1] = z[b][2] = z[b][3] = 0.0;
            rng[b] = (sh.seed + 1ull + (std::uint64_t) b * 7919ull) * 0x9E3779B97F4A7C15ull + 1ull;
            gain[b] = 0.0;
        }
        peakT = sh.peakTime;
        tEnd = peakT * attack + (sh.duration - peakT) * decay;
        nRings = std::min (cymMaxRings, sh.numRings);
        const double nyq = 0.47 * sr;
        int n = 0;
        for (int k = 0; k < nRings; ++k)
        {
            const auto& r = sh.rings[k];
            const double hz = r.hz * shift;
            if (hz >= nyq) continue;
            const double w = 2.0 * pi * hz / sr;
            rc[n] = std::cos (w); rs[n] = std::sin (w);
            rx[n] = std::cos (r.phase); ry[n] = std::sin (r.phase);
            ra[n] = r.amp;
            const double inv = 1.0 / std::max (1.0e-4, (double) r.tau);
            dAtt[n] = std::exp (-1.0 / (sr * attack) * inv);
            dDec[n] = std::exp (-1.0 / (sr * decay) * inv);
            dDecLate[n] = std::exp (-1.0 / (sr * decay) * (inv + (double) r.rate2));
            ++n;
        }
        nRings = n;
        riseG = 0.0; riseK = 1.0 - std::exp (-1.0 / (sr * 0.003));
        index = 0;
        active = true;
    }

    double process()
    {
        if (! active)
            return 0.0;
        const double t = (double) index / sr;
        if (t >= tEnd)
        {
            active = false;
            return 0.0;
        }
        const auto& sh = *shape;
        const bool inAttack = t < peakT * attack;
        const double u = inAttack ? t / attack : peakT + (t - peakT * attack) / decay;

        if ((index & 15) == 0)
            updateGains (u);

        // noise: 45 independent band-passed sources
        double y = 0.0;
        for (int b = 0; b < cymBands; ++b)
        {
            const double g = gain[b];
            gain[b] += gainStep[b];
            if (g < 1.0e-7 && gainTarget[b] < 1.0e-7)
                continue;
            const double x = uniform (rng[b]);
            const double o1 = bpB0[b] * x + z[b][0];
            z[b][0] = -bpA1[b] * o1 + z[b][1];
            z[b][1] = -bpB0[b] * x - bpA2[b] * o1;
            const double o2 = bpB0[b] * o1 + z[b][2];
            z[b][2] = -bpA1[b] * o2 + z[b][3];
            z[b][3] = -bpB0[b] * o1 - bpA2[b] * o2;
            y += g * o2;
        }

        // rings
        const bool late = ! inAttack && u > 0.3;
        const double* d = inAttack ? dAtt : (late ? dDecLate : dDec);
        double ring = 0.0;
        for (int k = 0; k < nRings; ++k)
        {
            const double nx = rx[k] * rc[k] - ry[k] * rs[k];
            ry[k] = rx[k] * rs[k] + ry[k] * rc[k];
            rx[k] = nx;
            ring += ra[k] * nx;
            ra[k] *= d[k];
        }
        riseG += (1.0 - riseG) * riseK;
        y += ring * riseG;

        // the cosine fade that closes the hit
        const double fadeStart = tEnd - (double) sh.endFade;
        if (t > fadeStart)
            y *= 0.5 * (1.0 + std::cos (pi * std::min (1.0, (t - fadeStart) / std::max (1.0e-4, (double) sh.endFade))));
        ++index;
        return y * sh.outGain;
    }

private:
    static constexpr double pi = 3.14159265358979323846;
    double uniform (std::uint64_t& s) const
    {
        s ^= s << 13; s ^= s >> 7; s ^= s << 17;
        return ((double) (s >> 11) * (1.0 / 9007199254740992.0) * 2.0 - 1.0) * 1.7320508075688772;   // unit variance
    }
    void updateGains (double u)
    {
        const auto& sh = *shape;
        const double p = std::min (std::max (u / (double) sh.frameDt, 0.0), (double) (sh.numFrames - 1));
        const int i0 = std::min (sh.numFrames - 2, (int) p);
        const double fr = p - i0;
        const float* g0 = sh.gains + (size_t) i0 * cymBands;
        const float* g1 = g0 + cymBands;
        for (int b = 0; b < cymBands; ++b)
        {
            const double sb = std::min (std::max ((double) b - shiftBands, 0.0), (double) (cymBands - 1));
            const int j = std::min (cymBands - 2, (int) sb);
            const double fj = sb - j;
            const double a = (g0[j] * (1.0 - fj) + g0[j + 1] * fj) * (1.0 - fr) + (g1[j] * (1.0 - fj) + g1[j + 1] * fj) * fr;
            gainTarget[b] = a;
            if (index == 0) gain[b] = a;
            gainStep[b] = (a - gain[b]) * (1.0 / 16.0);
        }
    }

    const CymbalShape* shape = nullptr;
    double sr = 44100.0, attack = 1.0, decay = 1.0, peakT = 0.0, tEnd = 0.1, shiftBands = 0.0;
    bool designed = false, active = false;
    std::int64_t index = 0;
    double bpB0[cymBands] = {}, bpA1[cymBands] = {}, bpA2[cymBands] = {};
    double z[cymBands][4] = {};
    std::uint64_t rng[cymBands] = {};
    double gain[cymBands] = {}, gainStep[cymBands] = {}, gainTarget[cymBands] = {};
    double riseG = 0.0, riseK = 0.0;
    int nRings = 0;
    double rc[cymMaxRings] = {}, rs[cymMaxRings] = {}, rx[cymMaxRings] = {}, ry[cymMaxRings] = {}, ra[cymMaxRings] = {};
    double dAtt[cymMaxRings] = {}, dDec[cymMaxRings] = {}, dDecLate[cymMaxRings] = {};
};
}
