#pragma once
#include <algorithm>
#include <cmath>
#include <complex>
#include <cstdint>

namespace RawDub
{
// A hi-hat as the Alesis HR-16 sampled it, rebuilt from measurements. Independent of any voice, like ShakerCore: HatSynth maps the musical controls onto a HatSpec.
//
// Derived, not from the DSP Integration Sheet (which has no hi-hat recipe; the closest entry is the random-event model PROC-PHISEM-001, whose grains this does
// not reproduce). Fitted to the ten HR-16 hats (see docs/architecture/DRUM_HAT_ENGINE.md). A hit is the sum of up to five parts, each measured on the sample:
//   noise   white noise -> four spectral banks (23 peaking filters, Q 1.5, 130 Hz-17.5 kHz, a 4th-order Butterworth high-pass at 90 Hz and a steep 4th-order
//           Chebyshev-II low-pass above 19 kHz), the banks cross-faded in time (linear partition of unity between the window centres: the spectrum of a hat
//           changes a lot in its first 60 ms), multiplied by a fine envelope (0.25 ms steps over the attack, 1 ms after);
//   bands   (open hats) the noise split into third-octave band-pass filters whose gain falls with the share of each band the rings explain, so noise and rings
//           do not add up to more than the sample's band power;
//   rings   damped sinusoids (the metallic tinkle): frequency, amplitude, decay time; optional rise, a slight pitch dip and a slow random fluctuation of each
//           line (the sample's lines wander by about 2 dB);
//   knock   a damped sine gliding from f0 to f1 (the stick/mechanism thud of the closed hats and the rock hat);
//   fill    band-limited noise that adds the power the other parts lack in a band and a time window.
constexpr int hatBankFc = 23;
constexpr int hatMaxBanks = 4;
constexpr int hatMaxRings = 224;
constexpr int hatMaxBands = 20;
constexpr int hatMaxFill = 8;
constexpr int hatMaxWin = 8;

struct HatRing
{
    float hz, amp, tauS;
    int group;                         // which rise time applies (0 or 1)
};

struct HatShape
{
    float gainsDb[hatMaxBanks][hatBankFc];
    int numBanks;
    float bankCen[hatMaxBanks];        // seconds: the time at which each bank is fully on
    float lpStopHz, lpAttenDb;         // the Chebyshev-II low-pass
    int numEnv;
    const float* envT;                 // seconds
    const float* envV;                 // linear amplitude
    double noiseGain;                  // noise amplitude, in the unit of the sample
    std::uint64_t seed;
    double outGain;                    // set by the calibration pass
    float onset;                       // seconds: rings, knock and fill start here
    int numRings;
    const HatRing* rings;
    float riseMs[2];
    float dipSemitones, dipTauS;       // pitch of the rings dips by this much, then returns (0: none)
    float amDb, amCutHz;               // random fluctuation of each ring's level: standard deviation in dB, bandwidth in Hz (0: none)
    float knock[5];                    // f0, f1, glide tau (s), decay tau (s), amplitude; amplitude 0: none
    int numBands;                      // third-octave split of the noise (0: none)
    const float* bandEdges;            // numBands + 1
    int numShareWin;
    const float* shareCen;             // seconds
    const float* shares;               // [band][window]: share of the band's power the rings explain
    float shareScale;
    int numFill;
    const float* fillEdges;            // 2 per band
    int numFillWin;
    const float* fillCen;              // seconds
    const float* fillPower;            // [band][window]: mean square the band lacks
    float endFadeS = 0.0f;             // the last endFadeS seconds fade out smoothly (0: only the final 4 ms)
};

struct HatSpec
{
    const HatShape* shape = nullptr;
    double colorOctaves = 0.0;         // moves the peaking filters, the rings and the knock, -1..+1 octave
    double attackScale = 1.0, decayScale = 1.0;
};

class HatCore
{
public:
    void prepare (double sampleRate) { sr = sampleRate; cachedKey = nullptr; silence(); }
    void silence() { active = false; }
    bool isRinging() const { return active; }

    void strike (const HatSpec& s)
    {
        const auto& sh = *s.shape;
        shape = &sh;
        const double shift = std::pow (2.0, s.colorOctaves);
        attack = std::max (0.05, s.attackScale);
        decay = std::max (0.05, s.decayScale);
        numBanks = std::min (hatMaxBanks, sh.numBanks);

        // filters
        if (cachedKey != sh.envT || cachedShift != shift)   // a hat is identified by its envelope table: the synth may hand over a copy

        {
            designAll (sh, shift);
            cachedKey = sh.envT;
            cachedShift = shift;
        }
        for (auto& chain : bank)
            for (auto& b : chain) b.z1 = b.z2 = 0.0;
        for (auto& b : bp)
            for (auto& q : b) q.z1 = q.z2 = 0.0;
        for (auto& b : fillBp)
            for (auto& q : b) q.z1 = q.z2 = 0.0;

        rng = sh.seed * 0x9E3779B97F4A7C15ull + 1ull;
        fillRngAm = (sh.seed + 4242) * 0x9E3779B97F4A7C15ull + 1ull;
        for (int k = 0; k < hatMaxFill; ++k)
            fillRng[k] = (sh.seed + 7 + (std::uint64_t) k * 977) * 0x9E3779B97F4A7C15ull + 1ull;

        // envelope
        numEnv = std::max (2, sh.numEnv);
        envT = sh.envT;
        envV = sh.envV;
        peakIndex = 0;
        for (int i = 1; i < numEnv; ++i)
            if (envV[i] > envV[peakIndex])
                peakIndex = i;
        peakTime = envT[peakIndex];
        envEnd = envT[numEnv - 1];
        noiseEnd = peakTime * attack + (envEnd - peakTime) * decay;
        envPos = 0;
        for (int k = 0; k < numBanks; ++k)
            bankStart[k] = k == 0 ? 0.0 : std::max (0.0, (double) sh.bankCen[k - 1] - 0.03);

        // rings
        onsetIndex = (int) std::lround (sh.onset * sr);
        nr = 0;
        for (int k = 0; k < std::min (hatMaxRings, sh.numRings); ++k)
        {
            const auto& r = sh.rings[k];
            const double hz = r.hz * shift;
            if (hz >= 0.45 * sr)
                continue;
            ringHz[nr] = hz;
            ringTau[nr] = r.tauS * decay;
            ringAmp[nr] = r.amp;
            ringGroup[nr] = r.group;
            ++nr;
        }
        for (int k = 0; k < nr; ++k)
        {
            const double phase = 2.0 * pi * uniform (rng);
            mz[k] = ringAmp[k] * std::sin (phase);
            mw[k] = ringAmp[k] * std::cos (phase);
            ringDecay[k] = std::exp (-1.0 / (sr * ringTau[k]));
            const double w = 2.0 * pi * ringHz[k] / sr;
            mr[k] = ringDecay[k] * std::cos (w);
            mi[k] = ringDecay[k] * std::sin (w);
            amCur[k] = 1.0;
            amStep[k] = 0.0;
            amState[k][0] = amState[k][1] = amIn[k][0] = amIn[k][1] = 0.0;
        }
        for (int g = 0; g < 2; ++g)
        {
            riseOn[g] = sh.riseMs[g] > 0.0f;
            riseDecay[g] = riseOn[g] ? std::exp (-1.0 / (sr * 0.001 * sh.riseMs[g] * attack)) : 0.0;
            riseE[g] = 1.0;
        }
        dipOn = sh.dipSemitones > 0.0f;
        dipTau = std::max (1.0e-3, (double) sh.dipTauS * decay);
        {   // the dip's shape g(t) = (1 - e^{-t/8ms}) e^{-t/tau}, scaled to peak 1
            const double a = 0.008, b = dipTau, tp = a * std::log ((a + b) / a);
            dipNorm = 1.0 / ((1.0 - std::exp (-tp / a)) * std::exp (-tp / b));
        }
        amOn = sh.amDb > 0.0f;
        if (amOn)
        {
            // second-order Butterworth low-pass at amCutHz on a control rate of sr / amBlock
            const double fsc = sr / amBlock, wc = 2.0 * pi * std::min (sh.amCutHz, 0.4f * (float) fsc) / fsc, c = std::cos (wc), al = std::sin (wc) / (2.0 * 0.70711);
            const double a0 = 1 + al;
            amB0 = (1 - c) / 2 / a0; amB1 = (1 - c) / a0; amB2 = amB0; amA1 = -2 * c / a0; amA2 = (1 - al) / a0;
            double h2 = 0.0;   // the variance gain of the filter on unit-variance white noise: the sum of its squared impulse response
            double x1 = 0, x2 = 0, y1 = 0, y2 = 0;
            for (int i = 0; i < 4096; ++i)
            {
                const double x = i == 0 ? 1.0 : 0.0, y = amB0 * x + amB1 * x1 + amB2 * x2 - amA1 * y1 - amA2 * y2;
                x2 = x1; x1 = x; y2 = y1; y1 = y; h2 += y * y;
            }
            amNorm = sh.amDb / 8.686 / std::sqrt (h2);
        }

        // knock
        knockOn = sh.knock[4] > 0.0f;
        if (knockOn)
        {
            kF0 = sh.knock[0] * shift; kF1 = sh.knock[1] * shift;
            kGlide = std::exp (-1.0 / (sr * std::max (1.0e-4, (double) sh.knock[2])));
            kDecay = std::exp (-1.0 / (sr * std::max (1.0e-4, (double) sh.knock[3] * decay)));
            kAmp = sh.knock[4];
            kPhase = 2.0 * pi * kF0 * sh.onset;
            kE = 1.0; kA = 1.0;
        }

        // gains of the third-octave split and of the fill, interpolated in the warped time
        bandStep = 0;
        for (int b = 0; b < sh.numBands; ++b) bandGain[b] = 1.0;
        for (int b = 0; b < sh.numFill; ++b) fillGain[b] = 0.0;

        endTime = noiseEnd + 0.004;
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
        const auto& sh = *shape;
        const double u = t < peakTime * attack ? t / attack : peakTime + (t - peakTime * attack) / decay;

        // envelope: piecewise linear on non-uniform points
        while (envPos < numEnv - 2 && envT[envPos + 1] <= u)
            ++envPos;
        double ev = 0.0;
        if (t < noiseEnd)
        {
            const double span = (double) envT[envPos + 1] - envT[envPos];
            const double fr = span > 0.0 ? std::min (1.0, std::max (0.0, (u - envT[envPos]) / span)) : 1.0;
            ev = envV[envPos] + (envV[envPos + 1] - envV[envPos]) * fr;
        }

        // noise through the cross-faded banks
        const double n = noise();
        double w[hatMaxBanks] = {};
        {
            const float* c = sh.bankCen;
            if (u <= c[0]) w[0] = 1.0;
            else if (u >= c[numBanks - 1]) w[numBanks - 1] = 1.0;
            else
            {
                int k = 0;
                while (k + 2 < numBanks && u >= c[k + 1]) ++k;
                const double a = (u - c[k]) / (double) (c[k + 1] - c[k]);
                w[k] = 1.0 - a; w[k + 1] = a;
            }
        }
        double x = 0.0;
        for (int k = 0; k < numBanks; ++k)
        {
            if (u < bankStart[k] || u > (k + 2 < numBanks ? (double) sh.bankCen[k + 1] : 1.0e9))
                continue;                                         // the bank is neither used nor warming up
            double v = n;
            for (auto& b : bank[k])
                v = b.run (v);
            x += w[k] * bankUnit[k] * v;
        }
        x *= ev;
        if (sh.numBands > 0)
        {
            if ((index & 15) == 0)
                updateBandGains (u);
            double sum = 0.0;
            for (int b = 0; b < sh.numBands; ++b)
            {
                double v = x;
                for (auto& q : bp[b])
                    v = q.run (v);
                sum += bandGain[b] * v;
            }
            x = sum;
        }
        double y = x * sh.noiseGain;

        if (index >= onsetIndex)
        {
            if ((index & (amBlock - 1)) == 0)
                updateControls (t);
            double sum[2] = { 0.0, 0.0 };
            for (int k = 0; k < nr; ++k)
            {
                sum[ringGroup[k]] += mz[k] * amCur[k];
                const double re = mw[k] * mr[k] - mz[k] * mi[k], im = mw[k] * mi[k] + mz[k] * mr[k];
                mw[k] = re; mz[k] = im;
                amCur[k] += amStep[k];
            }
            for (int g = 0; g < 2; ++g)
            {
                const double f = riseOn[g] ? 1.0 - riseE[g] : 1.0;
                y += sum[g] * f;
                if (riseOn[g]) riseE[g] *= riseDecay[g];
            }
            if (knockOn)
            {
                const double f = kF1 + (kF0 - kF1) * kE;
                y += kAmp * kA * std::sin (kPhase);
                kPhase += 2.0 * pi * f / sr;
                kE *= kGlide; kA *= kDecay;
                if (kPhase > 1.0e4) kPhase = std::fmod (kPhase, 2.0 * pi);
            }
            if (sh.numFill > 0)
            {
                if ((index & 15) == 0)
                    updateFillGains (u);
                for (int b = 0; b < sh.numFill; ++b)
                {
                    double v = uniformNoise (fillRng[b]);
                    for (auto& q : fillBp[b])
                        v = q.run (v);
                    y += fillGain[b] * fillUnit[b] * v;
                }
            }
        }
        if (shape->endFadeS > 0.0f && t > noiseEnd - shape->endFadeS)
            y *= 0.5 * (1.0 + std::cos (pi * std::min (1.0, (t - (noiseEnd - shape->endFadeS)) / shape->endFadeS)));
        // the last 4 ms fade out
        if (t > noiseEnd)
            y *= std::max (0.0, 1.0 - (t - noiseEnd) / 0.004);
        ++index;
        return y * sh.outGain;
    }

private:
    static constexpr double pi = 3.14159265358979323846;
    static constexpr int amBlock = 16;
    static constexpr int trigPoints = 1024;
    struct Biquad
    {
        double b0 = 1, b1 = 0, b2 = 0, a1 = 0, a2 = 0, z1 = 0, z2 = 0;
        double run (double x) { const double y = b0 * x + z1; z1 = b1 * x - a1 * y + z2; z2 = b2 * x - a2 * y; return y; }
    };
    static Biquad design (double b0, double b1, double b2, double a0, double a1, double a2)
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
    Biquad peaking (double hz, double gainDb, double q) const
    {
        const double A = std::pow (10.0, gainDb / 40.0), w = 2.0 * pi * hz / sr, c = std::cos (w), al = std::sin (w) / (2.0 * q);
        return design (1 + al * A, -2 * c, 1 - al * A, 1 + al / A, -2 * c, 1 - al / A);
    }
    // Chebyshev type II low-pass, 4th order, as two biquads (bilinear transform of the analog prototype, prewarped at the stop-band edge)
    void chebyshev2 (double stopHz, double attenDb, Biquad* out) const
    {
        const int order = 4;
        const double c = 2.0 * sr, ws = c * std::tan (pi * stopHz / sr);
        const double de = 1.0 / std::sqrt (std::pow (10.0, 0.1 * attenDb) - 1.0), mu = std::asinh (1.0 / de) / order;
        for (int j = 1; j <= order / 2; ++j)
        {
            const double phi = pi * (2 * j - 1) / (2.0 * order);
            const std::complex<double> p = 1.0 / std::complex<double> (-std::sinh (mu) * std::cos (phi), std::cosh (mu) * std::sin (phi));
            const double wz = 1.0 / std::sin (phi);
            const double a2 = std::norm (p) / (wz * wz), a0 = a2 * (wz * ws) * (wz * ws), b1 = -2.0 * p.real() * ws, b0 = std::norm (p) * ws * ws;
            out[j - 1] = design (a2 * c * c + a0, -2 * a2 * c * c + 2 * a0, a2 * c * c + a0, c * c + b1 * c + b0, -2 * c * c + 2 * b0, c * c - b1 * c + b0);
        }
    }
    // Butterworth band-pass of order 4 on each side (eight poles) as four biquads, unit gain at the band's centre
    void bandpass (double lo, double hi, Biquad* out) const
    {
        const int order = 4;
        const double c = 2.0 * sr, w1 = c * std::tan (pi * lo / sr), w2 = c * std::tan (pi * hi / sr), bw = w2 - w1, wo = std::sqrt (w1 * w2);
        const double wd = 2.0 * std::atan (wo / c);
        int n = 0;
        for (int k = 1; k <= order && n < 4; ++k)
        {
            const double ang = pi * (2 * k + order - 1) / (2.0 * order);
            const std::complex<double> p (std::cos (ang), std::sin (ang)), h = p * bw / 2.0, root = std::sqrt (h * h - wo * wo);
            for (int sgn = -1; sgn <= 1; sgn += 2)
            {
                const std::complex<double> s = h + (double) sgn * root;
                if (s.imag() <= 0.0 || n >= 4)
                    continue;
                const std::complex<double> z = (c + s) / (c - s);
                Biquad b;
                b.b0 = 1; b.b1 = 0; b.b2 = -1; b.a1 = -2.0 * z.real(); b.a2 = std::norm (z);
                const double g = 1.0 / std::sqrt (magnitudeSquared (b, wd));
                b.b0 = g; b.b2 = -g;
                out[n++] = b;
            }
        }
    }
    static double magnitudeSquaredAt (const Biquad& b, double c1, double s1, double c2, double s2)
    {
        const double nr = b.b0 + b.b1 * c1 + b.b2 * c2, ni = -(b.b1 * s1 + b.b2 * s2);
        const double dr = 1.0 + b.a1 * c1 + b.a2 * c2, di = -(b.a1 * s1 + b.a2 * s2);
        return (nr * nr + ni * ni) / (dr * dr + di * di);
    }
    static double magnitudeSquared (const Biquad& b, double w)
    {
        return magnitudeSquaredAt (b, std::cos (w), std::sin (w), std::cos (2 * w), std::sin (2 * w));
    }
    // cos and sin of w and 2w on the grid the power gains are summed over (shared by every voice)
    struct Trig
    {
        double c1[trigPoints], s1[trigPoints], c2[trigPoints], s2[trigPoints];
        Trig()
        {
            for (int p = 0; p < trigPoints; ++p)
            {
                const double w = pi * (p + 0.5) / trigPoints;
                c1[p] = std::cos (w); s1[p] = std::sin (w); c2[p] = std::cos (2 * w); s2[p] = std::sin (2 * w);
            }
        }
    };
    static const Trig& trig() { static const Trig t; return t; }
    // the mean of |H|^2 over the whole band (linear frequency): the power gain for unit-variance white noise
    template <size_t N>
    double powerGain (const Biquad (&chain)[N], int count) const
    {
        const Trig& tr = trig();
        double sum = 0.0;
        for (int p = 0; p < trigPoints; ++p)
        {
            double m2 = 1.0;
            for (int i = 0; i < count; ++i)
                m2 *= magnitudeSquaredAt (chain[i], tr.c1[p], tr.s1[p], tr.c2[p], tr.s2[p]);
            sum += m2;
        }
        return sum / trigPoints;
    }
    void designAll (const HatShape& sh, double shift)
    {
        static constexpr double fc[hatBankFc] = { 130, 160, 200, 250, 315, 400, 500, 630, 800, 1000, 1260, 1600, 2000, 2500, 3150, 4000, 5000, 6300, 8000, 10000, 12500, 15000, 17500 };
        for (int k = 0; k < std::min (hatMaxBanks, sh.numBanks); ++k)
        {
            int n = 0;
            bank[k][n++] = highpass (90.0, 0.5412);
            bank[k][n++] = highpass (90.0, 1.3066);
            chebyshev2 (std::min ((double) sh.lpStopHz, 0.49 * sr), sh.lpAttenDb, &bank[k][n]);
            n += 2;
            for (int i = 0; i < hatBankFc; ++i)
                bank[k][n++] = peaking (std::min (0.45 * sr, fc[i] * shift), sh.gainsDb[k][i], 1.5);
            bankUnit[k] = 1.0 / std::sqrt (powerGain (bank[k], bankSize));
        }
        for (int b = 0; b < sh.numBands; ++b)
        {
            bandpass (sh.bandEdges[b], std::min (sh.bandEdges[b + 1], (float) (0.49 * sr)), bp[b]);
        }
        for (int b = 0; b < std::min (hatMaxFill, sh.numFill); ++b)
        {
            bandpass (sh.fillEdges[2 * b], std::min (sh.fillEdges[2 * b + 1], (float) (0.49 * sr)), fillBp[b]);
            fillUnit[b] = 1.0 / std::sqrt (powerGain (fillBp[b], 4));
        }
    }
    double interp (const float* xs, const float* ys, int n, double x) const
    {
        if (x <= xs[0]) return ys[0];
        if (x >= xs[n - 1]) return ys[n - 1];
        int k = 0;
        while (k + 2 < n && x >= xs[k + 1]) ++k;
        return ys[k] + (ys[k + 1] - ys[k]) * (x - xs[k]) / (double) (xs[k + 1] - xs[k]);
    }
    void updateBandGains (double u)
    {
        const auto& sh = *shape;
        for (int b = 0; b < sh.numBands; ++b)
        {
            const double share = std::min (interp (sh.shareCen, sh.shares + (size_t) b * sh.numShareWin, sh.numShareWin, u) * sh.shareScale, 0.97);
            bandGain[b] = std::sqrt (1.0 - share);
        }
    }
    void updateFillGains (double u)
    {
        const auto& sh = *shape;
        for (int b = 0; b < std::min (hatMaxFill, sh.numFill); ++b)
            fillGain[b] = std::sqrt (std::max (0.0, interp (sh.fillCen, sh.fillPower + (size_t) b * sh.numFillWin, sh.numFillWin, u)));
    }
    // every amBlock samples: the pitch dip, then the next target of each line's level fluctuation
    void updateControls (double t)
    {
        const auto& sh = *shape;
        const double tr = std::max (0.0, t - sh.onset);
        if (dipOn && tr < 9.0 * dipTau)
        {
            const double g = (1.0 - std::exp (-tr / 0.008)) * std::exp (-tr / dipTau) * dipNorm, ratio = std::pow (2.0, -sh.dipSemitones * g / 12.0);
            for (int k = 0; k < nr; ++k)
            {
                const double w = 2.0 * pi * ringHz[k] * ratio / sr;
                mr[k] = ringDecay[k] * std::cos (w);
                mi[k] = ringDecay[k] * std::sin (w);
            }
        }
        if (amOn)
        {
            for (int k = 0; k < nr; ++k)
            {
                // direct form: state in amState[k] = { y1, y2 }, inputs kept in amIn[k] = { x1, x2 }
                const double xin = gauss (fillRngAm);
                const double yv = amB0 * xin + amB1 * amIn[k][0] + amB2 * amIn[k][1] - amA1 * amState[k][0] - amA2 * amState[k][1];
                amIn[k][1] = amIn[k][0]; amIn[k][0] = xin;
                amState[k][1] = amState[k][0]; amState[k][0] = yv;
                const double target = std::exp (yv * amNorm);
                amStep[k] = (target - amCur[k]) / amBlock;
            }
        }
    }
    static double uniform (std::uint64_t& r)
    {
        r = r * 6364136223846793005ull + 1442695040888963407ull;
        return (double) (r >> 11) * (1.0 / 9007199254740992.0);
    }
    static double uniformNoise (std::uint64_t& r)
    {
        r ^= r >> 12; r ^= r << 25; r ^= r >> 27;
        const double u = (double) ((r * 0x2545F4914F6CDD1Dull) >> 11) * (1.0 / 9007199254740992.0);
        return (u * 2.0 - 1.0) * 1.7320508075688772;
    }
    double noise() { return uniformNoise (rng); }
    static double gauss (std::uint64_t& r)
    {
        const double a = std::max (1.0e-12, uniform (r)), b = uniform (r);
        return std::sqrt (-2.0 * std::log (a)) * std::cos (2.0 * pi * b);
    }

    static constexpr int bankSize = 4 + hatBankFc;
    double sr = 44100.0;
    const HatShape* shape = nullptr;
    const float* cachedKey = nullptr;
    double cachedShift = 0.0;
    Biquad bank[hatMaxBanks][bankSize];
    double bankUnit[hatMaxBanks] = {}, bankStart[hatMaxBanks] = {};
    Biquad bp[hatMaxBands][4], fillBp[hatMaxFill][4];
    double fillUnit[hatMaxFill] = {}, fillGain[hatMaxFill] = {}, bandGain[hatMaxBands] = {};
    int numBanks = 1, numEnv = 2, envPos = 0, peakIndex = 0, bandStep = 0;
    const float* envT = nullptr;
    const float* envV = nullptr;
    double peakTime = 0.0, envEnd = 0.1, noiseEnd = 0.1, endTime = 0.1, attack = 1.0, decay = 1.0;
    int onsetIndex = 0, nr = 0;
    double ringHz[hatMaxRings] = {}, ringTau[hatMaxRings] = {}, ringAmp[hatMaxRings] = {}, ringDecay[hatMaxRings] = {};
    int ringGroup[hatMaxRings] = {};
    double mz[hatMaxRings] = {}, mw[hatMaxRings] = {}, mr[hatMaxRings] = {}, mi[hatMaxRings] = {};
    double amCur[hatMaxRings] = {}, amStep[hatMaxRings] = {}, amState[hatMaxRings][2] = {}, amIn[hatMaxRings][2] = {};
    double riseE[2] = { 1, 1 }, riseDecay[2] = {};
    bool riseOn[2] = {};
    bool dipOn = false, amOn = false, knockOn = false;
    double dipTau = 0.08, dipNorm = 1.0, amB0 = 0, amB1 = 0, amB2 = 0, amA1 = 0, amA2 = 0, amNorm = 0;
    double kF0 = 0, kF1 = 0, kGlide = 0, kDecay = 0, kAmp = 0, kPhase = 0, kE = 1, kA = 1;
    int index = 0;
    std::uint64_t rng = 1, fillRng[hatMaxFill] = {}, fillRngAm = 12345;
    bool active = false;
};
}
