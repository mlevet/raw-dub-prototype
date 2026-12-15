#include "DubDelay.h"
#include <cmath>

namespace RawDub
{
namespace
{
constexpr double bufferHeadroomMs = 2500.0; // > maxTimeMs, so Time can sit right at its ceiling with room to spare
}

void DubDelay::prepare (double newSampleRate)
{
    sampleRate = newSampleRate;
    buffer.assign ((size_t) (bufferHeadroomMs / 1000.0 * sampleRate) + 1, 0.0f);
    writeIndex = 0;
    toneState = 0.0;
}

void DubDelay::resetToDefaults()
{
    timeMs.store (350.0f);
    feedback.store (0.4f);
    toneHz.store (3000.0f);
    drive.store (0.15f);
    wet.store (0.35f);
    syncDivision.store (5);
    bypass.store (false);
}

void DubDelay::process (float* mixOut, const float* sendInput, int numSamples,
                         float feedbackAmt, float toneCutoffHz, float driveAmt, float wetAmt, float timeMsResolved)
{
    // audio-thread-owned consumption of a message-thread request - see
    // clearBuffer()'s comment in DubDelay.h.
    if (clearRequested.exchange (false))
    {
        std::fill (buffer.begin(), buffer.end(), 0.0f);
        writeIndex = 0;
        toneState = 0.0;
    }

    if (buffer.empty() || bypass.load())
        return;

    // Time arrives as knob-or-synced ms (not curve/override-resolved -
    // see class header). The other four arrive already resolved.
    double time = juce::jlimit (10.0, (double) maxTimeMs, (double) timeMsResolved);
    int delaySamples = juce::jlimit (1, (int) buffer.size() - 1, (int) (time / 1000.0 * sampleRate));
    double fb = juce::jlimit (0.0, (double) maxFeedback, (double) feedbackAmt);
    double toneCutoff = juce::jlimit (200.0, sampleRate * 0.45, (double) toneCutoffHz);
    double toneCoeff = 1.0 - std::exp (-2.0 * juce::MathConstants<double>::pi * toneCutoff / sampleRate);
    double drv = juce::jlimit (0.0, 1.0, (double) driveAmt);
    double wetLevel = juce::jlimit (0.0, 1.0, (double) wetAmt);
    int bufferSize = (int) buffer.size();

    for (int i = 0; i < numSamples; ++i)
    {
        float input = sendInput[i];

        int readIndex = writeIndex - delaySamples;
        if (readIndex < 0)
            readIndex += bufferSize;
        double delayed = (double) buffer[(size_t) readIndex];

        // Tone: one-pole lowpass, INSIDE the loop - darkens every pass,
        // not just the final output. See class comment.
        toneState += toneCoeff * (delayed - toneState);

        // Drive: tanh saturation, INSIDE the loop. Normalised by k, not by
        // tanh(k): unity gain for quiet repeats, compression for loud ones.
        // The bass-style tanh(k*x)/tanh(k) used here before had a small-
        // signal gain of ~k - at Drive 0.15 that is x2.8, so even Feedback
        // 0.4 made a loop gain above 1 and every echo grew into a drone
        // that never decayed (measured: one hit still at -21 dB after 12 s;
        // user report "delay totally out of control", 2026-12-15). Now the
        // loop gain never exceeds Feedback, so repeats always die away;
        // Drive only colours and tames the loud ones.
        double driven = toneState;
        if (drv > 0.0001)
        {
            double k = 1.0 + drv * 12.0;
            driven = std::tanh (toneState * k) / k;
        }

        double feedbackSignal = driven * fb;
        buffer[(size_t) writeIndex] = (float) (input + feedbackSignal);

        mixOut[i] += (float) (driven * wetLevel);

        writeIndex = (writeIndex + 1 == bufferSize) ? 0 : writeIndex + 1;
    }
}
}
