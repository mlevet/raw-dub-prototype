// RawDubDemo - writes a starter project built from the reference-track
// measurements (SOUND_PLAN.txt), through the engine and ProjectIO
// themselves so the file is always valid for the current format:
//   build/RawDubDemo_artefacts/RawDubDemo demos/Steppers149.json [--render out.wav seconds]
// --render also plays the song through the engine offline and writes it.
//
// A ~149 BPM UK steppers sketch in the spirit of "Way Down In A Babylon":
// its transcribed bassline (REFERENCE_MEASUREMENTS.txt), C minor open-
// voiced skank on the offbeats, offbeat hats, Jungle-style ringing snare
// on 2 and 4, TNT's tuned Block on the last 16th of each beat, a short
// lead phrase, dotted-quarter delay - four sections chained in Song Mode.
// Every sound is one of the factory presets; no samples needed.

#include <JuceHeader.h>
#include "../Source/AudioEngine.h"
#include "../Source/ProjectIO.h"
#include "../Source/InstrumentPreset.h"

#include <iostream>

using namespace RawDub;

namespace
{
const InstrumentPreset& preset (const std::vector<InstrumentPreset>& presets, const char* name)
{
    for (const auto& p : presets)
        if (juce::String (p.name) == name)
            return p;
    return presets.front();
}

// pattern string: one char per 16th, '.' = rest, anything else = hit
void hits (StepPattern& pattern, const char* steps, int length)
{
    pattern.clearAll();
    pattern.setActiveLength (length);
    for (int i = 0; i < length && steps[i] != 0; ++i)
        if (steps[i] != '.')
            pattern.toggle (i);
}

// notes: semitone offsets per step, -99 = rest
void notes (StepPattern& pattern, const std::vector<int>& offsets)
{
    pattern.clearAll();
    pattern.setActiveLength ((int) offsets.size());
    for (int i = 0; i < (int) offsets.size(); ++i)
        if (offsets[(size_t) i] != -99)
        {
            pattern.toggle (i);
            pattern.setSemitoneOffset (i, offsets[(size_t) i]);
        }
}
}

int main (int argc, char* argv[])
{
    if (argc < 2)
    {
        std::cout << "Usage: RawDubDemo <out.json>\n";
        return 1;
    }

    AudioEngine engine;
    engine.setTempoBpm (149.0);

    // --- sounds: the fitted presets
    applyPreset (engine.kick, preset (kickPresets(), "Babylon"));
    applyPreset (engine.bass, preset (bassPresets(), "Babylon"));
    engine.bass.tuneHz.store (43.65f); // F1 - the bassline's root
    applyPreset (engine.skank, preset (skankPresets(), "Babylon"));
    engine.skank.tuneHz.store (261.63f); // C4, C minor
    applyPreset (engine.snare, preset (snarePresets(), "Ring"));
    applyPreset (engine.perc, preset (percPresets(), "Block"));
    applyPreset (engine.lead, preset (leadPresets(), "Flute"));
    engine.lead.tuneHz.store (392.0f); // G4
    engine.delay.syncDivision.store (5); // dotted quarter
    engine.delay.feedback.store (0.55f);
    engine.delay.toneHz.store (2200.0f);
    engine.skank.delaySend.store (0.35f);
    engine.snare.delaySend.store (0.15f);
    engine.lead.delaySend.store (0.35f);
    // mix: Babylon puts ~80% of its energy under 150 Hz - the bass and kick
    // lead, everything above sits back
    engine.perc.volume.store (0.35f);
    engine.hihat.volume.store (0.35f);
    engine.skank.volume.store (0.45f);
    engine.snare.volume.store (0.45f);
    engine.lead.volume.store (0.4f);

    // --- patterns (bank slot 0 = playing, slot 1 = the variation / silence)
    hits (engine.kickBank[0], "x...x...x...x...", 16);
    hits (engine.hihatBank[0], "..x...x...x...x.", 16);
    hits (engine.snareBank[0], "....x.......x...", 16);
    hits (engine.percBank[0], "...x...x...x...x", 16);
    // Babylon's bassline, 2 bars (REFERENCE_MEASUREMENTS.txt), offsets from F1;
    // repeated notes merged into one detached 8th
    notes (engine.bassBank[0], { 0, -99, 9, -99, 6, -99, 7, 8, 7, -99, -99, -99, 7, -99, 14, -99,
                                 13, 0, -99, -99, 2, -99, 7, -99, 5, -99, 6, -99, 1, 0, -99, -99 });
    hits (engine.skankBank[0].steps, "..x...x...x...x.", 16);
    for (int i = 0; i < 16; ++i)
        engine.skankBank[0].setChordIsMinor (i, true);
    // a short call-and-response phrase around G4 (G minor / blues notes)
    notes (engine.leadBank[0], { 0, -99, 3, -99, 5, -99, 7, -99, 10, -99, 7, -99, 5, 3, -99, -99,
                                 -99, -99, -99, -99, 12, -99, 10, -99, 7, -99, 5, -99, 3, -99, 0, -99 });
    // slot 1 of each stays empty = "this instrument is out" in a section

    // --- sections: which bank slot each instrument plays
    struct Section { int kick, bass, skank, snare, hihat, perc, lead; };
    const Section sections[] = {
        { 0, 0, 1, 1, 0, 1, 1 }, // 1 Intro: kick, bass, hats
        { 0, 0, 0, 0, 0, 0, 1 }, // 2 Main: full riddim
        { 0, 0, 0, 0, 0, 0, 0 }, // 3 Lead: full riddim + melody
        { 0, 0, 0, 1, 1, 1, 1 }, // 4 Dub: kick, bass, skank into the delay
    };
    for (int s = 0; s < 4; ++s)
    {
        const auto& sec = sections[s];
        engine.setCurrentKickPatternIndex (sec.kick);
        engine.setCurrentBassPatternIndex (sec.bass);
        engine.setCurrentSkankPatternIndex (sec.skank);
        engine.setCurrentSnarePatternIndex (sec.snare);
        engine.setCurrentHiHatPatternIndex (sec.hihat);
        engine.setCurrentPercPatternIndex (sec.perc);
        engine.setCurrentLeadPatternIndex (sec.lead);
        engine.saveCurrentAsGlobalPattern (s);
    }
    // the Dub section pushes the delay harder (a section override)
    auto& feedback = AudioEngine::getOrCreateOverride (engine.globalPatterns[3].delayOverrides, (int) DelayParamID::Feedback);
    feedback.active.store (true);
    feedback.value.store (0.75f);
    engine.setCurrentGlobalPatternSlot (1);
    engine.recallGlobalPattern (1);

    // --- song: Intro x2, Main x4, Lead x4, Dub x2, Lead x4, Intro x2
    const std::pair<int, int> song[] = { { 0, 2 }, { 1, 4 }, { 2, 4 }, { 3, 2 }, { 2, 4 }, { 0, 2 } };
    for (const auto& [slot, repeats] : song)
    {
        engine.addSongSection (slot);
        engine.songSectionAt (engine.getSongLength() - 1).repeatCount.store (repeats);
    }

    juce::File out = juce::File::getCurrentWorkingDirectory().getChildFile (argv[1]);
    out.getParentDirectory().createDirectory();
    if (! ProjectIO::save (engine, out))
    {
        std::cerr << "Could not write " << out.getFullPathName() << "\n";
        return 1;
    }
    std::cout << "Wrote " << out.getFullPathName() << "\n";

    if (argc >= 4 && juce::String (argv[2]) == "--render")
    {
        const double sampleRate = 44100.0;
        const int block = 512;
        const double seconds = argc >= 5 ? juce::String (argv[4]).getDoubleValue() : 60.0;
        engine.prepare (sampleRate, block);
        engine.requestPlaySong();
        engine.play();
        int total = (int) (seconds * sampleRate);
        juce::AudioBuffer<float> mix (2, total), chunk (2, block);
        for (int pos = 0; pos < total; pos += block)
        {
            int n = juce::jmin (block, total - pos);
            engine.renderNextBlock (chunk, n);
            for (int ch = 0; ch < 2; ++ch)
                mix.copyFrom (ch, pos, chunk, ch, 0, n);
        }
        juce::File wavFile = juce::File::getCurrentWorkingDirectory().getChildFile (argv[3]);
        wavFile.deleteFile();
        std::unique_ptr<juce::OutputStream> stream (wavFile.createOutputStream());
        auto writer = juce::WavAudioFormat().createWriterFor (stream, juce::AudioFormatWriterOptions{}.withSampleRate (sampleRate)
                                                                          .withNumChannels (2).withBitsPerSample (24));
        if (writer == nullptr)
            return 1;
        writer->writeFromAudioSampleBuffer (mix, 0, total);
        std::cout << "Rendered " << seconds << " s to " << wavFile.getFullPathName() << "\n";
    }
    return 0;
}
