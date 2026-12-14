#pragma once
#include <JuceHeader.h>
#include <array>
#include <cmath>

namespace RawDub
{
// Tuned, ringing percussion - SOUND_PLAN.txt Phase 6. A bank of up to six
// two-pole resonators ("modes") struck by one impulse: the woody snare of
// TNT Roots (modes 332-664 Hz + 1.6-1.9 kHz) and the ringing, barely-
// noisy snare of Jungle Dub (~814 / 968 / 1130 / 1236 / 1800 Hz, -40 dB
// only after ~470 ms) are both this, with different mode sets and ring
// times (REFERENCE_MEASUREMENTS.txt). Used by the Snare's Modal engine and
// the Perc voice.

// Frequency ratios (to the first mode) and relative strengths. Wood and
// Ring are the two measured snares; Skin (Bessel membrane modes), Block
// and Bell are the classic tuned-percussion shapes for the Perc voice.
struct ModeSet
{
    const char* name;
    int count;
    std::array<double, 6> ratios;
    std::array<double, 6> gains;
};

inline constexpr int numModeSets = 5;
inline const ModeSet modeSets[numModeSets] = {
    // TNT's snare, isolated (snare beats minus other beats): 332, 367,
    // 664 Hz body + 1568 / 1760 / 1864 Hz ring, strongest at 1568
    { "Wood",  6, { 1.0, 1.105, 2.0, 4.72, 5.30, 5.61 },   { 0.71, 0.23, 0.24, 1.0, 0.4, 0.28 } },
    // Jungle Dub's: 814 / 968 / 1136 / 1236 / 1797 Hz
    // (ratios start at 2: the Snare's Tune range ends at 500 Hz, so Ring is
    // tuned by the octave below its lowest mode - Tune 406 = 812 Hz)
    { "Ring",  5, { 2.0, 2.378, 2.776, 3.036, 4.416, 0 },  { 1.0, 0.95, 0.4, 0.35, 0.45, 0 } },
    { "Skin",  6, { 1.0, 1.593, 2.136, 2.296, 2.653, 2.918 }, { 1.0, 0.6, 0.45, 0.35, 0.3, 0.25 } },
    { "Block", 3, { 1.0, 2.57, 4.43, 0, 0, 0 },            { 1.0, 0.5, 0.3, 0, 0, 0 } },
    { "Bell",  4, { 1.0, 2.76, 5.40, 8.93, 0, 0 },         { 1.0, 0.6, 0.4, 0.25, 0, 0 } },
};

class ModalBank
{
public:
    void prepare (double newSampleRate) { sampleRate = newSampleRate; }

    // Strike: modes of `set` above baseHz, each ringing ringSeconds (a
    // time constant; higher modes ring a little shorter, as real bars and
    // membranes do). Modes above ~0.45 x the sample rate are dropped.
    // State is NOT cleared: a fast re-strike adds to what still rings.
    void strike (int setIndex, double baseHz, double ringSeconds, double gain)
    {
        const auto& set = modeSets[juce::jlimit (0, numModeSets - 1, setIndex)];
        numModes = 0;
        for (int m = 0; m < set.count; ++m)
        {
            double hz = baseHz * set.ratios[(size_t) m];
            if (hz >= sampleRate * 0.45)
                break;
            double w = 2.0 * juce::MathConstants<double>::pi * hz / sampleRate;
            double tau = juce::jmax (0.002, ringSeconds / std::sqrt (set.ratios[(size_t) m]));
            double r = std::exp (-1.0 / (tau * sampleRate));
            auto& mode = modes[(size_t) numModes++];
            mode.a1 = 2.0 * r * std::cos (w);
            mode.a2 = -r * r;
            // x sin(w): unit-amplitude ring for a unit impulse at any pitch
            mode.pending = gain * set.gains[(size_t) m] * std::sin (w);
        }
    }

    double process()
    {
        double out = 0.0;
        for (int m = 0; m < numModes; ++m)
        {
            auto& mode = modes[(size_t) m];
            double y = mode.a1 * mode.y1 + mode.a2 * mode.y2 + mode.pending;
            mode.pending = 0.0;
            if (! std::isfinite (y))
                y = 0.0;
            mode.y2 = mode.y1;
            mode.y1 = y;
            out += y;
        }
        return out;
    }

    // true while anything is still audible (for the voice's own stop logic)
    bool isRinging() const
    {
        for (int m = 0; m < numModes; ++m)
            if (std::abs (modes[(size_t) m].y1) > 1.0e-4 || std::abs (modes[(size_t) m].y2) > 1.0e-4)
                return true;
        return false;
    }

private:
    struct Mode
    {
        double a1 = 0.0, a2 = 0.0, y1 = 0.0, y2 = 0.0, pending = 0.0;
    };
    std::array<Mode, 6> modes;
    int numModes = 0;
    double sampleRate = 44100.0;
};

// The hard transient on top of a struck drum - a ~1.5 ms high-passed
// noise burst (Jungle Dub's snare peaks 1.5-6 kHz at 0 ms, with almost no
// air above 6 kHz, hence the gentle lowpass too).
class CrackBurst
{
public:
    void prepare (double newSampleRate)
    {
        sampleRate = newSampleRate;
        hpCoeff = 1.0 - std::exp (-2.0 * juce::MathConstants<double>::pi * 1500.0 / sampleRate);
        lpCoeff = 1.0 - std::exp (-2.0 * juce::MathConstants<double>::pi * 6000.0 / sampleRate);
    }
    void strike (double level) { amount = level; t = 0.0; noise.setSeed (0xc4ac); }
    double process()
    {
        if (amount <= 0.0 || t > 0.02)
            return 0.0;
        double n = noise.nextDouble() * 2.0 - 1.0;
        hpState += hpCoeff * (n - hpState);
        double high = n - hpState;
        lpState += lpCoeff * (high - lpState);
        double env = std::exp (-t / 0.0015);
        t += 1.0 / sampleRate;
        return lpState * env * amount * 2.5;
    }

private:
    double sampleRate = 44100.0, hpCoeff = 0.2, lpCoeff = 0.5, hpState = 0.0, lpState = 0.0;
    double amount = 0.0, t = 1.0;
    juce::Random noise;
};
}
