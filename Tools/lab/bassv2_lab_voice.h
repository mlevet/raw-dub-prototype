// Bass V2 voice DSP (P3), ported unchanged from the validated Tools/bench/bassv2_voice.h (P1). Mirrors Tools/analysis/e6_lib.py render(lock='corr', comp=True,
// focus='vps_full', os_=8) with the production-oriented structure: 32-sample control tick, shaper at 8x in blocks of 256, polyphase halfband decimation,
// causal one-cycle correlation lock with a variable window, 4th-order 25 Hz Butterworth high-pass (D3), analytic compensation target (bounded at +12 dB).
// Evidence: halfband design verified on a dense grid (FIR-DESIGN-TECHNIQUES-001); all approximation coefficients fitted in this repo (coeffs.h).
// EXPERIMENTAL COPY of Source/BassV2Dsp.h for the offline lab (Tools/RawDubBassLab.cpp). Production code is untouched. Additions: lockMix, compAlpha,
// pre-lock low-pass (preLp, tracked by the caller). With lockMix=1, compAlpha=1, preLp=0 the output is identical to production.
#pragma once
#include <algorithm>
#include <cmath>
#include <complex>
#include <cstdint>
#include <cstring>
#include <vector>
#include "../../Source/BassV2Coeffs.h"
#include "../../Source/BassV2Mapping.h"

namespace RawDub::bassv2
{
constexpr int kOS = 8;
constexpr int kTick = 32;
constexpr int kBlock = kTick * kOS;   // 256 oversampled samples per tick
constexpr double kPi = 3.14159265358979323846;

// ---------------------------------------------------------------- math
template <bool Fast> struct M;
template <> struct M<false>
{
    static inline float sinT (float t) { return (float) std::sin (2.0 * kPi * (double) t); }
    static inline float tanhf_ (float z) { return std::tanh (z); }
};
template <> struct M<true>
{
    // sin(2 pi t), any t: reduce to r in [-1/4, 1/4], odd polynomial (kSinC)
    static inline float sinT (float t)
    {
        float r = t - std::floor (t + 0.5f);                 // [-0.5, 0.5]
        float a = std::fabs (r);
        a = std::min (a, 0.5f - a);                           // fold: sin(2 pi r) = sin(pi - 2 pi r)
        r = std::copysign (a, r);
        const float r2 = r * r;
        float p = (float) kSinC[6];
        p = p * r2 + (float) kSinC[5]; p = p * r2 + (float) kSinC[4]; p = p * r2 + (float) kSinC[3];
        p = p * r2 + (float) kSinC[2]; p = p * r2 + (float) kSinC[1]; p = p * r2 + (float) kSinC[0];
        return r * p;
    }
    static inline float exp2p (float y)                      // 0 <= y < 128
    {
        const float n = std::floor (y + 0.5f);
        const float f = y - n;
        float p = (float) kExp2C[6];
        p = p * f + (float) kExp2C[5]; p = p * f + (float) kExp2C[4]; p = p * f + (float) kExp2C[3];
        p = p * f + (float) kExp2C[2]; p = p * f + (float) kExp2C[1]; p = p * f + (float) kExp2C[0];
        const uint32_t bits = (uint32_t) ((int) n + 127) << 23;
        float s; std::memcpy (&s, &bits, 4);
        return p * s;
    }
    static inline float tanhf_ (float z)
    {
        const float a = std::min (std::fabs (z), 9.0f);
        const float e = exp2p (a * 2.8853900817779268f);     // exp(2a) = 2^(2a log2 e)
        return std::copysign (1.0f - 2.0f / (e + 1.0f), z);
    }
};

// ---------------------------------------------------------------- halfband decimator (by 2)
struct Halfband
{
    int N = 0, c = 0;                    // taps, centre index (odd)
    std::vector<float> h;                // full symmetric taps
    std::vector<float> buf;              // history (N-1) + input block
    int maxIn = 0;

    static double i0 (double x)          // modified Bessel I0 by series (derived)
    {
        double s = 1, t = 1;
        for (int k = 1; k < 60; ++k) { t *= (x / (2 * k)) * (x / (2 * k)); s += t; if (t < 1e-18 * s) break; }
        return s;
    }
    static void makeTaps (int N, double beta, std::vector<double>& h)
    {
        const int c = (N - 1) / 2;
        h.assign ((size_t) N, 0.0);
        const double i0b = i0 (beta);
        for (int n = 0; n < N; ++n)
        {
            const int k = n - c;
            double v;
            if (k == 0) v = 0.5;
            else if ((std::abs (k) & 1) == 0) v = 0.0;
            else v = std::sin (kPi * k / 2.0) / (kPi * k);
            const double u = (double) k / c;
            const double w = i0 (beta * std::sqrt (std::max (0.0, 1.0 - u * u))) / i0b;
            h[(size_t) n] = v * w;
        }
        double s = 0; for (double x : h) s += x;
        for (double& x : h) x /= s;                           // unity DC gain
    }
    // dense-grid check (the Sheet: Kaiser formulas are estimates, verify on an independent grid). Frequencies in cycles/sample of the INPUT rate.
    static void measure (const std::vector<double>& h, double fpass, double fstop, double& ripple, double& stop, int G = 1024)
    {
        ripple = 0; stop = -400;
        const int c = ((int) h.size() - 1) / 2;
        for (int g = 0; g <= G; ++g)
        {
            const double f = 0.5 * g / G;
            double A = h[(size_t) c];
            for (int k = 1; k <= c; k += 2) A += 2 * h[(size_t) (c + k)] * std::cos (2 * kPi * f * k);   // symmetric, zero-phase amplitude
            const double db = 20 * std::log10 (std::fabs (A) + 1e-300);
            if (f <= fpass) ripple = std::max (ripple, std::fabs (db));
            if (f >= fstop) stop = std::max (stop, db);
        }
    }
    // rIn: input rate; protect: highest frequency that must stay clean (Hz); stopDb: required alias rejection (dB); rippleDb: passband ripple limit
    void design (double rIn, double protect, double stopDb, double rippleDb, int maxBlock)
    {
        const double fp = protect / rIn, fs = 0.5 - fp;       // fs = r_in/2 - protect, normalised to the input rate
        for (int m = 1; m < 200; ++m)
        {
            const int n = 4 * m + 3;
            for (double beta = 2.0; beta <= 16.0; beta += 0.25)
            {
                std::vector<double> t; makeTaps (n, beta, t);
                double rip, st; measure (t, fp, fs, rip, st);
                double r2, s2;
                if (rip <= rippleDb && st <= -stopDb && (measure (t, fp, fs, r2, s2, 8192), r2 <= rippleDb && s2 <= -stopDb))
                {
                    N = n; c = (n - 1) / 2;
                    h.assign (t.begin(), t.end());
                    maxIn = maxBlock;
                    buf.assign ((size_t) (N - 1 + maxBlock), 0.f);
                    return;
                }
            }
        }
    }
    void reset() { std::fill (buf.begin(), buf.end(), 0.f); }
    // nIn even; writes nIn/2 outputs. y[n] = sum_k h[k] x[2n - k]  (group delay c input samples)
    void process (const float* in, float* out, int nIn)
    {
        std::memcpy (buf.data() + (N - 1), in, sizeof (float) * (size_t) nIn);
        const float* x = buf.data() + (N - 1);
        const float hc = h[(size_t) c];
        const int nOut = nIn / 2;
        const float* hp = h.data();
        for (int n = 0; n < nOut; ++n)
        {
            float acc = hc * x[2 * n - c];
            for (int k = 0; k < c; k += 2)                    // even k: nonzero taps, pairs (k, 2c-k)
                acc += hp[k] * (x[2 * n - k] + x[2 * n - (2 * c - k)]);
            out[n] = acc;
        }
        std::memmove (buf.data(), buf.data() + nIn, sizeof (float) * (size_t) (N - 1));
    }
};

// ---------------------------------------------------------------- biquads (bilinear transform of the 2nd-order Butterworth, derived)
struct Biquad
{
    double b0 = 1, b1 = 0, b2 = 0, a1 = 0, a2 = 0, z1 = 0, z2 = 0;
    void design (bool high, double fc, double fs, double q = 0.70710678118654752)
    {
        const double K = std::tan (kPi * fc / fs), r2 = 1.0 / q, a0 = 1 + r2 * K + K * K;   // r2 = 1/Q (sqrt 2 for the 2nd-order Butterworth)
        if (high) { b0 = 1 / a0; b1 = -2 / a0; b2 = 1 / a0; }
        else      { b0 = K * K / a0; b1 = 2 * K * K / a0; b2 = K * K / a0; }
        a1 = 2 * (K * K - 1) / a0; a2 = (1 - r2 * K + K * K) / a0;
    }
    inline double tick (double x) { const double y = b0 * x + z1; z1 = b1 * x - a1 * y + z2; z2 = b2 * x - a2 * y; return y; }
    std::complex<double> response (double f, double fs) const
    {
        const std::complex<double> zi = std::polar (1.0, -2 * kPi * f / fs);
        return (b0 + b1 * zi + b2 * zi * zi) / (1.0 + a1 * zi + a2 * zi * zi);
    }
};

// ---------------------------------------------------------------- the voice
struct Targets
{
    double f0 = 65.41;       // Hz
    float b = 0.07f;         // Weight (bias)
    float g = 0.4f;          // Grit (0..1) -> k via M5
    float w = 0.f;           // Fold
    float f = 0.f;           // Focus (VPS) -> v = 0.5 + 5 f
    float I = 0.f;           // Metal index
    float sigma = 0.f;       // Instability
    float R = 1.41f;         // Metal ratio (per note)
    float lockMix = 1.f;     // LAB: 1 = Sub Lock as production, 0 = unlocked
    float compAlpha = 1.f;   // LAB: exponent of the 25 Hz high-pass compensation (1 = production, 0 = none)
    float preLp = 0.f;       // LAB: cutoff (Hz) of a 4th-order low-pass ahead of the lock, 0 = off
};

template <bool Fast>
class Voice
{
public:
    void prepare (double sampleRate, double protectHz = 16000.0)
    {
        fs = sampleRate;
        hb[0].design (8 * fs, protectHz, 100, 0.02, kBlock);
        hb[1].design (4 * fs, protectHz, 100, 0.02, kBlock / 2);
        hb[2].design (2 * fs, protectHz, 100, 0.02, kBlock / 4);
        tauOs = hb[0].c + 2 * hb[1].c + 4 * hb[2].c;           // group delay in 8x samples
        // D3 (approved): 4th-order Butterworth at 25 Hz = two sections, Q = 1/(2 cos(pi/8)) and 1/(2 cos(3 pi/8)); the Sub Lock compensates the product of their responses at f0
        hp[0].design (true, kHpHz, fs, 0.54119610014619698);
        hp[1].design (true, kHpHz, fs, 1.3065629648763766);
        nlp.design (false, 1500.0, fs);
        {   // unit-variance normalisation of the Instability noise: output std of the lowpass for white unit-variance input = sqrt(sum h^2)
            Biquad t = nlp; double e = 0;
            for (int i = 0; i < 20000; ++i) { const double v = t.tick (i == 0 ? 1.0 : 0.0); e += v * v; }
            noiseGain = 1.0 / std::sqrt (e);
        }
        ringS.assign (kMaxL, 0.0); ringC.assign (kMaxL, 0.0);
        reset();
    }
    void reset()
    {
        for (auto& h : hb) h.reset();
        std::fill (ringS.begin(), ringS.end(), 0.0); std::fill (ringC.begin(), ringC.end(), 0.0);
        phase = 0; psi = 0; primed = false; sumS = sumC = 0; Lcur = 0; pos = 0; hp[0].z1 = hp[0].z2 = hp[1].z1 = hp[1].z2 = 0; nlp.z1 = nlp.z2 = 0; plp[0].z1 = plp[0].z2 = plp[1].z1 = plp[1].z2 = 0; nzPrev = 0; rng = 0x9E3779B97F4A7C15ull;
    }
    double latencySamples() const { return (double) tauOs / kOS; }
    int halfbandTaps (int i) const { return hb[i].N; }

    // one control tick: 32 output samples
    void tick (const Targets& t, float* out)
    {
        const double kT = interpM5 (t.g);
        const double Gt = kPi / 2 + (24 - kPi / 2) * t.w, mt = std::min(1.0, 8.0 * (double) t.w);
        const double vt = 0.5 + 5.0 * t.f;
        if (!primed) { kf = kT; Gf = Gt; mf = mt; vf = vt; bf = t.b; If = t.I; sf = t.sigma; f0f = t.f0; primed = true; }
        else { kf = kto; Gf = Gto; mf = mto; vf = vto; bf = bto; If = Ito; sf = sto; f0f = f0to; }
        kto = kT; Gto = Gt; mto = mt; vto = vt; bto = t.b; Ito = t.I; sto = t.sigma; f0to = t.f0;
        const bool useFold = (mf > 0 || mto > 0), useNoise = (sf > 0 || sto > 0), useMetal = (If > 0 || Ito > 0);
        R = t.R;

        // noise at the base rate: 33 points per tick (carried), linearly interpolated to 8x
        float nz[kTick + 1];
        if (useNoise) { nz[0] = (float) nzPrev; for (int i = 1; i <= kTick; ++i) nz[i] = (float) gauss(); nzPrev = nz[kTick]; }
        else { nzPrev = 0; }

        alignas(16) float t_[kBlock], s_[kBlock], u0[kBlock];
        const double inv = 1.0 / kBlock, d = (f0to - f0f) * inv;
        for (int j = 0; j < kBlock; ++j)
        {
            const double rel = (j * f0f + d * 0.5 * j * (j - 1)) / (kOS * fs);      // exclusive sum: the phase at 8x index j has j increments (matches e6_lib after the P1 fix)
            double ph = phase + rel; ph -= std::floor (ph);
            u0[j] = (float) ph;
            const float u = u0[j], v = (float) (vf + (vto - vf) * j * inv);
            const float gvv = (u < 0.5f) ? 2.f * v * u : v + 2.f * (1.f - v) * (u - 0.5f);
            t_[j] = gvv - 0.25f;
            if (useMetal)
            {
                double ps = psi + (double) R * rel; ps -= std::floor (ps);
                float tm = (float) ps;
                if (useNoise) { const int i = j >> 3, q = j & 7; const float z = nz[i] + (nz[i + 1] - nz[i]) * (float) q * 0.125f; tm += (float) (sf + (sto - sf) * j * inv) * z * (float) (1.0 / (2 * kPi)); }
                const float I = (float) (If + (Ito - If) * j * inv);
                t_[j] += I * (float) (1.0 / (2 * kPi)) * M<Fast>::sinT (tm);
            }
        }
        // carrier, shaper, fold
        for (int j = 0; j < kBlock; ++j)
        {
            const float x = M<Fast>::sinT (t_[j]);
            const float fr = (float) j * (float) inv;
            const float k = (float) (kf + (kto - kf) * fr), b = (float) (bf + (bto - bf) * fr);
            s_[j] = M<Fast>::tanhf_ (k * (x + b));
        }
        if (useFold)
            for (int j = 0; j < kBlock; ++j)
            {
                const float fr = (float) j * (float) inv;
                const float G = (float) (Gf + (Gto - Gf) * fr), m = (float) (mf + (mto - mf) * fr);
                const float s = s_[j];
                s_[j] = (1.f - m) * s + m * M<Fast>::sinT (G * s * (float) (1.0 / (2 * kPi)));
            }
        // phase / modulator state advance
        {
            const double rel = (kBlock * f0f + d * 0.5 * (kBlock - 1) * kBlock) / (kOS * fs);
            phase += rel; phase -= std::floor (phase);
            psi += (double) R * rel; psi -= std::floor (psi);
        }
        // decimate 256 -> 128 -> 64 -> 32
        alignas(16) float a[kBlock / 2], b2[kBlock / 4], y[kTick];
        hb[0].process (s_, a, kBlock); hb[1].process (a, b2, kBlock / 2); hb[2].process (b2, y, kBlock / 4);

        // base-rate: lock + high-pass
        // compensation bounded at +12 dB: below about 18 Hz the fundamental is simply attenuated by the high-pass (infrasonic by design) instead of being forced up
        std::complex<double> hr = hp[0].response (f0f, fs) * hp[1].response (f0f, fs);
        const double hmag = std::abs (hr);
        if (hmag < kMaxComp) hr *= kMaxComp / hmag;
        const std::complex<double> DT = kA / (t.compAlpha == 1.f ? hr : std::pow (hr, (double) t.compAlpha));
        for (int i = 0; i < kTick; ++i)
        {
            const double f0i = f0f + (f0to - f0f) * ((double) i / kTick);
            const float turns = u0[i * kOS] - 0.25f - (float) (f0i * tauOs / (kOS * fs));
            const float sn = M<Fast>::sinT (turns), cn = M<Fast>::sinT (turns + 0.25f);
            double Y = y[i];
            if (t.preLp > 0.f) { if (std::fabs (t.preLp - lpFc) > 1e-3) { lpFc = t.preLp; plp[0].design (false, std::min ((double) lpFc, 0.45 * fs), fs, 0.54119610014619698); plp[1].design (false, std::min ((double) lpFc, 0.45 * fs), fs, 1.3065629648763766); } Y = plp[1].tick (plp[0].tick (Y)); }
            const double ws = 2 * Y * sn, wc = 2 * Y * cn;
            const long Lt = std::max (2L, std::min ((long) kMaxL - 2, std::lround (fs / f0i)));
            ringS[pos % kMaxL] = ws; ringC[pos % kMaxL] = wc; sumS += ws; sumC += wc; ++Lcur;
            while (Lcur > Lt) { const long idx = (pos - Lcur + 1 + kMaxL * 4) % kMaxL; sumS -= ringS[idx]; sumC -= ringC[idx]; --Lcur; }
            while (Lcur < Lt && Lcur <= pos) { const long idx = (pos - Lcur + kMaxL * 4) % kMaxL; sumS += ringS[idx]; sumC += ringC[idx]; ++Lcur; }
            ++pos;
            const double Ds = sumS / Lt, Dc = sumC / Lt;
            const double lk = (double) t.lockMix * ((DT.real() - Ds) * sn + (DT.imag() - Dc) * cn);
            out[i] = (float) hp[1].tick (hp[0].tick (Y + lk));
        }
        if ((pos & 0xFFFFF) == 0) resync();
    }
    // drift of the running sums against an exact recomputation from the ring (soak test)
    double sumDrift() const { double s = 0, c = 0; for (long k = 0; k < Lcur; ++k) { const long idx = (pos - 1 - k + kMaxL * 4) % kMaxL; s += ringS[idx]; c += ringC[idx]; } return std::max (std::fabs (s - sumS), std::fabs (c - sumC)); }
    int tauOs = 0;

private:
    static constexpr int kMaxL = 8192;
    double fs = 44100;
    Halfband hb[3];
    Biquad hp[2], nlp, plp[2]; float lpFc = 0.f;
    static constexpr double kHpHz = 25.0, kMaxComp = 0.25;   // |H| floor: the compensation never exceeds 1/0.25 = +12 dB
    double noiseGain = 1;
    std::vector<double> ringS, ringC;
    double sumS = 0, sumC = 0; long Lcur = 0, pos = 0;
    double phase = 0, psi = 0, R = 1.41;
    bool primed = false;
    double kf = 1, kto = 1, Gf = 0, Gto = 0, mf = 0, mto = 0, vf = .5, vto = .5, bf = 0, bto = 0, If = 0, Ito = 0, sf = 0, sto = 0, f0f = 50, f0to = 50, nzPrev = 0;
    uint64_t rng = 0x9E3779B97F4A7C15ull;

    static double interpM5 (double g) { return (double) gritK ((float) g); }
    double uni() { rng ^= rng << 13; rng ^= rng >> 7; rng ^= rng << 17; return ((rng >> 11) + 0.5) * (1.0 / 9007199254740992.0); }
    double gauss()
    {
        const double z = std::sqrt (-2 * std::log (uni())) * std::cos (2 * kPi * uni());
        return nlp.tick (z) * noiseGain;
    }
    void resync()      // recompute the running sums exactly from the ring (drift guard, once per 2^20 samples)
    {
        double s = 0, c = 0;
        for (long k = 0; k < Lcur; ++k) { const long idx = (pos - 1 - k + kMaxL * 4) % kMaxL; s += ringS[idx]; c += ringC[idx]; }
        sumS = s; sumC = c;
    }
};
}
