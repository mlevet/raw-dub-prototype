// SweepCore - a percussive body whose pitch falls, plus a band-limited noise layer. A DSP core that knows nothing about a snare (or any voice): it gets a SweepSpec at
// the strike and returns one sample per call. Built from the Aswad "Wrapped Up" snare (Alesis HR-16A Snar5, the anchor), fitted offline (scratchpad study, 2026-12-23).
//
// Model (labels as the DSP Integration Sheet's rule asks: the Sheet gives the coherent phase accumulator but no formula for a falling pitch, so the closed form below is
// DERIVED, and the constants are measured/fitted, not from the Sheet):
//   mode m:  f_m(t) = fe + (fs - fe) exp (-t / tp)                       instantaneous frequency in Hz, t in seconds from the strike
//            phase_m(t) = 2 pi * integral_0^t f_m(u) du + phase0         = 2 pi [ fe t + (fs - fe) tp (1 - exp (-t / tp)) ] + phase0     (derived)
//            y_m(t) = amp * exp (-t / tau) * sin (phase_m(t))
//   slow tail (derived): a share w of the fall goes with time constant tp2 = tp * tailRatio:  f = fe + (fs - fe) [(1 - w) exp (-t/tp) + w exp (-t/tp2)],
//            phase = 2 pi [ fe t + (fs - fe) ((1 - w) tp (1 - exp (-t/tp)) + w tp2 (1 - exp (-t/tp2))) ] + phase0 ; w = 0 is the line above.
//   click:   c(t) = amp * exp (-t / tau) * HP2 (white): a very short broadband tick.
//   noise:   n(t) = amp * ((1 - w2) exp (-t / tau1) + w2 exp (-t / tau2)) * HP2 (LP2 (white)),   unit-variance white noise, 2nd-order Butterworth biquads (RBJ, Q = 1/sqrt (2))
//   output:  sum of the modes + the noise
// Units: Hz, seconds, linear amplitude. The phase is computed in closed form from t (double), so no accumulated drift and no per-sample integration error.
#pragma once
#include <array>
#include <cmath>
#include <cstdint>
#include <algorithm>

namespace RawDub
{
struct SweepMode
{
    double fStartHz = 200.0, fEndHz = 110.0;   // the pitch falls from fStart to fEnd (equal = no fall)
    double pitchTauS = 0.07;                   // time constant of the fall
    double amp = 0.0;                          // linear
    double ampTauS = 0.06;                     // time constant of the amplitude decay
    double phase0 = 0.0;                       // radians at the strike
    double tailShare = 0.0;                    // part of the fall (0..1) that goes slowly instead (time constant pitchTauS * tailRatio); 0 = one exponential
    double tailRatio = 6.0;
    double ampShape = 1.0;                     // amplitude envelope exp (-(t/tau)^shape); 1 = plain exponential, > 1 = flatter at first, then falls faster
};

struct SweepNoise
{
    double amp = 0.0;                          // linear, on unit-variance white noise
    double tau1S = 0.047, tau2S = 0.124;       // two decay time constants
    double w2 = 0.0;                           // weight of the second one (0..1)
    double highpassHz = 714.0;                 // 2nd order; 0 = none
    double lowpassHz = 0.0;                    // 2nd order; 0 = none (open)
};

struct SweepClick   // a very short broadband tick at the strike: the "bite" of an attack
{
    double amp = 0.0;                          // linear, on unit-variance white noise
    double tauS = 0.002;
    double highpassHz = 600.0;
};

struct SweepSpec
{
    static constexpr int maxModes = 5;
    std::array<SweepMode, maxModes> modes {};
    int numModes = 0;
    SweepNoise noise {};
    SweepClick click {};
};

class SweepCore
{
public:
    void prepare (double sampleRate) { sr = sampleRate; active = false; }
    void silence() { active = false; }
    bool isRinging() const { return active; }

    // starts a new hit: time restarts at 0, the filters are cleared, the random sequence goes on (so two hits differ, as they would on a real drum)
    void strike (const SweepSpec& newSpec)
    {
        spec = newSpec;
        t = 0.0;
        hp.reset(); lp.reset(); hpClick.reset();
        if (spec.click.amp != 0.0) hpClick.set (spec.click.highpassHz, sr, true);
        if (spec.noise.highpassHz > 1.0) hp.set (spec.noise.highpassHz, sr, true);
        if (spec.noise.lowpassHz > 1.0)  lp.set (std::min (spec.noise.lowpassHz, 0.45 * sr), sr, false);
        useHp = spec.noise.highpassHz > 1.0;
        useLp = spec.noise.lowpassHz > 1.0;
        double longest = 0.0;
        for (int m = 0; m < spec.numModes; ++m)
            longest = std::max (longest, spec.modes[(size_t) m].ampTauS);
        longest = std::max (longest, std::max (spec.noise.tau1S, spec.noise.tau2S));
        endTime = 12.0 * std::max (longest, 0.005);   // exp (-12) ~ 6e-6: far below anything audible
        active = true;
    }

    double process()
    {
        if (! active)
            return 0.0;
        double y = 0.0;
        for (int m = 0; m < spec.numModes; ++m)
        {
            const auto& d = spec.modes[(size_t) m];
            const double tp = std::max (d.pitchTauS, 1.0e-4);
            double fall = (d.fStartHz - d.fEndHz) * tp * (1.0 - std::exp (-t / tp));
            if (d.tailShare > 0.0)
            {
                const double tp2 = tp * std::max (d.tailRatio, 1.0), share = std::min (d.tailShare, 1.0);
                fall = (d.fStartHz - d.fEndHz) * ((1.0 - share) * tp * (1.0 - std::exp (-t / tp)) + share * tp2 * (1.0 - std::exp (-t / tp2)));
            }
            const double phase = 2.0 * kPi * (d.fEndHz * t + fall) + d.phase0;
            const double tauA = std::max (d.ampTauS, 1.0e-4);
            const double env = d.ampShape == 1.0 ? std::exp (-t / tauA) : std::exp (-std::pow (t / tauA, d.ampShape));
            y += d.amp * env * std::sin (phase);
        }
        if (spec.noise.amp != 0.0)
        {
            double n = nextWhite();
            if (useHp) n = hp.process (n);
            if (useLp) n = lp.process (n);
            const double e = (1.0 - spec.noise.w2) * std::exp (-t / std::max (spec.noise.tau1S, 1.0e-4)) + spec.noise.w2 * std::exp (-t / std::max (spec.noise.tau2S, 1.0e-4));
            y += spec.noise.amp * e * n;
        }
        if (spec.click.amp != 0.0)
            y += spec.click.amp * std::exp (-t / std::max (spec.click.tauS, 1.0e-4)) * hpClick.process (nextWhite());
        t += 1.0 / sr;
        if (t > endTime)
            active = false;
        return y;
    }

private:
    static constexpr double kPi = 3.14159265358979323846;

    struct Biquad   // RBJ cookbook, Q = 1/sqrt (2) (Butterworth), transposed direct form II
    {
        double b0 = 1, b1 = 0, b2 = 0, a1 = 0, a2 = 0, z1 = 0, z2 = 0;
        void reset() { z1 = z2 = 0.0; }
        void set (double hz, double sr, bool highpass)
        {
            const double w = 2.0 * kPi * hz / sr, c = std::cos (w), alpha = std::sin (w) / (2.0 * 0.70710678118654752), a0 = 1.0 + alpha;
            if (highpass) { b0 = (1.0 + c) / 2.0 / a0; b1 = -(1.0 + c) / a0; b2 = b0; }
            else          { b0 = (1.0 - c) / 2.0 / a0; b1 = (1.0 - c) / a0;  b2 = b0; }
            a1 = -2.0 * c / a0; a2 = (1.0 - alpha) / a0;
        }
        double process (double x) { const double y = b0 * x + z1; z1 = b1 * x - a1 * y + z2; z2 = b2 * x - a2 * y; return y; }
    };

    double nextWhite()   // xorshift64*, uniform in [-sqrt 3, sqrt 3]: unit variance
    {
        rng ^= rng >> 12; rng ^= rng << 25; rng ^= rng >> 27;
        const double u = (double) ((rng * 0x2545F4914F6CDD1Dull) >> 11) * (1.0 / 9007199254740992.0);   // 53 bits -> [0, 1)
        return (u * 2.0 - 1.0) * 1.7320508075688772;
    }

    double sr = 44100.0, t = 0.0, endTime = 0.0;
    bool active = false, useHp = false, useLp = false;
    SweepSpec spec;
    Biquad hp, lp, hpClick;
    std::uint64_t rng = 0x9E3779B97F4A7C15ull;
};
}
