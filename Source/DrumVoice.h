#pragma once
#include "KickSynth.h"
#include "SnareSynth.h"
#include "HiHatSynth.h"
#include "PercSynth.h"
#include "Sampler.h"
#include <atomic>

namespace RawDub
{
// One drum voice slot (D2, D6): the four drum engines preallocated, the sample
// layer they share (voice scope), and the index of the engine that sounds.
// The message thread changes `engine` (EditController::changeDrumEngine); the
// audio thread notices at the start of a render chunk, silences all four
// engines and covers the cut with a short decaying offset, so the switch does
// not click and the incoming engine starts clean.
struct DrumVoice
{
    DrumLayers layers;
    KickSynth kick { layers };
    SnareSynth snare { layers };
    HiHatSynth hihat { layers };
    PercSynth perc { layers };

    std::atomic<int> engine { 0 };    // DrumEngine; message thread writes

    // audio thread only
    int sounding = 0;                 // the engine last rendered
    double lastOut = 0.0;             // the slot's last output sample
    double fadeFrom = 0.0;
    int fadeLeft = 0;
    static constexpr int fadeSamples = 128;

    void prepare (double sampleRate)
    {
        kick.prepare (sampleRate);
        snare.prepare (sampleRate);
        hihat.prepare (sampleRate);
        perc.prepare (sampleRate);
    }
    void silenceAll()
    {
        kick.silence();
        snare.silence();
        hihat.silence();
        perc.silence();
    }
    void resetAllToDefaults()
    {
        kick.resetToDefaults();
        snare.resetToDefaults();
        hihat.resetToDefaults();
        perc.resetToDefaults();
    }
};
}
