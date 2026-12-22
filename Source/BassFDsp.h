// Bass engine F: additive. Ported from the lab (Tools/RawDubArchLab.cpp, arch 6): eight sine harmonics of the fundamental, each with an amplitude from a dB tilt per octave
// of harmonic number, a 4th-order rolloff on the harmonic ladder (cutoff may follow pitch), an even/odd balance, and a rise-then-decay of harmonics 2..8 after a delay
// (the higher the harmonic the faster it decays). Generated at 8x with a rotation recurrence (no trig per harmonic), then the common tail (BassTail.h).
// No Sub Lock (as lab F and D). The engine knows nothing about a bass: pitch, note age and its own controls come in; the frame owns the envelope, glide, Tone and gains.
#pragma once
#include "BassV2Dsp.h"
#include "BassTail.h"

namespace RawDub::bassv2
{
struct AdditiveControls
{
    double f0 = 43.65;      // Hz
    double tn = 0.0;        // seconds since the note started
    double tilt = 10.0;     // dB per octave of harmonic number: a_k = -tilt * log2 (k)
    double evenDb = 0.0;    // dB on the even harmonics
    double hiDecay = 0.0;   // dB/s on harmonic 8 (harmonic k: (k - 1) / 7 of it)
    double hiDelayS = 0.045;// seconds before harmonics 2..8 begin to rise
    double roHz = 300.0;    // rolloff of the ladder, at 60 Hz pitch before tracking
    double roK = 0.3;       // how much the rolloff follows pitch (0 = fixed)
};

class AdditiveVoice
{
public:
    static constexpr double kRefHz = 60.0, kHiRise = 0.010;

    void prepare (double sampleRate, double protectHz = 16000.0) { fs = sampleRate; tail.prepare (sampleRate, protectHz); reset(); }
    void reset() { tail.reset(); phase = 0; primed = false; }
    // a new note starts from a clean state: the envelope is applied after the decimation chain, so its delay lines still hold the end of the previous note
    // (full-scale, in the wrong phase) and would play it as a click at the start of the next one. (Engine D keeps that state on purpose: it is part of its anchor's onset.)
    void restartNote() { tail.reset(); phase = 0; primed = false; }
    double latencySamples() const { return tail.latencySamples(); }

    // one control tick: 32 output samples; controls move linearly from the previous tick's values
    void tick (const AdditiveControls& c, float* out)
    {
        if (! primed) { from = c; primed = true; }
        const double fsOs = fs * kOS;
        alignas(16) float s_[kBlock];
        for (int i = 0; i < kTick; ++i)
        {
            const double fr = (double) i / kTick;
            auto lerp = [fr] (double a, double b) { return a + (b - a) * fr; };
            const double f0 = lerp (from.f0, c.f0), tn = c.tn + (double) i / fs;
            const double tilt = lerp (from.tilt, c.tilt), ev = std::pow (10.0, lerp (from.evenDb, c.evenDb) / 20.0);
            const double hiDec = lerp (from.hiDecay, c.hiDecay), hiDel = lerp (from.hiDelayS, c.hiDelayS);
            const double ro = lerp (from.roHz, c.roHz) * std::pow (f0 / kRefHz, lerp (from.roK, c.roK));
            double amp[9] = { 0 };
            for (int k = 1; k <= 8; ++k)
            {
                double a = k == 1 ? 1.0 : std::pow (10.0, -tilt * std::log2 ((double) k) / 20.0);
                const double r = k * f0 / ro;
                a /= std::sqrt (1.0 + r * r * r * r);
                if (k % 2 == 0) a *= ev;
                if (k >= 2)
                {
                    const double x = (tn - hiDel) / kHiRise, rise = x <= 0 ? 0.0 : (x >= 1 ? 1.0 : 0.5 - 0.5 * std::cos (kPi * x));
                    a *= rise * std::pow (10.0, -hiDec * ((k - 1) / 7.0) * std::max (0.0, tn) / 20.0);
                }
                amp[k] = a > 1.0e-6 ? a : 0.0;
            }
            const double dph = f0 / fsOs;
            for (int j = 0; j < kOS; ++j)
            {
                const double th = 2.0 * kPi * phase, s1 = std::sin (th), c1 = std::cos (th), c2 = 2.0 * c1;
                double sPrev = 0.0, sCur = s1, y = amp[1] * s1;          // sin (k th) by the recurrence s(k+1) = 2 cos th s(k) - s(k-1)
                for (int k = 2; k <= 8; ++k) { const double sNext = c2 * sCur - sPrev; sPrev = sCur; sCur = sNext; y += amp[k] * sCur; }
                s_[i * kOS + j] = (float) y;
                phase += dph;
                phase -= std::floor (phase);
            }
        }
        from = c;
        tail.process (s_, out);
    }

private:
    double fs = 44100, phase = 0;
    bool primed = false;
    Tail8 tail;
    AdditiveControls from;
};
}
