// Bass engine E: FM, two operators (phase modulation), ported from the lab (Tools/RawDubArchLab.cpp, arch 5): a sine carrier at the pitch phase-modulated by a sine at
// ratio x pitch, with an index that starts at idx0 and falls to a sustained idxS with a time constant, and that follows pitch (index x (f0 / 60 Hz)^-keyTrack).
// Generated at 8x, then the common tail (BassTail.h). No Sub Lock, no filter: the timbre is the index. The engine knows nothing about a bass: pitch, note age and its
// own controls come in; the frame owns the envelope, glide, Tone and gains. (The lead's FM is the same family but a whole voice with its own envelope: nothing shared yet.)
#pragma once
#include "BassV2Dsp.h"
#include "BassTail.h"

namespace RawDub::bassv2
{
struct FmControls
{
    double f0 = 43.65;       // Hz
    double tn = 0.0;         // seconds since the note started
    double ratio = 1.414;    // modulator / carrier frequency
    double idx0 = 1.0;       // index at the start of the note (radians of phase deviation)
    double idxS = 0.3;       // index it falls to
    double idxDecS = 0.1;    // time constant of the fall, seconds
    double idxKey = 0.0;     // the index is scaled by (f0 / 60 Hz) ^ -idxKey: 1 = higher notes are duller
    double idxAdd = 0.0;     // extra index on top (accent), already faded by the caller
};

class FmVoice
{
public:
    static constexpr double kRefHz = 60.0;

    void prepare (double sampleRate, double protectHz = 16000.0) { fs = sampleRate; tail.prepare (sampleRate, protectHz); reset(); }
    void reset() { tail.reset(); phC = phM = 0; primed = false; }
    void restartNote() { reset(); }     // clean start, as F (see AdditiveVoice::restartNote)
    double latencySamples() const { return tail.latencySamples(); }

    // one control tick: 32 output samples; controls move linearly from the previous tick's values
    void tick (const FmControls& c, float* out)
    {
        if (! primed) { from = c; primed = true; }
        const double fsOs = fs * kOS;
        alignas(16) float s_[kBlock];
        for (int i = 0; i < kTick; ++i)
        {
            const double fr = (double) i / kTick;
            auto lerp = [fr] (double a, double b) { return a + (b - a) * fr; };
            const double f0 = lerp (from.f0, c.f0), tn = c.tn + (double) i / fs, ratio = lerp (from.ratio, c.ratio);
            const double i0 = lerp (from.idx0, c.idx0), iS = lerp (from.idxS, c.idxS), dec = std::max (1.0e-3, lerp (from.idxDecS, c.idxDecS));
            const double index = (iS + (i0 - iS) * std::exp (-std::max (0.0, tn) / dec) + lerp (from.idxAdd, c.idxAdd)) * std::pow (f0 / kRefHz, -lerp (from.idxKey, c.idxKey));
            const double dph = f0 / fsOs;
            for (int j = 0; j < kOS; ++j)
            {
                s_[i * kOS + j] = (float) std::sin (2.0 * kPi * phC + index * std::sin (2.0 * kPi * phM));
                phC += dph; phC -= std::floor (phC);
                phM += ratio * dph; phM -= std::floor (phM);
            }
        }
        from = c;
        tail.process (s_, out);
    }

private:
    double fs = 44100, phC = 0, phM = 0;
    bool primed = false;
    Tail8 tail;
    FmControls from;
};
}
