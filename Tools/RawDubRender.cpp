// RawDubRender - offline, command-line renderer for a single instrument.
//
// Drives the exact same synth classes the app uses (no AudioEngine, no
// GUI), so a sound change can be rendered to WAV and measured against
// the reference tracks with tools/analysis/rawdub_analysis.py - see
// SOUND_PLAN.txt, Phase 0. Output is the instrument's dry signal only:
// no delay send, no master stage.
//
// Usage:
//   RawDubRender <kick|bass|skank|snare|hihat> <out.wav> [options] [param=value ...]
//
// Options:
//   --bpm <n>         tempo, steps are 16th notes (default 149)
//   --pattern <str>   one char per 16th step: x = hit, . = rest (default per instrument)
//   --notes <a,b,..>  semitone offset per HIT, cycled (bass/kick/skank only, default 0)
//   --loops <n>       how many times the pattern plays (default 2)
//   --tail <sec>      extra silence rendered after the last step (default 1)
//   --sr <n>          sample rate (default 44100)
//   --preset <name>   kick / bass / skank / snare: apply a factory preset first (params given
//                     after it on the command line still override it)
//   --sample <path>   kick/snare/hihat: load a one-shot into the sample
//                     layer (sampleLevel/sampleTune/synthLevel/bits/crush);
//                     skank: what its Sampler engine (engine=1) plays
//                     (a file, or a folder of noted files)
//   --delay-send <x>  also run the output through DubDelay with this send
//                     (0-1); the delay's own knobs via delay.sync=<0-6>,
//                     delay.time=<ms>, delay.feedback, delay.tone,
//                     delay.drive, delay.wet (DubDelay defaults otherwise)
//
// Params are the synth's own atomics, by short name - run with no
// arguments to list them per instrument.
//
// Example:
//   RawDubRender kick /tmp/kick.wav --pattern x...x...x...x... tune=55 decay=150

#include <JuceHeader.h>
#include "../Source/KickSynth.h"
#include "../Source/BassSynth.h"
#include "../Source/SkankSynth.h"
#include "../Source/SnareSynth.h"
#include "../Source/HiHatSynth.h"
#include "../Source/PercSynth.h"
#include "../Source/LeadSynth.h"
#include "../Source/InstrumentPreset.h"
#include "../Source/DubDelay.h"

#include <functional>
#include <iostream>
#include <map>

using namespace RawDub;

namespace
{
using ParamMap = std::map<juce::String, std::function<void (float)>>;

template <typename T>
std::function<void (float)> setter (std::atomic<T>& a)
{
    return [&a] (float v) { a.store ((T) v); };
}

struct Instrument
{
    ParamMap params;
    juce::String defaultPattern;
    std::function<void (int semitoneOffset)> trigger;
    std::function<void (float*, int)> renderAdd;
};

void printUsage (const std::map<juce::String, Instrument>& instruments)
{
    std::cout << "Usage: RawDubRender <instrument> <out.wav> [--bpm n] [--pattern x...] [--notes 0,7,..]\n"
                 "                    [--loops n] [--tail sec] [--sr n] [--preset name] [param=value ...]\n\nParams:\n";
    for (auto& [name, inst] : instruments)
    {
        std::cout << "  " << name << ":";
        for (auto& [p, _] : inst.params)
            std::cout << " " << p;
        std::cout << "  (default pattern " << inst.defaultPattern << ")\n";
    }
}
}

int main (int argc, char* argv[])
{
    KickSynth kick;
    BassSynth bass;
    SkankSynth skank;
    SnareSynth snare;
    HiHatSynth hihat;
    PercSynth perc;
    LeadSynth lead;

    // The synths hold no mix state any more: each tool voice keeps its own
    // fader level (what the engine's MixStrip would hold) and passes it as
    // the gain to renderAdd. "volume=" sets it.
    std::atomic<float> kickVol { defaultMixLevel (VoiceId::Kick) }, bassVol { defaultMixLevel (VoiceId::Bass) },
                       skankVol { defaultMixLevel (VoiceId::Skank) }, snareVol { defaultMixLevel (VoiceId::Snare) },
                       hihatVol { defaultMixLevel (VoiceId::HiHat) }, percVol { defaultMixLevel (VoiceId::Perc) },
                       leadVol { defaultMixLevel (VoiceId::Lead) };

    std::map<juce::String, Instrument> instruments;

    instruments["kick"] = { { { "tune", setter (*kick.getParam (KickParamID::Tune)) }, { "punch", setter (*kick.getParam (KickParamID::Punch)) },
                              { "decay", setter (*kick.getParam (KickParamID::Decay)) }, { "drive", setter (*kick.getParam (KickParamID::Drive)) },
                              { "cutoff", setter (*kick.getParam (KickParamID::Cutoff)) }, { "resonance", setter (*kick.getParam (KickParamID::Resonance)) },
                              { "sweep", setter (*kick.getParam (KickParamID::Sweep)) }, { "attack", setter (*kick.getParam (KickParamID::Attack)) },
                              { "hold", setter (*kick.getParam (KickParamID::Hold)) }, { "knockLevel", setter (*kick.getParam (KickParamID::KnockLevel)) },
                              { "knockTune", setter (*kick.getParam (KickParamID::KnockTune)) }, { "knockDecay", setter (*kick.getParam (KickParamID::KnockDecay)) },
                              { "click", setter (*kick.getParam (KickParamID::Click)) }, { "asym", setter (*kick.getParam (KickParamID::Asym)) },
                              { "sampleLevel", setter (kick.layers.sampleLevel) }, { "sampleTune", setter (kick.layers.sampleTune) },
                              { "synthLevel", setter (kick.layers.synthLevel) }, { "bits", setter (kick.layers.bits) },
                              { "crush", setter (kick.layers.crushHz) },
                              { "volume", setter (kickVol) } },
                            "x...x...x...x...",
                            [&] (int st) { kick.trigger (st); },
                            [&] (float* o, int n) { kick.renderAdd (o, n, (double) kickVol.load()); } };

    instruments["bass"] = { { { "tune", setter (bass.tuneHz) }, { "drive", setter (bass.drive) },
                              { "cutoff", setter (bass.cutoffHz) }, { "resonance", setter (bass.resonance) },
                              { "length", setter (bass.decayMs) }, { "am", setter (bass.useAMMode) },
                              { "amRatio", setter (bass.amRatio) }, { "amDepth", setter (bass.amDepth) },
                              { "pitchEnvAmount", setter (bass.pitchEnvAmount) }, { "pitchEnvDecay", setter (bass.pitchEnvDecayMs) },
                              { "filterEnvAmount", setter (bass.filterEnvAmount) }, { "filterEnvDecay", setter (bass.filterEnvDecayMs) },
                              { "driveTransient", setter (bass.driveTransientAmount) }, { "volume", setter (bassVol) },
                              { "engine", setter (bass.engine) }, { "legato", setter (bass.legato) },
                              { "warmth", setter (bass.warmth) }, { "color", setter (bass.color) },
                              { "colorEnv", setter (bass.colorEnv) }, { "colorDecay", setter (bass.colorDecayMs) },
                              { "sub", setter (bass.sub) }, { "ratio", setter (bass.ratio) },
                              { "feedback", setter (bass.feedback) }, { "glide", setter (bass.glideMs) },
                              { "drift", setter (bass.driftCents) } },
                            "x.x.x.x.x.x.x.x.",
                            [&] (int st) { bass.trigger (st); },
                            [&] (float* o, int n) { bass.renderAdd (o, n, (double) bassVol.load()); } };

    instruments["skank"] = { { { "tune", setter (skank.tuneHz) }, { "sawMix", setter (skank.sawMix) },
                               { "decay", setter (skank.decayMs) }, { "drive", setter (skank.drive) },
                               { "minor", setter (skank.minorChord) }, { "volume", setter (skankVol) },
                               { "engine", setter (skank.engine) }, { "open", setter (skank.openVoicing) },
                               { "cutoff", setter (skank.cutoffHz) }, { "resonance", setter (skank.resonance) },
                               { "color", setter (skank.color) } },
                             "....x.......x...",
                             [&] (int st) { skank.triggerChord (st); },
                             [&] (float* o, int n) { skank.renderAdd (o, n, (double) skankVol.load()); } };

    instruments["snare"] = { { { "tune", setter (snare.tuneHz) }, { "noiseMix", setter (snare.noiseMix) },
                               { "cutoff", setter (snare.cutoffHz) }, { "resonance", setter (snare.resonance) },
                               { "decay", setter (snare.decayMs) }, { "drive", setter (snare.drive) },
                               { "sampleLevel", setter (snare.layers.sampleLevel) }, { "sampleTune", setter (snare.layers.sampleTune) },
                               { "synthLevel", setter (snare.layers.synthLevel) }, { "bits", setter (snare.layers.bits) },
                               { "crush", setter (snare.layers.crushHz) }, { "volume", setter (snareVol) },
                               { "engine", setter (snare.engine) }, { "modeSet", setter (snare.modeSet) },
                               { "ring", setter (snare.ringMs) }, { "crack", setter (snare.crack) } },
                             "....x.......x...",
                             [&] (int) { snare.trigger(); },
                             [&] (float* o, int n) { snare.renderAdd (o, n, (double) snareVol.load()); } };

    instruments["hihat"] = { { { "cutoff", setter (hihat.cutoffHz) }, { "resonance", setter (hihat.resonance) },
                               { "decay", setter (hihat.decayMs) }, { "drive", setter (hihat.drive) },
                               { "sampleLevel", setter (hihat.layers.sampleLevel) }, { "sampleTune", setter (hihat.layers.sampleTune) },
                               { "synthLevel", setter (hihat.layers.synthLevel) }, { "bits", setter (hihat.layers.bits) },
                               { "crush", setter (hihat.layers.crushHz) }, { "volume", setter (hihatVol) } },
                             "..x...x...x...x.",
                             [&] (int) { hihat.trigger(); },
                             [&] (float* o, int n) { hihat.renderAdd (o, n, (double) hihatVol.load()); } };

    instruments["perc"] = { { { "tune", setter (perc.tuneHz) }, { "ring", setter (perc.ringMs) }, { "crack", setter (perc.crack) },
                              { "noiseMix", setter (perc.noiseMix) }, { "decay", setter (perc.decayMs) }, { "drive", setter (perc.drive) },
                              { "cutoff", setter (perc.cutoffHz) }, { "modeSet", setter (perc.modeSet) }, { "volume", setter (percVol) },
                              { "sampleLevel", setter (perc.layers.sampleLevel) }, { "sampleTune", setter (perc.layers.sampleTune) },
                              { "synthLevel", setter (perc.layers.synthLevel) }, { "bits", setter (perc.layers.bits) },
                              { "crush", setter (perc.layers.crushHz) } },
                            "...x...x...x...x",
                            [&] (int) { perc.trigger(); },
                            [&] (float* o, int n) { perc.renderAdd (o, n, (double) percVol.load()); } };

    {
        ParamMap leadParams { { "engine", setter (lead.engine) }, { "legato", setter (lead.legato) }, { "volume", setter (leadVol) } };
        const std::pair<const char*, LeadParamID> names[] = {
            { "tune", LeadParamID::Tune }, { "color", LeadParamID::Color }, { "colorEnv", LeadParamID::ColorEnv },
            { "ratio", LeadParamID::Ratio }, { "cutoff", LeadParamID::Cutoff }, { "resonance", LeadParamID::Resonance },
            { "filterEnv", LeadParamID::FilterEnv }, { "attack", LeadParamID::Attack }, { "length", LeadParamID::Length },
            { "release", LeadParamID::Release }, { "glide", LeadParamID::Glide }, { "vibratoDepth", LeadParamID::VibratoDepth },
            { "vibratoRate", LeadParamID::VibratoRate }, { "drive", LeadParamID::Drive } };
        for (const auto& [name, id] : names)
            leadParams[name] = setter (*lead.getParam (id));
        instruments["lead"] = { leadParams, "x...x.x...x.x...",
                                [&] (int st) { lead.trigger (st); },
                                [&] (float* o, int n) { lead.renderAdd (o, n, (double) leadVol.load()); } };
    }

    if (argc < 3 || instruments.count (argv[1]) == 0)
    {
        printUsage (instruments);
        return 1;
    }

    auto& inst = instruments[argv[1]];
    juce::File outFile = juce::File::getCurrentWorkingDirectory().getChildFile (argv[2]);

    double bpm = 149.0, tailSeconds = 1.0, sampleRate = 44100.0, delaySend = 0.0;
    SampleStore samples;
    std::map<juce::String, DrumLayers*> drumLayers { { "kick", &kick.layers }, { "snare", &snare.layers }, { "hihat", &hihat.layers },
                                                     { "perc", &perc.layers } };
    DubDelay delay;
    std::map<juce::String, std::function<void (float)>> delayParams {
        { "delay.sync", [&] (float v) { delay.syncDivision.store ((int) v); } }, { "delay.time", setter (delay.timeMs) },
        { "delay.feedback", setter (delay.feedback) }, { "delay.tone", setter (delay.toneHz) },
        { "delay.drive", setter (delay.drive) }, { "delay.wet", setter (delay.wet) } };
    int loops = 2;
    juce::String pattern = inst.defaultPattern;
    juce::Array<int> notes { 0 };

    for (int i = 3; i < argc; ++i)
    {
        juce::String arg (argv[i]);
        auto next = [&]() -> juce::String { return (i + 1 < argc) ? juce::String (argv[++i]) : juce::String(); };

        if (arg == "--bpm")          bpm = next().getDoubleValue();
        else if (arg == "--pattern") pattern = next();
        else if (arg == "--loops")   loops = juce::jmax (1, next().getIntValue());
        else if (arg == "--tail")    tailSeconds = juce::jmax (0.0, next().getDoubleValue());
        else if (arg == "--sr")      sampleRate = next().getDoubleValue();
        else if (arg == "--delay-send") delaySend = next().getDoubleValue();
        else if (arg == "--sample")
        {
            auto path = next();
            auto file = juce::File::getCurrentWorkingDirectory().getChildFile (path);
            if (juce::String (argv[1]) == "lead")
            {
                if (! lead.sample.load (samples, file))
                {
                    std::cerr << "Can't load sample: " << lead.sample.error << "\n";
                    return 1;
                }
                continue;
            }
            if (juce::String (argv[1]) == "skank")
            {
                if (! skank.sample.load (samples, file))
                {
                    std::cerr << "Can't load sample: " << skank.sample.error << "\n";
                    return 1;
                }
                continue;
            }
            auto layers = drumLayers.find (argv[1]);
            if (layers == drumLayers.end() || ! layers->second->loadSample (samples, file))
            {
                std::cerr << "Can't load sample for " << argv[1] << ": " << (layers == drumLayers.end() ? juce::String ("not a drum") : layers->second->sampleError) << "\n";
                return 1;
            }
        }
        else if (arg == "--preset")
        {
            auto name = next();
            bool isKick = juce::String (argv[1]) == "kick", isBass = juce::String (argv[1]) == "bass", isSkank = juce::String (argv[1]) == "skank",
                 isSnare = juce::String (argv[1]) == "snare", isLead = juce::String (argv[1]) == "lead";
            const auto& presets = isKick ? kickPresets() : (isSkank ? skankPresets() : (isSnare ? snarePresets() : (isLead ? leadPresets() : bassPresets())));
            const InstrumentPreset* found = nullptr;
            for (const auto& preset : presets)
                if (name.equalsIgnoreCase (preset.name))
                    found = &preset;
            if ((! isKick && ! isBass && ! isSkank && ! isSnare && ! isLead) || found == nullptr)
            {
                std::cerr << "Unknown preset (kick / bass / skank only; this instrument's:";
                for (const auto& preset : presets)
                    std::cerr << " " << preset.name;
                std::cerr << ")\n";
                return 1;
            }
            if (isKick)
                applyPreset (kick, *found);
            else if (isSkank)
                applyPreset (skank, *found);
            else if (isSnare)
                applyPreset (snare, *found);
            else if (isLead)
                applyPreset (lead, *found);
            else
                applyPreset (bass, *found);
        }
        else if (arg == "--notes")
        {
            notes.clear();
            for (auto& n : juce::StringArray::fromTokens (next(), ",", ""))
                notes.add (n.trim().getIntValue());
            if (notes.isEmpty())
                notes.add (0);
        }
        else if (arg.contains ("="))
        {
            auto name = arg.upToFirstOccurrenceOf ("=", false, false);
            if (auto d = delayParams.find (name); d != delayParams.end())
            {
                d->second (arg.fromFirstOccurrenceOf ("=", false, false).getFloatValue());
                continue;
            }
            auto it = inst.params.find (name);
            if (it == inst.params.end())
            {
                std::cerr << "Unknown param for " << argv[1] << ": " << name << "\n";
                return 1;
            }
            it->second (arg.fromFirstOccurrenceOf ("=", false, false).getFloatValue());
        }
        else
        {
            std::cerr << "Unknown argument: " << arg << "\n";
            return 1;
        }
    }

    if (bpm <= 0.0 || sampleRate <= 0.0 || pattern.isEmpty())
    {
        std::cerr << "Invalid --bpm, --sr or --pattern\n";
        return 1;
    }

    kick.prepare (sampleRate);
    bass.prepare (sampleRate);
    skank.prepare (sampleRate);
    snare.prepare (sampleRate);
    hihat.prepare (sampleRate);
    perc.prepare (sampleRate);
    lead.prepare (sampleRate);

    // same step length as AudioEngine::samplesPerStep (16th notes),
    // accumulated in double so long renders don't drift
    const double samplesPerStep = sampleRate / ((bpm / 60.0) * 4.0);
    const int totalSteps = pattern.length() * loops;
    const int totalSamples = (int) std::ceil (samplesPerStep * totalSteps + tailSeconds * sampleRate);

    juce::AudioBuffer<float> buffer (1, totalSamples);
    buffer.clear();
    float* out = buffer.getWritePointer (0);

    int hitIndex = 0;
    for (int step = 0; step < totalSteps; ++step)
    {
        int start = (int) std::llround (step * samplesPerStep);
        int end = (step + 1 < totalSteps) ? (int) std::llround ((step + 1) * samplesPerStep) : totalSamples;

        if (pattern[step % pattern.length()] == 'x')
            inst.trigger (notes[hitIndex++ % notes.size()]);

        inst.renderAdd (out + start, end - start);
    }

    if (delaySend > 0.0)
    {
        // same time resolution as AudioEngine::resolveDelayTimeMs
        int division = juce::jlimit (0, DubDelay::numSyncDivisions - 1, delay.syncDivision.load());
        float timeMs = division == 0 ? delay.timeMs.load() : (float) (DubDelay::syncDivisionSteps[division] * 60000.0 / bpm / 4.0);
        delay.prepare (sampleRate);
        std::vector<float> send ((size_t) totalSamples);
        for (int i = 0; i < totalSamples; ++i)
            send[(size_t) i] = out[i] * (float) delaySend;
        delay.process (out, send.data(), totalSamples, delay.feedback.load(), delay.toneHz.load(), delay.drive.load(), delay.wet.load(), timeMs);
        std::cout << "Delay: " << timeMs << " ms\n";
    }

    outFile.deleteFile();
    juce::WavAudioFormat wav;
    std::unique_ptr<juce::OutputStream> stream (outFile.createOutputStream());
    if (stream == nullptr)
    {
        std::cerr << "Cannot write " << outFile.getFullPathName() << "\n";
        return 1;
    }

    auto options = juce::AudioFormatWriterOptions{}.withSampleRate (sampleRate).withNumChannels (1).withBitsPerSample (24);
    auto writer = wav.createWriterFor (stream, options); // takes ownership of stream on success
    if (writer == nullptr)
        return 1;

    writer->writeFromAudioSampleBuffer (buffer, 0, totalSamples);
    std::cout << "Wrote " << outFile.getFullPathName() << " (" << totalSamples / sampleRate << " s, peak "
              << juce::Decibels::gainToDecibels (buffer.getMagnitude (0, totalSamples)) << " dBFS)\n";
    return 0;
}
