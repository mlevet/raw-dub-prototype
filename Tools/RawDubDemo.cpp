// RawDubDemo - writes starter projects built from the reference-track
// measurements (SOUND_PLAN.txt), through the engine and ProjectIO
// themselves so the files are always valid for the current format:
//   build/RawDubDemo_artefacts/RawDubDemo <style> demos/<name>.json [--render out.wav seconds]
// --render also plays the song through the engine offline and writes it.
//
// Styles (every sound is a factory preset; no samples needed):
//   steppers - ~149 BPM UK steppers in the spirit of "Way Down In A
//              Babylon": its transcribed bassline, open C minor skank,
//              four-to-the-floor with 16th hats in dynamics, fills.
//   roots    - 76 BPM one-drop in the spirit of Alpha & Omega's "Solomon
//              And Sheba": legato C2 pedal roll with drift, organ bubble,
//              rim on 3, melodica phrases.
//   heavy    - 66 BPM heavy dub: TNT-style bass down to B0, rockers kick,
//              ringing Jungle snare, horns, long dub sections where
//              instruments drop in and out.
//
// Writing notes: dub uses the delay as an instrument, not a blanket -
// sends are "throws" (one hit sent, then cut) drawn as Delay Send curves
// on the patterns, with a moderate Feedback that always decays; only the
// dub sections push Feedback up, as a section override.

#include <JuceHeader.h>
#include "../Source/AudioEngine.h"
#include "../Source/ProjectIO.h"
#include "../Source/InstrumentPreset.h"

#include <iostream>
#include <map>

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

StepLevel levelFor (char c)
{
    return c == 'X' ? StepLevel::Accent : (c == 'g' ? StepLevel::Ghost : StepLevel::Normal);
}

// Rhythm: one char per 16th - 'X' accent, 'x' normal, 'g' ghost, anything
// else a rest (spaces allowed for readability, they're skipped).
void hits (StepPattern& pattern, juce::String steps)
{
    steps = steps.removeCharacters (" ");
    pattern.clearAll();
    pattern.setActiveLength (steps.length());
    for (int i = 0; i < steps.length(); ++i)
    {
        auto c = (char) steps[i];
        if (c == 'X' || c == 'x' || c == 'g')
        {
            pattern.toggle (i);
            pattern.setLevel (i, levelFor (c));
        }
    }
}

// Melody: one entry per 16th, semitone offset or R (rest); optional level
// string in the same layout.
constexpr int R = -99;
void notes (StepPattern& pattern, const std::vector<int>& offsets, juce::String levels = {})
{
    levels = levels.removeCharacters (" ");
    pattern.clearAll();
    pattern.setActiveLength ((int) offsets.size());
    for (int i = 0; i < (int) offsets.size(); ++i)
        if (offsets[(size_t) i] != R)
        {
            pattern.toggle (i);
            pattern.setSemitoneOffset (i, offsets[(size_t) i]);
            if (i < levels.length())
                pattern.setLevel (i, levelFor ((char) levels[i]));
        }
}

// Delay throws: the send is 0 except on the listed steps - drawn as a
// Delay Send curve (resolved per step), so each throw is exactly one hit.
void throws (StepPattern& pattern, int delaySendParamId, const std::vector<std::pair<int, float>>& sends)
{
    int length = pattern.getActiveLength();
    auto& curve = pattern.getOrCreateCurve (delaySendParamId, 0.0f);
    auto position = [length] (int step) { return length > 1 ? (float) step / (float) (length - 1) : 0.0f; };
    auto hasPointAt = [&curve] (float p)
    {
        for (int i = 0; i < curve.getPointCount(); ++i)
            if (std::abs (curve.getPointPosition (i) - p) < 1.0e-5f)
                return true;
        return false;
    };
    std::map<int, float> value;
    for (auto [step, amount] : sends)
        value[step] = amount;
    for (auto [step, amount] : sends)
    {
        if (step == 0)
            curve.setPointValue (0, amount);
        else if (step == length - 1)
            curve.setPointValue (curve.getPointCount() - 1, amount);
        else
            curve.insertPoint (position (step), amount);
        for (int neighbour : { step - 1, step + 1 })
            if (neighbour > 0 && neighbour < length - 1 && value.count (neighbour) == 0 && ! hasPointAt (position (neighbour)))
                curve.insertPoint (position (neighbour), 0.0f);
    }
}

void minorChords (SkankPatternSlot& slot)
{
    for (int i = 0; i < StepPattern::maxLength; ++i)
        slot.setChordIsMinor (i, true);
}

// A section = which bank slot each instrument plays (-1 = out: slot 15,
// left empty in every demo).
struct Section
{
    int kick, bass, skank, snare, hihat, perc, lead;
    float delayFeedback = -1.0f; // section override, -1 = none
};
constexpr int outSlot = 15;

void buildSections (AudioEngine& engine, const std::vector<Section>& sections, const std::vector<std::pair<int, int>>& song)
{
    for (int s = 0; s < (int) sections.size(); ++s)
    {
        const auto& sec = sections[(size_t) s];
        auto slot = [] (int i) { return i < 0 ? outSlot : i; };
        engine.setCurrentKickPatternIndex (slot (sec.kick));
        engine.setCurrentBassPatternIndex (slot (sec.bass));
        engine.setCurrentSkankPatternIndex (slot (sec.skank));
        engine.setCurrentSnarePatternIndex (slot (sec.snare));
        engine.setCurrentHiHatPatternIndex (slot (sec.hihat));
        engine.setCurrentPercPatternIndex (slot (sec.perc));
        engine.setCurrentLeadPatternIndex (slot (sec.lead));
        engine.saveCurrentAsGlobalPattern (s);
        if (sec.delayFeedback >= 0.0f)
        {
            auto& ov = AudioEngine::getOrCreateOverride (engine.globalPatterns[(size_t) s].delayOverrides, (int) DelayParamID::Feedback);
            ov.active.store (true);
            ov.value.store (sec.delayFeedback);
        }
    }
    for (const auto& [slotIndex, repeats] : song)
    {
        engine.addSongSection (slotIndex);
        engine.songSectionAt (engine.getSongLength() - 1).repeatCount.store (repeats);
    }
    engine.setCurrentGlobalPatternSlot (song.front().first);
    engine.recallGlobalPattern (song.front().first);
}

void commonDelay (AudioEngine& engine, int syncDivision, float feedback, float tone)
{
    engine.delay.syncDivision.store (syncDivision);
    engine.delay.feedback.store (feedback); // decays - throws, not a wash
    engine.delay.toneHz.store (tone);
    engine.delay.drive.store (0.2f);
    engine.delay.wet.store (0.45f);
    // no blanket sends: every send is a throw curve on a pattern
    for (auto* send : { &engine.kick.delaySend, &engine.bass.delaySend, &engine.skank.delaySend, &engine.snare.delaySend,
                        &engine.hihat.delaySend, &engine.perc.delaySend, &engine.lead.delaySend })
        send->store (0.0f);
}

// ---------------------------------------------------------------- steppers
void buildSteppers (AudioEngine& engine)
{
    engine.setTempoBpm (149.0);
    applyPreset (engine.kick, preset (kickPresets(), "Babylon"));
    applyPreset (engine.bass, preset (bassPresets(), "Babylon"));
    engine.bass.tuneHz.store (43.65f); // F1
    applyPreset (engine.skank, preset (skankPresets(), "Babylon"));
    engine.skank.tuneHz.store (261.63f); // C minor
    applyPreset (engine.snare, preset (snarePresets(), "Ring"));
    applyPreset (engine.perc, preset (percPresets(), "Block"));
    applyPreset (engine.lead, preset (leadPresets(), "Flute"));
    engine.lead.tuneHz.store (392.0f);
    commonDelay (engine, 5, 0.38f, 2200.0f); // dotted quarter
    engine.perc.volume.store (0.35f);
    engine.hihat.volume.store (0.35f);
    engine.skank.volume.store (0.45f);
    engine.snare.volume.store (0.45f);
    engine.lead.volume.store (0.4f);

    // kick: steppers, bar 4 drops beats 3-4 for the fill (slot 0); plain
    // four-to-the-floor (slot 1)
    hits (engine.kickBank[0], "X...x...x...x... X...x...x...x... X...x...x...x... X...x...........");
    hits (engine.kickBank[1], "X...x...x...x...");
    // hats: offbeat accents over 16th ghosts; slot 1 = offbeats only (intro)
    hits (engine.hihatBank[0], ".gXg.gXg.gXg.gXg .gXg.gXg.gXg.gXg .gXg.gXg.gXg.gXg .gXg.gXg.gXgXgXg");
    hits (engine.hihatBank[1], "..x...x...x...x.");
    // snare 2 & 4 with ghosts, bar 4 fill; throw on the last fill hit
    hits (engine.snareBank[0], "....X.......X... ....X......gX... ....X.......X... ....X...g.xgXgXX");
    throws (engine.snareBank[0], (int) SnareParamID::DelaySend, { { 63, 0.7f } });
    // dub section snare: only beat 4 of bars 2 and 4, thrown
    hits (engine.snareBank[1], "................ ............X... ................ ............X...");
    throws (engine.snareBank[1], (int) SnareParamID::DelaySend, { { 28, 0.8f }, { 60, 0.8f } });
    hits (engine.percBank[0], "...g...x...g...X");
    // Babylon's bassline (REFERENCE_MEASUREMENTS.txt), offsets from F1
    notes (engine.bassBank[0], { 0, R, 9, R, 6, R, 7, 8, 7, R, R, R, 7, R, 14, R,
                                 13, 0, R, R, 2, R, 7, R, 5, R, 6, R, 1, 0, R, R });
    // B: same line answered higher in its second bar
    notes (engine.bassBank[1], { 0, R, 9, R, 6, R, 7, 8, 7, R, R, R, 7, R, 14, R,
                                 12, R, 14, R, 9, R, 7, R, 6, R, 7, R, 1, 0, R, R });
    // skank: offbeats, throws at the end of bars 2 and 4
    hits (engine.skankBank[0].steps, "..x...x...x...x. ..x...x...x...X. ..x...x...x...x. ..x...x...x...X.");
    throws (engine.skankBank[0].steps, (int) SkankParamID::DelaySend, { { 30, 0.5f }, { 62, 0.8f } });
    // dub skank: sparse, every hit thrown
    hits (engine.skankBank[1].steps, "......x......... ..............x. ......x......... ..x.......x.....");
    throws (engine.skankBank[1].steps, (int) SkankParamID::DelaySend, { { 6, 0.8f }, { 30, 0.8f }, { 38, 0.7f }, { 50, 0.9f } });
    minorChords (engine.skankBank[0]);
    minorChords (engine.skankBank[1]);
    // lead: call and response, last note of each phrase thrown
    notes (engine.leadBank[0], { 0, R, 3, R, 5, R, 7, R, 10, R, 7, R, 5, 3, R, R,
                                 R, R, R, R, 12, R, 10, R, 7, R, 5, R, 3, R, 0, R },
           "x.x.x.x.X.x.xg.. ....X.x.x.x.x.x.");
    throws (engine.leadBank[0], (int) LeadParamID::DelaySend, { { 13, 0.6f }, { 30, 0.8f } });

    buildSections (engine, {
        { 1, 0, -1, -1, 1, -1, -1 },            // 1 Intro: kick, bass, light hats
        { 0, 0, 0, 0, 0, 0, -1 },               // 2 Riddim
        { 0, 0, 0, 0, 0, 0, 0 },                // 3 Riddim + lead
        { -1, 0, 1, -1, -1, -1, -1, 0.5f },     // 4 Drop: bass + thrown skank
        { 1, 0, 1, 1, -1, 0, -1, 0.5f },        // 5 Dub: kick, bass, throws
        { 0, 1, 0, 0, 0, 0, -1 },               // 6 Riddim, bass B
    }, { { 0, 2 }, { 1, 2 }, { 2, 2 }, { 3, 1 }, { 4, 2 }, { 5, 2 }, { 2, 2 }, { 3, 1 }, { 0, 1 } });
}

// ---------------------------------------------------------------- roots
void buildRoots (AudioEngine& engine)
{
    engine.setTempoBpm (76.0);
    applyPreset (engine.kick, preset (kickPresets(), "TNT"));
    applyPreset (engine.bass, preset (bassPresets(), "Solomon"));
    engine.bass.tuneHz.store (65.41f); // C2 pedal
    applyPreset (engine.skank, preset (skankPresets(), "Organ"));
    engine.skank.tuneHz.store (261.63f);
    engine.skank.openVoicing.store (false);
    engine.skank.decayMs.store (120.0f);
    applyPreset (engine.snare, preset (snarePresets(), "Wood"));
    applyPreset (engine.perc, preset (percPresets(), "Bongo"));
    applyPreset (engine.lead, preset (leadPresets(), "Melodica"));
    engine.lead.tuneHz.store (261.63f);
    commonDelay (engine, 3, 0.4f, 1800.0f); // dotted 8th (592 ms at 76)
    engine.perc.volume.store (0.3f);
    engine.hihat.volume.store (0.3f);
    engine.skank.volume.store (0.4f);
    engine.snare.volume.store (0.5f);
    engine.lead.volume.store (0.4f);

    // one-drop: kick + rim together on 3, nothing on 1
    hits (engine.kickBank[0], "........X....... ........X....... ........X....... ........X...x...");
    // rockers variation: kick on 1 and 3
    hits (engine.kickBank[1], "X.......X.......");
    hits (engine.snareBank[0], "........X....... ........X....... ........X....... ........X.g.X.gX");
    throws (engine.snareBank[0], (int) SnareParamID::DelaySend, { { 63, 0.8f } });
    hits (engine.snareBank[1], "........X.......");
    // roots hats: ghost, accent on the "&", ghosts leading into the next beat
    hits (engine.hihatBank[0], "g.X.g.Xgg.X.g.Xg");
    hits (engine.percBank[0], "......g.....g.x. ......g.....g.x. ......g.....g.x. ......g...g.g.xx");
    // bass: the Solomon And Sheba roll - legato 16ths on the pedal,
    // pickups into the bar (offsets from C2)
    notes (engine.bassBank[0], { -4, -1, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, -4, -5,
                                 -5, 0, 0, 0, 0, 0, 0, 0, 0, 0, -1, 0, 0, 0, -5, -5 },
           "Xxxgxgxgxgxgxgxx Xxgxgxxgxgxgxgxx");
    // drop bass: the pedal only, spaced out
    notes (engine.bassBank[1], { 0, R, R, R, 0, R, R, R, 0, R, R, R, 0, R, -5, R });
    // organ bubble: pairs on the offbeats, first of each pair ghosted
    hits (engine.skankBank[0].steps, "..gx..gx..gx..gx ..gx..gx..gx..gX");
    throws (engine.skankBank[0].steps, (int) SkankParamID::DelaySend, { { 31, 0.6f } });
    hits (engine.skankBank[1].steps, "...x...........x ...........x....");
    throws (engine.skankBank[1].steps, (int) SkankParamID::DelaySend, { { 3, 0.8f }, { 15, 0.6f }, { 27, 0.9f } });
    minorChords (engine.skankBank[0]);
    minorChords (engine.skankBank[1]);
    // melodica: a slow, sparse phrase in C minor
    notes (engine.leadBank[0], { 7, R, R, R, 10, R, 7, R, 3, R, R, R, 5, R, 3, R,
                                 0, R, R, R, R, R, R, R, 3, R, 5, R, 7, R, R, R },
           "X...x.x.x...x.x. x.......x.x.X...");
    throws (engine.leadBank[0], (int) LeadParamID::DelaySend, { { 14, 0.6f }, { 28, 0.8f } });

    buildSections (engine, {
        { -1, 0, 0, -1, -1, -1, -1 },          // 1 Intro: bass roll + organ
        { 0, 0, 0, 0, 0, 0, -1 },              // 2 One-drop
        { 0, 0, 0, 0, 0, 0, 0 },               // 3 One-drop + melodica
        { 0, 1, 1, 1, -1, -1, -1, 0.55f },     // 4 Dub: pedal, thrown organ
        { 1, 0, 0, 0, 0, 0, 0 },               // 5 Rockers + melodica
    }, { { 0, 2 }, { 1, 4 }, { 2, 4 }, { 3, 2 }, { 1, 2 }, { 4, 4 }, { 3, 2 }, { 2, 2 } });
}

// ---------------------------------------------------------------- heavy
void buildHeavy (AudioEngine& engine)
{
    engine.setTempoBpm (66.0);
    applyPreset (engine.kick, preset (kickPresets(), "TNT"));
    applyPreset (engine.bass, preset (bassPresets(), "TNT"));
    engine.bass.tuneHz.store (30.87f); // B0
    applyPreset (engine.skank, preset (skankPresets(), "Organ"));
    engine.skank.tuneHz.store (246.94f); // B minor
    engine.skank.decayMs.store (220.0f);
    applyPreset (engine.snare, preset (snarePresets(), "Ring"));
    applyPreset (engine.perc, preset (percPresets(), "Cowbell"));
    applyPreset (engine.lead, preset (leadPresets(), "Horns"));
    engine.lead.tuneHz.store (246.94f);
    commonDelay (engine, 4, 0.42f, 1500.0f); // quarter (909 ms at 66)
    engine.perc.volume.store (0.25f);
    engine.hihat.volume.store (0.3f);
    engine.skank.volume.store (0.35f);
    engine.snare.volume.store (0.5f);
    engine.lead.volume.store (0.45f);

    // rockers: kick on 1 and 3, a pickup before bar 2's downbeat
    hits (engine.kickBank[0], "X.......X....... X.......X.....x.");
    // half-time for the heaviest sections: one kick per bar
    hits (engine.kickBank[1], "X...............");
    hits (engine.snareBank[0], "........X....... ........X.....gX");
    throws (engine.snareBank[0], (int) SnareParamID::DelaySend, { { 31, 0.8f } });
    hits (engine.snareBank[1], "........X.......");
    throws (engine.snareBank[1], (int) SnareParamID::DelaySend, { { 8, 0.9f } });
    hits (engine.hihatBank[0], "..x...x...x...X.");
    hits (engine.percBank[0], "........ ...X.... ........ ......g.");
    // bass: long held notes from B0 up to F#1 and back - the TNT shape
    notes (engine.bassBank[0], { 0, R, R, R, R, R, R, R, 3, R, R, R, 5, R, R, R,
                                 7, R, R, R, R, R, 5, R, 3, R, R, R, 0, R, R, R },
           "X.......x...x... X.....x.x...X...");
    // B: up to E1 with a chromatic walk down (TNT's E2-D#2-D2-C#2-C2 idea, lower)
    notes (engine.bassBank[1], { 5, R, R, R, R, R, R, R, 4, R, 3, R, 2, R, 1, R,
                                 0, R, R, R, R, R, R, R, R, R, R, R, -2, R, 0, R },
           "X.......x.x.x.x. X...........x.x.");
    hits (engine.skankBank[0].steps, "....x.......x... ....x.......X...");
    throws (engine.skankBank[0].steps, (int) SkankParamID::DelaySend, { { 28, 0.7f } });
    hits (engine.skankBank[1].steps, "............x... ................");
    throws (engine.skankBank[1].steps, (int) SkankParamID::DelaySend, { { 12, 0.9f } });
    minorChords (engine.skankBank[0]);
    minorChords (engine.skankBank[1]);
    // horns: stabs and a rising answer
    notes (engine.leadBank[0], { R, R, R, R, R, R, R, R, 7, R, 7, R, R, R, R, R,
                                 R, R, R, R, 3, R, 5, R, 7, R, R, R, 10, R, R, R },
           "........X.x..... ....x.x.x...X...");
    throws (engine.leadBank[0], (int) LeadParamID::DelaySend, { { 10, 0.6f }, { 28, 0.9f } });

    buildSections (engine, {
        { 0, 0, -1, -1, -1, -1, -1 },          // 1 Intro: kick + bass
        { 0, 0, 0, 0, 0, 0, -1 },              // 2 Riddim
        { 0, 0, 0, 0, 0, 0, 0 },               // 3 Riddim + horns
        { -1, 0, 1, 1, -1, -1, -1, 0.55f },    // 4 Dub: bass alone, thrown snare and organ
        { 1, 1, -1, 1, -1, -1, 0, 0.5f },      // 5 Half-time, bass B, horns thrown
        { 0, 1, 0, 0, 0, 0, -1 },              // 6 Riddim, bass B
    }, { { 0, 2 }, { 1, 2 }, { 2, 2 }, { 3, 2 }, { 1, 2 }, { 4, 2 }, { 5, 2 }, { 3, 2 }, { 2, 2 }, { 0, 1 } });
}
}

int main (int argc, char* argv[])
{
    if (argc < 3)
    {
        std::cout << "Usage: RawDubDemo <steppers|roots|heavy> <out.json> [--render out.wav seconds]\n";
        return 1;
    }

    AudioEngine engine;
    juce::String style (argv[1]);
    if (style == "steppers")   buildSteppers (engine);
    else if (style == "roots") buildRoots (engine);
    else if (style == "heavy") buildHeavy (engine);
    else
    {
        std::cerr << "Unknown style " << style << "\n";
        return 1;
    }

    juce::File outFile = juce::File::getCurrentWorkingDirectory().getChildFile (argv[2]);
    outFile.getParentDirectory().createDirectory();
    if (! ProjectIO::save (engine, outFile))
    {
        std::cerr << "Could not write " << outFile.getFullPathName() << "\n";
        return 1;
    }
    std::cout << "Wrote " << outFile.getFullPathName() << "\n";

    if (argc >= 5 && juce::String (argv[3]) == "--render")
    {
        const double sampleRate = 44100.0;
        const int block = 512;
        const double seconds = argc >= 6 ? juce::String (argv[5]).getDoubleValue() : 60.0;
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
        juce::File wavFile = juce::File::getCurrentWorkingDirectory().getChildFile (argv[4]);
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
