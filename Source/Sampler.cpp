#include "Sampler.h"
#include <cmath>

namespace RawDub
{
namespace
{
double midiToHz (int note) { return 440.0 * std::pow (2.0, (note - 69) / 12.0); }

bool isAudioFile (const juce::File& f)
{
    return f.hasFileExtension ("wav;aif;aiff;flac;ogg;mp3");
}
}

const Sample* SampleSet::zoneFor (double targetHz) const
{
    if (zones.empty())
        return nullptr;
    if (zones.size() == 1 || targetHz <= 0.0)
        return zones[0];

    const Sample* best = zones[0];
    double bestDistance = 1e9;
    for (auto* zone : zones)
    {
        double distance = std::abs (std::log2 (targetHz / zone->rootHz));
        if (distance < bestDistance)
        {
            bestDistance = distance;
            best = zone;
        }
    }
    return best;
}

SampleStore::SampleStore()
{
    formats.registerBasicFormats();
}

int SampleStore::noteFromName (const juce::String& name)
{
    // last whitespace/underscore/dash-separated token that looks like a
    // note: letter, optional #/b, octave (may be negative)
    auto tokens = juce::StringArray::fromTokens (name, " _", "");
    for (int i = tokens.size(); --i >= 0;)
    {
        auto t = tokens[i].trim();
        if (t.length() < 2)
            continue;
        static const int semitones[] = { 9, 11, 0, 2, 4, 5, 7 }; // A B C D E F G
        auto letter = juce::CharacterFunctions::toUpperCase (t[0]);
        if (letter < 'A' || letter > 'G')
            continue;
        int note = semitones[letter - 'A'];
        int pos = 1;
        if (t[pos] == '#') { ++note; ++pos; }
        else if (t[pos] == 'b') { --note; ++pos; }
        auto octaveText = t.substring (pos);
        if (octaveText.isEmpty() || ! octaveText.trimCharactersAtStart ("-").containsOnly ("0123456789"))
            continue;
        int octave = octaveText.getIntValue();
        return (octave + 2) * 12 + note; // C3 = 60
    }
    return -1;
}

const Sample* SampleStore::decode (const juce::File& file, juce::String& error)
{
    std::unique_ptr<juce::AudioFormatReader> reader (formats.createReaderFor (file));
    if (reader == nullptr)
    {
        error = "Can't read " + file.getFileName();
        return nullptr;
    }

    auto length = (int) juce::jmin ((juce::int64) (maxSeconds * reader->sampleRate), reader->lengthInSamples);
    juce::AudioBuffer<float> buffer ((int) reader->numChannels, length);
    reader->read (&buffer, 0, length, 0, true, true);

    auto sample = std::make_unique<Sample>();
    sample->sampleRate = reader->sampleRate;
    sample->name = file.getFileNameWithoutExtension();
    sample->data.resize ((size_t) length);
    // mono: average the channels
    for (int ch = 0; ch < buffer.getNumChannels(); ++ch)
        for (int i = 0; i < length; ++i)
            sample->data[(size_t) i] += buffer.getSample (ch, i) / (float) buffer.getNumChannels();

    int note = noteFromName (sample->name);
    sample->rootHz = note >= 0 ? midiToHz (note) : 0.0;

    samples.push_back (std::move (sample));
    return samples.back().get();
}

const SampleSet* SampleStore::load (const juce::File& fileOrFolder, juce::String& error)
{
    auto key = fileOrFolder.getFullPathName();
    if (auto it = sets.find (key); it != sets.end())
        return it->second.get();

    auto set = std::make_unique<SampleSet>();
    set->path = key;
    set->displayName = fileOrFolder.getFileName();

    if (fileOrFolder.isDirectory())
    {
        auto files = fileOrFolder.findChildFiles (juce::File::findFiles, false);
        files.sort();
        std::vector<juce::File> noted;
        juce::File firstAudio;
        for (auto& f : files)
        {
            if (! isAudioFile (f))
                continue;
            if (firstAudio == juce::File())
                firstAudio = f;
            if (noteFromName (f.getFileNameWithoutExtension()) >= 0)
                noted.push_back (f);
        }
        if (noted.empty() && firstAudio != juce::File())
            noted.push_back (firstAudio);
        if (noted.empty())
        {
            error = "No audio files in " + fileOrFolder.getFileName();
            return nullptr;
        }
        for (auto& f : noted)
            if (auto* s = decode (f, error))
                set->zones.push_back (s);
        std::sort (set->zones.begin(), set->zones.end(), [] (const Sample* a, const Sample* b) { return a->rootHz < b->rootHz; });
    }
    else if (fileOrFolder.existsAsFile())
    {
        if (auto* s = decode (fileOrFolder, error))
            set->zones.push_back (s);
    }
    else
    {
        error = "Not found: " + fileOrFolder.getFileName();
    }

    if (set->zones.empty())
        return nullptr;

    error.clear();
    auto* result = set.get();
    sets[key] = std::move (set);
    return result;
}

// ---------------------------------------------------------------- SampleVoice

void SampleVoice::prepare (double newSampleRate)
{
    sampleRate = newSampleRate;
    declickSamples = juce::jmax (1, (int) (0.002 * sampleRate));
}

void SampleVoice::start (const Sample* newSample, double speed, float newGain, double lengthSeconds)
{
    // crossfade out of whatever was playing - see renderAdd
    declickFrom = lastOut;
    declickRemaining = isActive() ? declickSamples : 0;

    sample = (newSample != nullptr && ! newSample->data.empty()) ? newSample : nullptr;
    if (sample == nullptr)
        return;

    position = 0.0;
    increment = speed * sample->sampleRate / sampleRate;
    gain = newGain;
    double total = (double) sample->data.size() - 1.0;
    endPosition = lengthSeconds > 0.0 ? juce::jmin (total, lengthSeconds * sample->sampleRate * speed) : total;
    fadeOutRemaining = 0;
}

void SampleVoice::renderAdd (double* out, int numSamples)
{
    for (int i = 0; i < numSamples; ++i)
    {
        double value = 0.0;
        if (sample != nullptr)
        {
            auto index = (size_t) position;
            double frac = position - (double) index;
            const auto& d = sample->data;
            value = (d[index] + frac * (d[juce::jmin (index + 1, d.size() - 1)] - d[index])) * gain;

            // fade over the last declickSamples output samples before the end
            double remainingOut = (endPosition - position) / increment;
            if (remainingOut < declickSamples)
                value *= juce::jmax (0.0, remainingOut / declickSamples);
            bool finished = false;
            if (fadeOutRemaining > 0)
            {
                value *= (double) fadeOutRemaining / declickSamples;
                finished = --fadeOutRemaining == 0;
            }

            position += increment;
            if (finished || position >= endPosition)
                sample = nullptr;
        }

        if (declickRemaining > 0)
            value += declickFrom * (double) declickRemaining-- / declickSamples;

        lastOut = value;
        out[i] += value;
    }
}

// ---------------------------------------------------------------- MachineStage

void MachineStage::prepare (double newSampleRate)
{
    sampleRate = newSampleRate;
    reset();
}

void MachineStage::reset()
{
    holdPhase = 1.0;
    held = lp1 = lp2 = 0.0;
}

void MachineStage::process (double* buffer, int numSamples, double bits, double crushHz)
{
    bool quantize = bits < 15.99;
    bool crush = crushHz < sampleRate * 0.999;
    if (! quantize && ! crush)
        return;

    double steps = std::pow (2.0, juce::jlimit (2.0, 16.0, bits) - 1.0);
    double holdIncrement = crush ? juce::jlimit (0.0, 1.0, crushHz / sampleRate) : 1.0;
    // two one-pole lowpasses at ~0.45 x crush rate - the reconstruction filter
    double cutoff = juce::jmin (0.45 * crushHz, 0.45 * sampleRate);
    double coeff = 1.0 - std::exp (-2.0 * juce::MathConstants<double>::pi * cutoff / sampleRate);

    for (int i = 0; i < numSamples; ++i)
    {
        double x = buffer[i];
        if (crush)
        {
            holdPhase += holdIncrement;
            if (holdPhase >= 1.0)
            {
                holdPhase -= 1.0;
                held = x;
            }
            x = held;
        }
        if (quantize)
            x = std::round (juce::jlimit (-1.0, 1.0, x) * steps) / steps;
        if (crush)
        {
            lp1 += coeff * (x - lp1);
            lp2 += coeff * (lp1 - lp2);
            x = lp2;
        }
        buffer[i] = x;
    }
}

// ---------------------------------------------------------------- DrumLayers

void DrumLayers::prepare (double sampleRate)
{
    voice.prepare (sampleRate);
    machine.prepare (sampleRate);
}

bool DrumLayers::loadSample (SampleStore& store, const juce::File& fileOrFolder)
{
    samplePath = fileOrFolder.getFullPathName();
    juce::String error;
    sampleSet.store (store.load (fileOrFolder, error));
    sampleError = error;
    return error.isEmpty();
}

void DrumLayers::clearSample()
{
    sampleSet.store (nullptr);
    samplePath.clear();
    sampleError.clear();
}

void DrumLayers::resetToDefaults()
{
    clearSample();
    sampleLevel.store (0.8f);
    sampleTune.store (0.0f);
    synthLevel.store (1.0f);
    bits.store (16.0f);
    crushHz.store (48000.0f);
}

void DrumLayers::trigger (float levelGain, float level, float tune, float synth, float bitsValue, float crush)
{
    synthGain = juce::jlimit (0.0, 1.0, (double) synth);
    bitsSnapshot = (double) bitsValue;
    crushSnapshot = (double) crush;

    const auto* set = sampleSet.load();
    const Sample* sample = set != nullptr ? set->zoneFor (0.0) : nullptr;
    if (sample == nullptr || level <= 0.0f)
        return;
    voice.start (sample, std::pow (2.0, juce::jlimit (-24.0, 24.0, (double) tune) / 12.0), level * levelGain, 0.0);
}

void DrumLayers::mixAndAdd (const double* synth, float* out, int numSamples, double volume)
{
    bool machineOn = bitsSnapshot < 15.99 || crushSnapshot < 47999.0;
    if (! voice.isActive() && synthGain == 1.0 && ! machineOn)
    {
        // the plain synth path, exactly as before these layers existed
        for (int i = 0; i < numSamples; ++i)
            out[i] += (float) (synth[i] * volume);
        return;
    }

    if ((int) scratch.size() < numSamples)
        scratch.resize ((size_t) numSamples); // only if a block is bigger than prepare's reservation
    for (int i = 0; i < numSamples; ++i)
        scratch[(size_t) i] = synth[i] * synthGain;
    voice.renderAdd (scratch.data(), numSamples);
    machine.process (scratch.data(), numSamples, bitsSnapshot, crushSnapshot);
    for (int i = 0; i < numSamples; ++i)
        out[i] += (float) (scratch[(size_t) i] * volume);
}
}
