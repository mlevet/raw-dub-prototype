#pragma once
#include "KickSynth.h"
#include "SnareSynth.h"
#include "HiHatSynth.h"
#include "PercSynth.h"
#include "ClapSynth.h"
#include "BlockSynth.h"
#include "ShakerSynth.h"
#include "HatSynth.h"
#include "CymbalSynth.h"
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
    ClapSynth clap { layers };
    BlockSynth block { layers };
    ShakerSynth shaker { layers };
    HatSynth hat { layers };
    CymbalSynth cymbal { layers };

    std::atomic<int> engine { 0 };    // DrumEngine; message thread writes

    // Phase C: what the DRUMS page shows. `used` = the slot is a voice of the project (a row on the board),
    // whether or not it holds notes. `name` is written once when the voice is created (or renamed) and
    // never follows presets or parameters; message thread only. `chokeGroup`: 0 none, 1 A, 2 B (read by
    // the audio thread when a hit starts).
    std::atomic<bool> used { false };
    std::atomic<int> chokeGroup { 0 };
    // Index in drumCatalogue() of the sound this voice was last given (-1 none). A label, not the sound: the
    // knobs stay the truth and may have been edited since. Only the index in this build; projects store the
    // catalogue id string (ProjectIO). Message thread only.
    std::atomic<int> sound { -1 };
    juce::String name;
    static constexpr int maxNameLength = 10;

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
        clap.prepare (sampleRate);
        block.prepare (sampleRate);
        shaker.prepare (sampleRate);
        hat.prepare (sampleRate);
        cymbal.prepare (sampleRate);
    }
    void silenceAll()
    {
        kick.silence();
        snare.silence();
        hihat.silence();
        perc.silence();
        clap.silence();
        block.silence();
        shaker.silence();
        hat.silence();
        cymbal.silence();
    }
    void resetAllToDefaults()
    {
        sound.store (-1);
        kick.resetToDefaults();
        snare.resetToDefaults();
        hihat.resetToDefaults();
        perc.resetToDefaults();
        clap.resetEngineToDefaults();
        block.resetEngineToDefaults();
        shaker.resetEngineToDefaults();
        hat.resetEngineToDefaults();
        cymbal.resetEngineToDefaults();
    }
};
}
