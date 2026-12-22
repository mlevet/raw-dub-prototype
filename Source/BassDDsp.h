// Bass engine D: saw / pulse subtractive. Ported from the lab (Tools/RawDubArchLab.cpp, arch 4): a saw and a pulse mixed, two cascaded TPT state-variable low-passes
// (a 24 dB/oct pair, Q 0.541 and 1.307 x (1 + 4 res)) with key tracking and a decaying filter-envelope sweep, a pulse width with its own decay; generated at 8x, decimated
// with the same halfband chain as engine A, then the 25 Hz high-pass. No Sub Lock: the lab anchors of D and C were made without it.
// The engine knows nothing about a bass: it gets a pitch, the time since the note started, and its own controls (SawPulseControls); the frame owns the envelope,
// glide, legato, accents, Tone and gains.
#pragma once
#include "BassV2Dsp.h"

namespace RawDub::bassv2
{
struct SawPulseControls
{
    double f0 = 43.65;      // Hz
    double tn = 0.0;        // seconds since the note started (drives the filter and width envelopes)
    double cut = 143.0;     // Hz, filter cutoff at 60 Hz pitch before the sweep
    double famt = 0.0;      // filter envelope amount, octaves
    double res = 0.0;       // 0..0.8
    double sawMix = 1.0;    // 1 = saw, 0 = pulse
    double pw = 0.2;        // pulse width
    double pwAmt = 0.22;    // extra width at the start of the note, decaying over kPwDecay
    double fdec = 0.1;      // seconds, decay of the filter envelope
};

class SawPulseVoice
{
public:
    static constexpr double kKeyTrack = 0.56, kRefHz = 60.0, kPwDecay = 0.1;   // fixed (the reduced refits fixed them: ktrack 0.56, pwDec 100 ms)

    void prepare (double sampleRate, double protectHz = 16000.0)
    {
        fs = sampleRate;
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
        f1 = f2 = Svf();
        phase = 0; primed = false;
    }
    // a new note: the oscillator restarts at phase 0, the filters and the decimation chain keep their state (as the lab does: an analogue filter does not forget the
    // previous note at once; the jump of the waveform into a charged filter is part of the onset)
    void restartNote() { phase = 0; }
    double latencySamples() const { return (double) tauOs / kOS; }

    // one control tick: 32 output samples. The controls move linearly from the previous tick's values to these over the tick (no steps on a knob or a lane).
    void tick (const SawPulseControls& c, float* out)
    {
        if (! primed) { from = c; primed = true; }
        const double fsOs = fs * kOS;
        alignas(16) float s_[kBlock];
        for (int i = 0; i < kTick; ++i)
        {
            const double fr = (double) i / kTick;
            auto lerp = [fr] (double a, double b) { return a + (b - a) * fr; };
            const double f0 = lerp (from.f0, c.f0), tn = c.tn + (double) i / fs;
            const double fe = std::exp (-tn / std::max (1.0e-3, c.fdec));
            const double fc = lerp (from.cut, c.cut) * std::pow (f0 / kRefHz, kKeyTrack) * std::pow (2.0, lerp (from.famt, c.famt) * fe);
            const double pw = std::min (0.5, std::max (0.02, lerp (from.pw, c.pw) + lerp (from.pwAmt, c.pwAmt) * std::exp (-tn / kPwDecay)));
            const double mix = lerp (from.sawMix, c.sawMix);
            f1.set (fc, 0.5411961001461970, fsOs);
            f2.set (fc, 1.3065629648763766 * (1.0 + 4.0 * lerp (from.res, c.res)), fsOs);
            const double dph = f0 / fsOs;
            for (int j = 0; j < kOS; ++j)
            {
                const double p = phase - std::floor (phase);
                const double x = mix * (2.0 * p - 1.0) + (1.0 - mix) * (p < pw ? 1.0 : -1.0) * 0.8;
                double lp, hpv, bp, lp2;
                f1.tick (x, lp, hpv, bp);
                f2.tick (lp, lp2, hpv, bp);
                s_[i * kOS + j] = (float) lp2;
                phase += dph;
            }
            phase -= std::floor (phase);
        }
        from = c;
        alignas(16) float a[kBlock / 2], b2[kBlock / 4], y[kTick];
        hb[0].process (s_, a, kBlock); hb[1].process (a, b2, kBlock / 2); hb[2].process (b2, y, kBlock / 4);
        for (int i = 0; i < kTick; ++i)
            out[i] = (float) hp[1].tick (hp[0].tick ((double) y[i]));
    }

private:
    struct Svf   // TPT state-variable filter (lab Svf): R = 1/(2Q), h = 1/(1 + 2Rg + g^2)
    {
        double s1 = 0, s2 = 0, g = 0, h = 0, R = 0;
        void set (double fc, double q, double fsOs) { g = std::tan (kPi * std::min (fc, 0.45 * fsOs) / fsOs); R = 1.0 / (2.0 * q); h = 1.0 / (1.0 + 2 * R * g + g * g); }
        void tick (double x, double& lp, double& hpv, double& bp)
        {
            hpv = (x - (2 * R + g) * s1 - s2) * h; bp = g * hpv + s1; lp = g * bp + s2; s1 = g * hpv + bp; s2 = g * bp + lp;
        }
    };
    double fs = 44100;
    int tauOs = 0;
    Halfband hb[3];
    Biquad hp[2];
    Svf f1, f2;
    double phase = 0;
    bool primed = false;
    SawPulseControls from;
};
}
