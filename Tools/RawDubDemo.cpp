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
//
// Writing notes: dub uses the delay as an instrument, not a blanket -
// sends are "throws" (one hit sent, then cut) drawn as Delay Send curves
// on the patterns, with a short Feedback (0.3: three or four audible
// repeats); the dub sections only lift it to 0.42, as a section override.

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

// Detuned retrigs: a curve that sits at `base` (in Hz, ms...) and ramps
// from -> to over each listed step range, so a roll of repeated hits
// climbs (or drops) in pitch - the sampler trick of 90s UK dub breaks.
struct Ramp { int firstStep, lastStep; float from, to; };
void ramps (StepPattern& pattern, int paramId, float lo, float hi, float base, const std::vector<Ramp>& rs)
{
    int length = pattern.getActiveLength();
    auto norm = [lo, hi] (float v) { return juce::jlimit (0.0f, 1.0f, (v - lo) / (hi - lo)); };
    auto position = [length] (int step) { return (float) step / (float) (length - 1); };
    auto& curve = pattern.getOrCreateCurve (paramId, norm (base));
    curve.setPointValue (0, norm (base));
    curve.setPointValue (curve.getPointCount() - 1, norm (base));
    auto inRamp = [&rs] (int step)
    {
        for (const auto& r : rs)
            if (step >= r.firstStep && step <= r.lastStep)
                return true;
        return false;
    };
    for (const auto& r : rs)
    {
        if (r.firstStep > 1 && ! inRamp (r.firstStep - 1))
            curve.insertPoint (position (r.firstStep - 1), norm (base));
        if (r.firstStep == 0)
            curve.setPointValue (0, norm (r.from));
        else
            curve.insertPoint (position (r.firstStep), norm (r.from));
        if (r.lastStep >= length - 1)
            curve.setPointValue (curve.getPointCount() - 1, norm (r.to));
        else
        {
            curve.insertPoint (position (r.lastStep), norm (r.to));
            if (r.lastStep + 1 < length - 1 && ! inRamp (r.lastStep + 1))
                curve.insertPoint (position (r.lastStep + 1), norm (base));
        }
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

// Gain staging: every voice scaled together, so the sum reaches the
// master's soft clipper with headroom and only the peaks get rounded -
// RAWDUB_DEMO_TRIM_DB overrides the per-song value (for measuring).
void trimMix (AudioEngine& engine, float dB)
{
    auto env = juce::SystemStats::getEnvironmentVariable ("RAWDUB_DEMO_TRIM_DB", {});
    if (env.isNotEmpty())
        dB = env.getFloatValue();
    float gain = juce::Decibels::decibelsToGain (dB);
    for (auto* volume : { &engine.mix[(size_t) RawDub::VoiceId::Kick].level, &engine.mix[(size_t) RawDub::VoiceId::Bass].level, &engine.mix[(size_t) RawDub::VoiceId::Skank].level, &engine.mix[(size_t) RawDub::VoiceId::Snare].level,
                          &engine.mix[(size_t) RawDub::VoiceId::HiHat].level, &engine.mix[(size_t) RawDub::VoiceId::Perc].level, &engine.mix[(size_t) RawDub::VoiceId::Lead].level })
        volume->store (volume->load() * gain);
}

void commonDelay (AudioEngine& engine, int syncDivision, float feedback, float tone)
{
    engine.delay.syncDivision.store (syncDivision);
    engine.delay.feedback.store (feedback); // decays - throws, not a wash
    engine.delay.toneHz.store (tone);
    engine.delay.drive.store (0.2f);
    engine.delay.wet.store (0.35f);
    // no blanket sends: every send is a throw curve on a pattern
    for (auto* send : { &engine.mix[(size_t) RawDub::VoiceId::Kick].sends[0], &engine.mix[(size_t) RawDub::VoiceId::Bass].sends[0], &engine.mix[(size_t) RawDub::VoiceId::Skank].sends[0], &engine.mix[(size_t) RawDub::VoiceId::Snare].sends[0],
                        &engine.mix[(size_t) RawDub::VoiceId::HiHat].sends[0], &engine.mix[(size_t) RawDub::VoiceId::Perc].sends[0], &engine.mix[(size_t) RawDub::VoiceId::Lead].sends[0] })
        send->store (0.0f);
}

// ---------------------------------------------------------------- steppers
void buildSteppers (AudioEngine& engine)
{
    engine.setTempoBpm (149.0);
    applyPreset (engine.kick, preset (kickPresets(), "Babylon"));
    applyPreset (engine.bass, preset (bassPresets(), "Round"));
    engine.bass.getParam (BassParamID::AccentFocus)->store (0.0f);  // the demos predate the Grit accent: keep their accents as written
    engine.bass.getParam (BassParamID::AccentDecay)->store (150.0f);
    engine.bass.getParam (BassParamID::Tune)->store (43.65f); // F1
    engine.bass.getParam (BassParamID::Length)->store (170.0f); // Babylon: detached 8ths
    applyPreset (engine.skank, preset (skankPresets(), "Babylon"));
    engine.skank.tuneHz.store (261.63f); // C minor
    applyPreset (engine.snare, preset (snarePresets(), "Ring"));
    applyPreset (engine.perc, preset (percPresets(), "Block"));
    applyPreset (engine.lead, preset (leadPresets(), "Flute"));
    engine.lead.tuneHz.store (392.0f);
    commonDelay (engine, 5, 0.3f, 2200.0f); // dotted quarter
    engine.mix[(size_t) RawDub::VoiceId::Perc].level.store (0.35f);
    engine.mix[(size_t) RawDub::VoiceId::HiHat].level.store (0.35f);
    engine.mix[(size_t) RawDub::VoiceId::Skank].level.store (0.45f);
    engine.mix[(size_t) RawDub::VoiceId::Snare].level.store (0.45f);
    engine.mix[(size_t) RawDub::VoiceId::Lead].level.store (0.4f);

    // kick: steppers, bar 4 drops beats 3-4 for the fill (slot 0); plain
    // four-to-the-floor (slot 1)
    hits (engine.bank<VoiceId::Kick>()[0], "X...x...x...x... X...x...x...x... X...x...x...x... X...x...........");
    hits (engine.bank<VoiceId::Kick>()[1], "X...x...x...x...");
    // hats: offbeat accents over 16th ghosts; slot 1 = offbeats only (intro)
    hits (engine.bank<VoiceId::HiHat>()[0], ".gXg.gXg.gXg.gXg .gXg.gXg.gXg.gXg .gXg.gXg.gXg.gXg .gXg.gXg.gXgXgXg");
    hits (engine.bank<VoiceId::HiHat>()[1], "..x...x...x...x.");
    // snare 2 & 4 with ghosts, bar 4 fill; throw on the last fill hit
    hits (engine.bank<VoiceId::Snare>()[0], "....X.......X... ....X......gX... ....X.......X... ....X...g.xgXgXX");
    throws (engine.bank<VoiceId::Snare>()[0], voiceParamId (VoiceParamID::Send0), { { 63, 0.7f } });
    // dub section snare: only beat 4 of bars 2 and 4, thrown
    hits (engine.bank<VoiceId::Snare>()[1], "................ ............X... ................ ............X...");
    throws (engine.bank<VoiceId::Snare>()[1], voiceParamId (VoiceParamID::Send0), { { 28, 0.8f }, { 60, 0.8f } });
    hits (engine.bank<VoiceId::Perc>()[0], "...g...x...g...X");
    // Babylon's bassline (REFERENCE_MEASUREMENTS.txt), offsets from F1
    notes (engine.bank<VoiceId::Bass>()[0], { 0, R, 9, R, 6, R, 7, 8, 7, R, R, R, 7, R, 14, R,
                                 13, 0, R, R, 2, R, 7, R, 5, R, 6, R, 1, 0, R, R });
    // B: same line answered higher in its second bar
    notes (engine.bank<VoiceId::Bass>()[1], { 0, R, 9, R, 6, R, 7, 8, 7, R, R, R, 7, R, 14, R,
                                 12, R, 14, R, 9, R, 7, R, 6, R, 7, R, 1, 0, R, R });
    // skank: offbeats, throws at the end of bars 2 and 4
    hits (engine.bank<VoiceId::Skank>()[0].steps, "..x...x...x...x. ..x...x...x...X. ..x...x...x...x. ..x...x...x...X.");
    throws (engine.bank<VoiceId::Skank>()[0].steps, voiceParamId (VoiceParamID::Send0), { { 30, 0.5f }, { 62, 0.8f } });
    // dub skank: sparse, every hit thrown
    hits (engine.bank<VoiceId::Skank>()[1].steps, "......x......... ..............x. ......x......... ..x.......x.....");
    throws (engine.bank<VoiceId::Skank>()[1].steps, voiceParamId (VoiceParamID::Send0), { { 6, 0.8f }, { 30, 0.8f }, { 38, 0.7f }, { 50, 0.9f } });
    minorChords (engine.bank<VoiceId::Skank>()[0]);
    minorChords (engine.bank<VoiceId::Skank>()[1]);
    // lead: call and response, last note of each phrase thrown
    notes (engine.bank<VoiceId::Lead>()[0], { 0, R, 3, R, 5, R, 7, R, 10, R, 7, R, 5, 3, R, R,
                                 R, R, R, R, 12, R, 10, R, 7, R, 5, R, 3, R, 0, R },
           "x.x.x.x.X.x.xg.. ....X.x.x.x.x.x.");
    throws (engine.bank<VoiceId::Lead>()[0], voiceParamId (VoiceParamID::Send0), { { 13, 0.6f }, { 30, 0.8f } });

    buildSections (engine, {
        { 1, 0, -1, -1, 1, -1, -1 },            // 1 Intro: kick, bass, light hats
        { 0, 0, 0, 0, 0, 0, -1 },               // 2 Riddim
        { 0, 0, 0, 0, 0, 0, 0 },                // 3 Riddim + lead
        { -1, 0, 1, -1, -1, -1, -1, 0.42f },     // 4 Drop: bass + thrown skank
        { 1, 0, 1, 1, -1, 0, -1, 0.42f },        // 5 Dub: kick, bass, throws
        { 0, 1, 0, 0, 0, 0, -1 },               // 6 Riddim, bass B
    }, { { 0, 2 }, { 1, 2 }, { 2, 2 }, { 3, 1 }, { 4, 2 }, { 5, 2 }, { 2, 2 }, { 3, 1 }, { 0, 1 } });
}

// ------------------------------------------------------- steppers-machines
// The same song with the drums played by real drum-machine one-shots from
// the user's own sample folder (never in the repo - the project file just
// points at them): DR-550 MK2 "909 Bd" (among match_samples.py's closest
// to Babylon's kick - the SR-16 ones rank higher but are recorded ~15 dB
// low) under the synth kick's sub; RX-5 snare over the Ring snare's
// resonance; RX-5 hats over half the synth hat; RX-5 rim alone.
void buildSteppersMachines (AudioEngine& engine)
{
    buildSteppers (engine);
    auto folder = juce::File::getSpecialLocation (juce::File::userHomeDirectory)
                      .getChildFile ("Music/RawDub Samples/drum-machines-collection");
    auto load = [&] (DrumLayers& layers, const char* path, float sampleLevel, float synthLevel, float bits)
    {
        if (! layers.loadSample (engine.samples, folder.getChildFile (path)))
            std::cerr << "Missing sample " << path << " (" << layers.sampleError << ")\n";
        layers.sampleLevel.store (sampleLevel);
        layers.synthLevel.store (synthLevel);
        layers.bits.store (bits);
    };
    load (engine.kick.layers, "Boss DR-550 MK2/Boss DR-550 MK2/909 Bd.wav", 0.9f, 0.5f, 16.0f);
    load (engine.snare.layers, "Yamaha RX-5/Yamaha RX-5/Heavy S1.wav", 0.8f, 0.4f, 12.0f);
    load (engine.hihat.layers, "Yamaha RX-5/Yamaha RX-5/Hh Cl.wav", 1.0f, 0.5f, 12.0f);
    load (engine.perc.layers, "Yamaha RX-5/Yamaha RX-5/Rim 1.wav", 0.9f, 0.0f, 12.0f);
}

// ---------------------------------------------------------------- rockers96
// UK dub, 1996: digital steppers at 142, A minor. The Babylon bass pushed
// harder (longer notes, more drive) for weight; Horns lead playing stabs
// and answers; a wild skank - full drive, high resonance, its filter
// swept open and shut across each 4-bar phrase, doubled offbeats; breaks
// where the riddim drops to drums alone: syncopated kick, 16th hats, synth
// toms falling in pitch.
void buildRockers96 (AudioEngine& engine)
{
    engine.setTempoBpm (142.0);
    applyPreset (engine.kick, preset (kickPresets(), "Babylon"));
    applyPreset (engine.bass, preset (bassPresets(), "Heavy"));
    engine.bass.getParam (BassParamID::AccentFocus)->store (0.0f);  // the demos predate the Grit accent: keep their accents as written
    engine.bass.getParam (BassParamID::AccentDecay)->store (150.0f);
    engine.bass.getParam (BassParamID::Tune)->store (55.0f);      // A1
    engine.bass.getParam (BassParamID::Length)->store (260.0f);   // longer than Babylon's 170: more weight per note
    applyPreset (engine.skank, preset (skankPresets(), "Babylon"));
    engine.skank.tuneHz.store (220.0f);   // A minor
    engine.skank.drive.store (1.0f);
    engine.skank.resonance.store (0.78f);
    engine.skank.decayMs.store (120.0f);
    applyPreset (engine.snare, preset (snarePresets(), "Wood"));
    applyPreset (engine.perc, preset (percPresets(), "Bongo")); // skin modes, tuned down into a synth tom
    engine.perc.tuneHz.store (210.0f);
    engine.perc.ringMs.store (180.0f);
    engine.perc.crack.store (0.3f);
    applyPreset (engine.lead, preset (leadPresets(), "Horns"));
    engine.lead.tuneHz.store (220.0f);    // A3
    commonDelay (engine, 5, 0.3f, 2000.0f); // dotted quarter
    engine.mix[(size_t) RawDub::VoiceId::Perc].level.store (0.5f);
    engine.mix[(size_t) RawDub::VoiceId::HiHat].level.store (0.35f);
    engine.mix[(size_t) RawDub::VoiceId::Skank].level.store (0.4f);
    engine.mix[(size_t) RawDub::VoiceId::Snare].level.store (0.5f);
    engine.mix[(size_t) RawDub::VoiceId::Lead].level.store (0.5f);

    // Drums written bar by bar (no 4-bar loop of one bar): what the isolated
    // drum stem of Nomadix's "What You Know You Don't Know" shows - 8th-note
    // hats with pickups, every bar slightly different, whole bars dropped -
    // plus UK digital dub's synth toms (Simmons-style) answering and filling,
    // their pitch falling through each fill.
    const float hatDecay = engine.hihat.decayMs.load();

    hits (engine.bank<VoiceId::Kick>()[0], "X...x...x...x... X...x...x...x.x. X...x...x...x... X...x...x.......");
    hits (engine.bank<VoiceId::Kick>()[1], "X...x...x...x...");
    // break: the kick leaves the floor - syncopated, pushing into each bar
    hits (engine.bank<VoiceId::Kick>()[2], "X.....x...x..... X.....x...X...x. X.....x...x..... X..x..x...x.x.x.");

    hits (engine.bank<VoiceId::Snare>()[0], "....X.......X... ....X..g....X.g. ....X.......X..g ....X...g.g.X...");
    throws (engine.bank<VoiceId::Snare>()[0], voiceParamId (VoiceParamID::Send0), { { 44, 0.7f } });
    hits (engine.bank<VoiceId::Snare>()[1], "....X.......X... ......g.....X... ....X...g...X..g .g..X.......XgXg");
    throws (engine.bank<VoiceId::Snare>()[1], voiceParamId (VoiceParamID::Send0), { { 28, 0.8f } });
    hits (engine.bank<VoiceId::Snare>()[2], "................ ............X... ................ ............X...");
    throws (engine.bank<VoiceId::Snare>()[2], voiceParamId (VoiceParamID::Send0), { { 28, 0.8f }, { 60, 0.9f } });

    // hats: 8ths, offbeats accented, ghost pickups; two open hats per phrase
    hits (engine.bank<VoiceId::HiHat>()[0], "x.X.x.X.x.X.x.X. x.X.x.Xgx.X.x.Xg x.X.x.X.x.X.xgX. x.X.x.X.x.X.XgXg");
    ramps (engine.bank<VoiceId::HiHat>()[0], (int) HiHatParamID::Decay, 20.0f, 400.0f, hatDecay, { { 14, 14, 260.0f, 260.0f }, { 46, 46, 260.0f, 260.0f } });
    hits (engine.bank<VoiceId::HiHat>()[1], "..X...X...X...X.");
    hits (engine.bank<VoiceId::HiHat>()[2], "XgxgXgxgXgxgXgxg Xgx.Xgx.XgxgX.xg XgxgXgxgXgxgXgxg Xgx.XgxgX.X.XXXX");

    // toms: an answer in bar 2, a falling fill in bar 4 (where the kick stops)
    hits (engine.bank<VoiceId::Perc>()[0], "................ ..........X..x.. ................ ............XxXx");
    ramps (engine.bank<VoiceId::Perc>()[0], (int) PercParamID::Tune, 60.0f, 4000.0f, 210.0f, { { 60, 63, 260.0f, 120.0f } });
    // break toms: call and response, then a long fall, thrown into the delay
    hits (engine.bank<VoiceId::Perc>()[1], "......X...x..... ............x.x. ......X...x..... ........XxXxXxXx");
    ramps (engine.bank<VoiceId::Perc>()[1], (int) PercParamID::Tune, 60.0f, 4000.0f, 210.0f, { { 28, 30, 240.0f, 170.0f }, { 56, 63, 320.0f, 100.0f } });
    throws (engine.bank<VoiceId::Perc>()[1], voiceParamId (VoiceParamID::Send0), { { 30, 0.7f }, { 63, 0.9f } });

    // bass A: root pushes, a climb to the fifth, the octave answer
    notes (engine.bank<VoiceId::Bass>()[0], { 0, R, R, 0, R, R, 3, R, 5, R, R, 3, R, 0, R, R,
                                 -2, R, R, -2, R, R, 0, R, 3, R, 5, R, 7, R, 5, R },
           "X..x..x.X..x.x.. X..x..x.x.x.X.x.");
    // bass B: from the fifth back down to the root through the flat seventh
    notes (engine.bank<VoiceId::Bass>()[1], { 7, R, R, 7, R, R, 5, R, 3, R, R, 5, R, 3, R, R,
                                 0, R, R, 0, R, R, -2, R, 0, R, R, R, -5, R, -2, R },
           "X..x..x.x..x.x.. X..x..x.X...x.x.");

    // wild skank: doubled offbeats, accents on the second, the filter swept
    // open over bars 1-2, shut, then opened wider over bars 3-4
    hits (engine.bank<VoiceId::Skank>()[0].steps, "..gX..gX..gX..gX ..gX..gX..gX..gX ..gX..gX..gX..gX ..gX..gX..gXgXgX");
    ramps (engine.bank<VoiceId::Skank>()[0].steps, (int) SkankParamID::Cutoff, 200.0f, 20000.0f, 1200.0f,
           { { 0, 30, 700.0f, 5000.0f }, { 32, 63, 900.0f, 9000.0f } });
    throws (engine.bank<VoiceId::Skank>()[0].steps, voiceParamId (VoiceParamID::Send0), { { 31, 0.6f }, { 63, 0.8f } });
    hits (engine.bank<VoiceId::Skank>()[1].steps, "......X......... ..............X. ......X......... ..X.......X.....");
    throws (engine.bank<VoiceId::Skank>()[1].steps, voiceParamId (VoiceParamID::Send0), { { 6, 0.8f }, { 30, 0.8f }, { 50, 0.9f } });
    minorChords (engine.bank<VoiceId::Skank>()[0]);
    minorChords (engine.bank<VoiceId::Skank>()[1]);

    // horns: stabs on the root, a rise to the seventh, the answer falls
    notes (engine.bank<VoiceId::Lead>()[0], { 0, R, 0, R, 3, R, R, 5, R, R, 7, R, R, R, R, R,
                                 10, R, R, 7, R, R, 5, R, 7, R, 3, R, 0, R, R, R },
           "X.x.x..x..X..... X..x..x.x.x.X...");
    throws (engine.bank<VoiceId::Lead>()[0], voiceParamId (VoiceParamID::Send0), { { 10, 0.6f }, { 28, 0.8f } });
    // horns B: the same idea an octave up, for the last riddim
    notes (engine.bank<VoiceId::Lead>()[1], { 12, R, 12, R, 10, R, R, 7, R, R, 10, R, R, R, R, R,
                                 15, R, R, 12, R, R, 10, R, 12, R, 7, R, R, R, R, R },
           "X.x.x..x..X..... X..x..x.X.x.....");
    throws (engine.bank<VoiceId::Lead>()[1], voiceParamId (VoiceParamID::Send0), { { 10, 0.6f }, { 26, 0.9f } });

    buildSections (engine, {
        { 1, -1, 1, -1, 1, -1, -1 },            // 0 Intro: kick, hats, thrown skank
        { 0, 0, 0, 0, 0, 0, -1 },               // 1 Riddim
        { 0, 0, 0, 0, 0, 0, 0 },                // 2 Riddim + horns
        { 2, -1, -1, 1, 2, 1, -1 },             // 3 Break: drums alone, toms
        { 1, 0, 1, 2, -1, -1, -1, 0.42f },      // 4 Dub: kick, bass, throws
        { 0, 1, 0, 0, 0, 0, 1 },                // 5 Riddim, bass B + horns up
    }, { { 0, 1 }, { 1, 2 }, { 2, 2 }, { 3, 1 }, { 1, 1 }, { 4, 2 }, { 3, 1 }, { 5, 2 }, { 2, 1 }, { 3, 1 } });
}

// ---------------------------------------------------------------- roots
void buildRoots (AudioEngine& engine)
{
    engine.setTempoBpm (76.0);
    applyPreset (engine.kick, preset (kickPresets(), "TNT"));
    applyPreset (engine.bass, preset (bassPresets(), "Glide"));
    engine.bass.getParam (BassParamID::AccentFocus)->store (0.0f);  // the demos predate the Grit accent: keep their accents as written
    engine.bass.getParam (BassParamID::AccentDecay)->store (150.0f);
    engine.bass.getParam (BassParamID::Tune)->store (65.41f); // C2 pedal
    applyPreset (engine.skank, preset (skankPresets(), "Organ"));
    engine.skank.tuneHz.store (261.63f);
    engine.skank.openVoicing.store (false);
    engine.skank.decayMs.store (120.0f);
    applyPreset (engine.snare, preset (snarePresets(), "Wood"));
    applyPreset (engine.perc, preset (percPresets(), "Bongo"));
    applyPreset (engine.lead, preset (leadPresets(), "Melodica"));
    engine.lead.tuneHz.store (261.63f);
    commonDelay (engine, 3, 0.2f, 1800.0f); // dotted 8th (592 ms at 76)
    // at 76 BPM a bar lasts 3 s: one or two clear repeats per throw, and
    // few throws - echoes overlapping bar after bar read as a constant wash
    engine.delay.wet.store (0.6f);
    engine.mix[(size_t) RawDub::VoiceId::Perc].level.store (0.3f);
    engine.mix[(size_t) RawDub::VoiceId::HiHat].level.store (0.3f);
    engine.mix[(size_t) RawDub::VoiceId::Skank].level.store (0.4f);
    engine.mix[(size_t) RawDub::VoiceId::Snare].level.store (0.5f);
    engine.mix[(size_t) RawDub::VoiceId::Lead].level.store (0.4f);

    // one-drop: kick + rim together on 3, nothing on 1
    hits (engine.bank<VoiceId::Kick>()[0], "........X....... ........X....... ........X....... ........X...x...");
    // rockers variation: kick on 1 and 3
    hits (engine.bank<VoiceId::Kick>()[1], "X.......X.......");
    hits (engine.bank<VoiceId::Snare>()[0], "........X....... ........X....... ........X....... ........X.g.X.gX");
    throws (engine.bank<VoiceId::Snare>()[0], voiceParamId (VoiceParamID::Send0), { { 63, 1.0f } });
    hits (engine.bank<VoiceId::Snare>()[1], "........X.......");
    throws (engine.bank<VoiceId::Snare>()[1], voiceParamId (VoiceParamID::Send0), { { 8, 0.9f } });
    // roots hats: ghost, accent on the "&", ghosts leading into the next beat
    hits (engine.bank<VoiceId::HiHat>()[0], "g.X.g.Xgg.X.g.Xg");
    hits (engine.bank<VoiceId::Perc>()[0], "......g.....g.x. ......g.....g.x. ......g.....g.x. ......g...g.g.xx");
    // bass: the Solomon And Sheba roll - legato 16ths on the pedal,
    // pickups into the bar (offsets from C2)
    notes (engine.bank<VoiceId::Bass>()[0], { -4, -1, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, -4, -5,
                                 -5, 0, 0, 0, 0, 0, 0, 0, 0, 0, -1, 0, 0, 0, -5, -5 },
           "Xxxgxgxgxgxgxgxx Xxgxgxxgxgxgxgxx");
    // drop bass: the pedal only, spaced out
    notes (engine.bank<VoiceId::Bass>()[1], { 0, R, R, R, 0, R, R, R, 0, R, R, R, 0, R, -5, R });
    // organ bubble: pairs on the offbeats, first of each pair ghosted
    hits (engine.bank<VoiceId::Skank>()[0].steps, "..gx..gx..gx..gx ..gx..gx..gx..gX");
    throws (engine.bank<VoiceId::Skank>()[0].steps, voiceParamId (VoiceParamID::Send0), { { 31, 0.8f } });
    hits (engine.bank<VoiceId::Skank>()[1].steps, "...x...........x ...........x....");
    throws (engine.bank<VoiceId::Skank>()[1].steps, voiceParamId (VoiceParamID::Send0), { { 3, 0.8f }, { 27, 0.9f } });
    minorChords (engine.bank<VoiceId::Skank>()[0]);
    minorChords (engine.bank<VoiceId::Skank>()[1]);
    // melodica: a slow, sparse phrase in C minor
    notes (engine.bank<VoiceId::Lead>()[0], { 7, R, R, R, 10, R, 7, R, 3, R, R, R, 5, R, 3, R,
                                 0, R, R, R, R, R, R, R, 3, R, 5, R, 7, R, R, R },
           "X...x.x.x...x.x. x.......x.x.X...");
    throws (engine.bank<VoiceId::Lead>()[0], voiceParamId (VoiceParamID::Send0), { { 28, 0.9f } });

    buildSections (engine, {
        { -1, 0, 0, -1, -1, -1, -1 },          // 1 Intro: bass roll + organ
        { 0, 0, 0, 0, 0, 0, -1 },              // 2 One-drop
        { 0, 0, 0, 0, 0, 0, 0 },               // 3 One-drop + melodica
        { 0, 1, 1, 1, -1, -1, -1, 0.3f },      // 4 Dub: pedal, thrown organ
        { 1, 0, 0, 0, 0, 0, 0 },               // 5 Rockers + melodica
    }, { { 0, 2 }, { 1, 4 }, { 2, 4 }, { 3, 2 }, { 1, 2 }, { 4, 4 }, { 3, 2 }, { 2, 2 } });
}

}

int main (int argc, char* argv[])
{
    if (argc < 3)
    {
        std::cout << "Usage: RawDubDemo <steppers|steppers-machines|roots|rockers96> <out.json> [--render out.wav seconds]\n";
        return 1;
    }

    AudioEngine engine;
    juce::String style (argv[1]);
    if (style == "steppers")   buildSteppers (engine);
    else if (style == "roots") buildRoots (engine);
    else if (style == "rockers96") buildRockers96 (engine);
    else if (style == "steppers-machines") buildSteppersMachines (engine);
    else
    {
        std::cerr << "Unknown style " << style << "\n";
        return 1;
    }

    // per song, chosen with mix_report.py against the six reference tracks:
    // ~-12 LUFS like them, peak-to-loudness ~10-12 dB (untrimmed, the
    // demos sat at -7.5 LUFS with the soft clipper flattening the kicks)
    trimMix (engine, style == "steppers" ? -5.0f : style == "steppers-machines" ? -4.0f : style == "rockers96" ? -5.0f : -2.0f);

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
        // RAWDUB_DEMO_DRY=1: render with the delay bypassed (to measure what the delay adds)
        if (juce::SystemStats::getEnvironmentVariable ("RAWDUB_DEMO_DRY", {}) == "1")
            engine.delay.bypass.store (true);
        // RAWDUB_DEMO_SOLO=kick|bass|skank|snare|hihat|perc|lead: mute the others
        auto solo = juce::SystemStats::getEnvironmentVariable ("RAWDUB_DEMO_SOLO", {});
        if (solo.isNotEmpty())
        {
            engine.mix[(size_t) RawDub::VoiceId::Kick].mute.store (solo != "kick");
            engine.mix[(size_t) RawDub::VoiceId::Bass].mute.store (solo != "bass");
            engine.mix[(size_t) RawDub::VoiceId::Skank].mute.store (solo != "skank");
            engine.mix[(size_t) RawDub::VoiceId::Snare].mute.store (solo != "snare");
            engine.mix[(size_t) RawDub::VoiceId::HiHat].mute.store (solo != "hihat");
            engine.mix[(size_t) RawDub::VoiceId::Perc].mute.store (solo != "perc");
            engine.mix[(size_t) RawDub::VoiceId::Lead].mute.store (solo != "lead");
        }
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
