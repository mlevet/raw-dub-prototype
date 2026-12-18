#pragma once
#include <JuceHeader.h>
#include <atomic>
#include <map>
#include <memory>
#include <vector>

namespace RawDub
{
// Sampler building blocks - SOUND_PLAN.txt Phase 3. RawDub's own sample
// playback, used as a layer by the drums and (later phases) as a whole
// engine by Skank / Lead. The SAMPLE CONTENT is the user's: files are
// loaded from wherever they live (their recordings, licensed packs,
// Ableton's installed Core Library) and referenced by path - never
// copied into the project or the repo.

// One decoded file, mono, immutable once loaded.
struct Sample
{
    std::vector<float> data;
    double sampleRate = 44100.0;
    double rootHz = 0.0;        // pitch the file plays at natively; 0 = unknown (one-shot)
    juce::String name;          // file name without extension
};

// What an instrument plays: one sample (a one-shot) or several, each
// covering the notes nearest its own root (a multisample). Immutable.
struct SampleSet
{
    std::vector<const Sample*> zones;   // sorted by rootHz when pitched
    juce::String displayName;           // file or folder name, for the UI
    juce::String path;                  // what was loaded - saved in projects

    // the zone whose root is closest to targetHz (in semitones); zones[0]
    // for one-shots
    const Sample* zoneFor (double targetHz) const;
};

// Owns every loaded sample for the lifetime of the engine. The audio
// thread only ever sees raw `const SampleSet*` (through atomics) to
// objects this store never frees while it exists - so swapping what an
// instrument plays is one atomic store, with no lock and no chance of
// the audio thread reading freed memory. Re-loading the same path
// reuses the cached set, so the store only grows by what the user
// actually picks. load() is message-thread only (file IO).
class SampleStore
{
public:
    SampleStore();
    // A file = one-shot (root from its name if it has a note, e.g.
    // "Upright Home Piano C3"); a folder = multisample of every audio
    // file in it that has a note in its name (C3 = MIDI 60, Ableton's
    // convention), or the first audio file if none do. nullptr + error
    // message on failure.
    const SampleSet* load (const juce::File& fileOrFolder, juce::String& error);

    // "C3" / "F#1" / "Eb-1" at the end of a name -> MIDI note (C3 = 60),
    // or -1. Exposed for tests.
    static int noteFromName (const juce::String& name);

private:
    const Sample* decode (const juce::File& file, juce::String& error);
    juce::AudioFormatManager formats;
    std::vector<std::unique_ptr<Sample>> samples;
    std::map<juce::String, std::unique_ptr<SampleSet>> sets;
    static constexpr double maxSeconds = 30.0; // longer files are cut - drum hits / stabs / notes, not loops
};

// One playing sample: linear-interpolated playback at a ratio of its
// native rate, so pitch and length move together like a hardware
// sampler's Tune. A short fade at `length` (or the file's end) avoids a
// click. Monophonic: start() while playing restarts from the new hit,
// after a 2 ms crossfade-out of the old one.
class SampleVoice
{
public:
    void prepare (double sampleRate);
    // speed: 1 = native pitch/length; lengthSeconds <= 0 = play to the end
    void start (const Sample* sample, double speed, float gain, double lengthSeconds);
    void stop() { if (sample != nullptr && fadeOutRemaining == 0) fadeOutRemaining = declickSamples; } // 2 ms fade, then silent
    void kill() { sample = nullptr; fadeOutRemaining = 0; lastOut = 0.0; declickRemaining = 0; }   // at once (engine change: the caller covers the step)
    void renderAdd (double* out, int numSamples);
    bool isActive() const { return sample != nullptr; }
    // retune a playing sample (glide / vibrato on a pitched instrument)
    void setSpeed (double speed) { if (sample != nullptr) increment = speed * sample->sampleRate / sampleRate; }

private:
    double sampleRate = 44100.0;
    const Sample* sample = nullptr;
    double position = 0.0, increment = 1.0;
    double gain = 1.0;
    double endPosition = 0.0;            // in source samples
    int fadeOutRemaining = 0;            // > 0 while fading out after stop()
    int declickSamples = 88;
    double lastOut = 0.0, declickFrom = 0.0;
    int declickRemaining = 0;
};

// The "Machine" stage: the PCM drum-machine / sampler character on any
// signal. Bits = resolution (16 = off; 12 = RX5/RX7 / S950 territory).
// Crush = sample-and-hold rate in Hz (>= the real rate = off), followed by
// a lowpass at ~0.45 x Crush - the reconstruction filter a slower
// converter would have, so lowering Crush darkens as well as grains.
// Both off = the signal passes untouched, sample for sample.
class MachineStage
{
public:
    void prepare (double sampleRate);
    void process (double* buffer, int numSamples, double bits, double crushHz);
    void reset();

private:
    double sampleRate = 44100.0;
    double holdPhase = 1.0, held = 0.0;
    double lp1 = 0.0, lp2 = 0.0;
};

// What a PITCHED instrument (Skank, Lead) plays when its engine is the
// Sampler: a SampleSet plus the same message-thread bookkeeping as
// DrumLayers (path kept even when missing). A one-shot with no note in
// its name is taken to be a C3 (fallbackRootHz) - Tune then sets where
// it lands.
struct SampleSlot
{
    std::atomic<const SampleSet*> set { nullptr };
    juce::String path;    // message thread only
    juce::String error;   // message thread only
    static constexpr double fallbackRootHz = 261.626;

    bool load (SampleStore& store, const juce::File& fileOrFolder)
    {
        path = fileOrFolder.getFullPathName();
        juce::String e;
        set.store (store.load (fileOrFolder, e));
        error = e;
        return e.isEmpty();
    }
    void clear()
    {
        set.store (nullptr);
        path.clear();
        error.clear();
    }
    // playback speed for a note at targetHz, and which zone plays it
    static double speedFor (const Sample& zone, double targetHz) { return targetHz / (zone.rootHz > 0.0 ? zone.rootHz : fallbackRootHz); }
};

// Sample layer + Machine stage for a drum voice (Kick / Snare / HiHat):
// the synth renders into a double buffer, this mixes in the sample at
// its own level, scales the synth by synthLevel, runs Machine over the
// sum and adds the result to the instrument's output. With no sample
// loaded (or Sample at 0), Synth at 1 and Machine off, the output is the
// synth's own, unchanged.
struct DrumLayers
{
    std::atomic<const SampleSet*> sampleSet { nullptr };
    std::atomic<float> sampleLevel { 0.8f };  // 0-1
    std::atomic<float> sampleTune { 0.0f };   // semitones, -24..24 - pitch AND length, like a sampler's Tune
    std::atomic<float> synthLevel { 1.0f };   // 0-1 - 0 = sample only
    std::atomic<float> bits { 16.0f };        // 4-16
    std::atomic<float> crushHz { 48000.0f };  // 2000-48000

    // Message thread only. What the user picked, kept even when it can't
    // be loaded (moved/missing file) so a re-save doesn't lose the
    // reference; sampleError is non-empty while it can't be.
    juce::String samplePath;
    juce::String sampleError;
    bool loadSample (SampleStore& store, const juce::File& fileOrFolder);
    void clearSample();

    void prepare (double sampleRate);
    // resolved per-hit values (curves/overrides already applied by the caller)
    void trigger (float levelGain, float level, float tune, float synth, float bitsValue, float crush);
    // synth: this block's dry synth output (not yet scaled by Volume);
    // adds the processed sum * volume to out
    void mixAndAdd (const double* synth, float* out, int numSamples, double volume);
    bool isRinging() const { return voice.isActive(); }
    void resetToDefaults();
    // Audio thread: stops the sample voice and clears the Machine filter state (engine change)
    void silence() { voice.kill(); machine.reset(); synthGain = 1.0; bitsSnapshot = 16.0; crushSnapshot = 48000.0; }

private:
    SampleVoice voice;
    MachineStage machine;
    std::vector<double> scratch;
    double synthGain = 1.0, bitsSnapshot = 16.0, crushSnapshot = 48000.0;
};
}
