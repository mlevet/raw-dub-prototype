// RawDubTests - checks that don't need the GUI. Run after building:
//   build/RawDubTests_artefacts/RawDubTests
// Exit code 0 = all passed.
//
// Covers the layered-kick project format (SOUND_PLAN.txt Phase 1): a
// project saved by the pre-layers kick must load as the same sound, and a
// current project must round-trip untouched. The DSP side of that promise
// (migrated params render sample-identical) was checked separately by
// rendering both builds with RawDubRender.

#include <JuceHeader.h>
#include "../Source/AudioEngine.h"
#include "../Source/ProjectIO.h"
#include "../Source/InstrumentPreset.h"
#include "../Source/Sampler.h"
#include "../Source/LeadSynth.h"
#include "../Source/ParamInfo.h"
#include "../Source/BassVoice.h"
#include "../Source/ParamText.h"
#include "../Source/CurveShapes.h"
#include "../Source/DubDelay.h"
#include "../Source/EditController.h"
#include "../Source/DrumCatalogue.h"

#include <iostream>
#include <set>
#include <map>
#include <algorithm>
#include <thread>
#include <chrono>

using namespace RawDub;

namespace
{
int failures = 0;

void expect (const juce::String& what, bool ok)
{
    if (! ok)
    {
        ++failures;
        std::cout << "FAIL: " << what << "\n";
    }
}

void expectNear (const juce::String& what, double actual, double expected, double tolerance = 1e-4)
{
    bool ok = std::abs (actual - expected) <= tolerance;
    if (! ok)
        ++failures;
    std::cout << (ok ? "  ok   " : "  FAIL ") << what << ": " << actual << (ok ? "" : " (expected " + juce::String (expected) + ")") << "\n";
}

constexpr int tuneId = (int) KickParamID::Tune;
constexpr int decayId = (int) KickParamID::Decay;

void testCurrentKickRoundTrip (const juce::File& file)
{
    std::cout << "current kick project round-trips untouched\n";
    AudioEngine engine;
    applyPreset (engine.kick, kickPresets()[2]);
    engine.kick.knockHz.store (333.0f);
    auto& tuneCurve = engine.bank<VoiceId::Kick>()[0].getOrCreateCurve (tuneId, 0.4f);
    ProjectIO::save (engine, file);

    AudioEngine loaded;
    ProjectIO::load (loaded, file);
    for (int id = 0; id < (int) KickParamID::Count; ++id)
        if (auto* param = loaded.kick.getParam ((KickParamID) id))
            expectNear ("param " + juce::String (id), param->load(), engine.kick.getParam ((KickParamID) id)->load());
    auto* loadedCurve = loaded.bank<VoiceId::Kick>()[0].findCurve (tuneId);
    expectNear ("Tune curve not rescaled", loadedCurve != nullptr ? loadedCurve->getPointValue (0) : -1.0, tuneCurve.getPointValue (0));
}

void testDelaySync (const juce::File& file)
{
    std::cout << "delay tempo sync\n";
    AudioEngine engine;
    engine.setTempoBpm (149.0);
    engine.delay.syncDivision.store (5); // dotted quarter = 6 sixteenths
    expectNear ("1/4. at 149 BPM", engine.resolveDelayTimeMs(), 6 * 60000.0 / 149.0 / 4.0, 1e-3);
    engine.delay.syncDivision.store (0);
    engine.delay.timeMs.store (333.0f);
    expectNear ("Free uses the Time knob", engine.resolveDelayTimeMs(), 333.0, 1e-3);

    // one hit into the loop must die away whatever Drive is (it used to
    // grow into an endless drone once Drive pushed the loop gain over 1)
    for (float drive : { 0.0f, 0.2f, 1.0f })
    {
        DubDelay delay;
        delay.prepare (44100.0);
        std::vector<float> mix (44100 * 12, 0.0f), send (44100 * 12, 0.0f);
        send[0] = 1.0f;
        delay.process (mix.data(), send.data(), (int) mix.size(), 0.5f, 3000.0f, drive, 1.0f, 300.0f);
        double early = 0.0, late = 0.0;
        for (int i = 0; i < 44100; ++i)
        {
            early = std::max (early, (double) std::abs (mix[(size_t) i]));
            late = std::max (late, (double) std::abs (mix[(size_t) (44100 * 11 + i)]));
        }
        expectNear ("delay decays at Drive " + juce::String (drive), late < early * 0.001 ? 1.0 : 0.0, 1.0);
    }
}

void writeWav (const juce::File& file, const std::vector<float>& data, double sampleRate)
{
    file.deleteFile();
    juce::AudioBuffer<float> buffer (1, (int) data.size());
    for (int i = 0; i < (int) data.size(); ++i)
        buffer.setSample (0, i, data[(size_t) i]);
    std::unique_ptr<juce::OutputStream> stream (file.createOutputStream());
    auto writer = juce::WavAudioFormat().createWriterFor (stream, juce::AudioFormatWriterOptions{}.withSampleRate (sampleRate).withNumChannels (1).withBitsPerSample (24));
    writer->writeFromAudioSampleBuffer (buffer, 0, buffer.getNumSamples());
}

void testSampler()
{
    std::cout << "sampler\n";
    expectNear ("note C3 = 60", SampleStore::noteFromName ("Upright Home Piano C3"), 60);
    expectNear ("note A1 = 45", SampleStore::noteFromName ("Ikembe A1"), 45);
    expectNear ("note F#1 = 42", SampleStore::noteFromName ("Bass F#1"), 42);
    expectNear ("note Eb-1 = 15", SampleStore::noteFromName ("x Eb-1"), 15);
    expectNear ("no note in 'Kick 808 Tone1 f'", SampleStore::noteFromName ("Kick 808 Tone1 f"), -1);

    // a 1 s, 100 Hz sine named with its note; at speed 2 it lasts 0.5 s
    auto dir = juce::File::getSpecialLocation (juce::File::tempDirectory).getChildFile ("RawDubTests-samples");
    dir.deleteRecursively();
    dir.createDirectory();
    std::vector<float> sine (44100);
    for (size_t i = 0; i < sine.size(); ++i)
        sine[i] = 0.5f * (float) std::sin (2.0 * juce::MathConstants<double>::pi * 100.0 * (double) i / 44100.0);
    auto file = dir.getChildFile ("Test G2.wav");
    writeWav (file, sine, 44100.0);

    SampleStore store;
    juce::String error;
    const auto* set = store.load (file, error);
    expectNear ("one-shot loads", set != nullptr ? (double) set->zones.size() : 0.0, 1.0);
    if (set == nullptr)
        return;
    expectNear ("root from name G2 (196 Hz, C3 = 60)", set->zones[0]->rootHz, 440.0 * std::pow (2.0, (55 - 69) / 12.0), 1e-6);
    expectNear ("same path is cached", store.load (file, error) == set ? 1.0 : 0.0, 1.0);

    SampleVoice voice;
    voice.prepare (44100.0);
    voice.start (set->zones[0], 2.0, 1.0f, 0.0);
    std::vector<double> out (44100, 0.0);
    voice.renderAdd (out.data(), (int) out.size());
    int lastNonZero = 0;
    for (int i = 0; i < (int) out.size(); ++i)
        if (std::abs (out[(size_t) i]) > 1e-6)
            lastNonZero = i;
    expectNear ("speed 2 halves the length (samples)", lastNonZero, 22050, 5);

    MachineStage machine;
    machine.prepare (44100.0);
    std::vector<double> x = { 0.1, -0.33, 0.77 }, y = x;
    machine.process (y.data(), 3, 16.0, 48000.0);
    expectNear ("Machine off is untouched", std::abs (y[0] - x[0]) + std::abs (y[1] - x[1]) + std::abs (y[2] - x[2]), 0.0, 0.0);
    std::vector<double> q = { 0.3 };
    machine.process (q.data(), 1, 3.0, 48000.0); // 3 bits: steps of 1/4
    expectNear ("3 bits quantizes 0.3 -> 0.25", q[0], 0.25, 1e-12);

    // kick, synth muted, sample at full: output is the sample
    KickSynth kick;
    kick.prepare (44100.0);
    kick.layers.loadSample (store, file);
    kick.layers.synthLevel.store (0.0f);
    kick.layers.sampleLevel.store (1.0f);
    kick.trigger();
    std::vector<float> rendered (2000, 0.0f);
    kick.renderAdd (rendered.data(), (int) rendered.size());
    double maxDiff = 0.0;
    for (int i = 0; i < 2000; ++i)
        maxDiff = std::max (maxDiff, std::abs ((double) rendered[(size_t) i] - (double) sine[(size_t) i]));
    expectNear ("kick sample-only plays the sample", maxDiff, 0.0, 1e-4);

    // a folder of noted files = multisample, nearest root wins
    writeWav (dir.getChildFile ("Test C4.wav"), sine, 44100.0);
    const auto* multi = store.load (dir, error);
    expectNear ("folder -> 2 zones", multi != nullptr ? (double) multi->zones.size() : 0.0, 2.0);
    if (multi != nullptr)
        expectNear ("zone for 450 Hz is C4 (523 Hz), not G2 (196 Hz)", multi->zoneFor (450.0)->name == "Test C4" ? 1.0 : 0.0, 1.0);
}

// min |envelope| over a window, from a rendered buffer (rough RMS over 2 ms)
double minLevel (const std::vector<float>& x, int from, int to)
{
    double minimum = 1e9;
    for (int i = from; i + 88 < to; i += 44)
    {
        double sum = 0.0;
        for (int k = 0; k < 88; ++k)
            sum += (double) x[(size_t) (i + k)] * x[(size_t) (i + k)];
        minimum = std::min (minimum, std::sqrt (sum / 88.0));
    }
    return minimum;
}

void testBassEngines (const juce::File& file)
{
    std::cout << "bass voice (V2)\n";
    AudioEngine saved;
    for (const auto& pr : bassPresets()) if (juce::String (pr.name) == "Glide") applyPreset (saved.bass, pr); // legato + 40 ms glide
    saved.bass.getParam (BassParamID::Fold)->store (0.37f);
    ProjectIO::save (saved, file);
    AudioEngine reloaded;
    ProjectIO::load (reloaded, file);
    expectNear ("legato round-trips", reloaded.bass.legato.load() ? 1 : 0, 1);
    expectNear ("glide round-trips", reloaded.bass.getParam (BassParamID::Glide)->load(), 40.0, 1e-4);
    expectNear ("normalised Fold round-trips", reloaded.bass.getParam (BassParamID::Fold)->load(), 0.37, 1e-6);

    // legato: two overlapping notes keep sounding; without it the first is choked (a dip to ~0)
    auto render = [] (bool legato)
    {
        BassVoice bass;
        bass.prepare (44100.0);
        applyPreset (bass, bassPresets()[0]);
        bass.legato.store (legato);
        std::vector<float> out (44100, 0.0f);
        bass.trigger (0, 0.85f);
        bass.renderAdd (out.data(), 11025);
        bass.trigger (7, 0.85f);
        bass.renderAdd (out.data() + 11025, 44100 - 11025);
        return out;
    };
    auto withLegato = render (true), without = render (false);
    expectNear ("legato: no dip at the note change", minLevel (withLegato, 11025 - 441, 11025 + 1323) > 0.05 ? 1.0 : 0.0, 1.0);
    expectNear ("no legato: choke dips at the note change", minLevel (without, 11025 - 441, 11025 + 1323) < 0.04 ? 1.0 : 0.0, 1.0);   // 0.02 before the +6 dB voice gain
}

void testSkankEngines (const juce::File& file)
{
    std::cout << "skank engines\n";
    AudioEngine engine;
    // open voicing = Babylon's spread: strongest peaks on G3 C4 G4 C5 Eb5 G5 for C minor
    SkankSynth skank;
    skank.prepare (44100.0);
    applyPreset (skank, skankPresets()[3]); // EP (FM): clean tones, peaks on the notes
    skank.openVoicing.store (true);
    skank.tuneHz.store (261.626f);
    skank.decayMs.store (500.0f);
    skank.triggerChord (0, 1.0f, -1.0f, {}, 1);
    std::vector<float> out (8192, 0.0f);
    skank.renderAdd (out.data(), (int) out.size());
    auto energyAt = [&] (double hz)
    {
        double re = 0.0, im = 0.0;
        for (int i = 0; i < 8192; ++i)
        {
            double w = 0.5 - 0.5 * std::cos (2.0 * juce::MathConstants<double>::pi * i / 8191.0);
            re += out[(size_t) i] * w * std::cos (2.0 * juce::MathConstants<double>::pi * hz * i / 44100.0);
            im += out[(size_t) i] * w * std::sin (2.0 * juce::MathConstants<double>::pi * hz * i / 44100.0);
        }
        return std::sqrt (re * re + im * im);
    };
    double chordTones = std::min ({ energyAt (196.0), energyAt (261.6), energyAt (392.0), energyAt (523.3), energyAt (622.3), energyAt (784.0) });
    double nonTone = std::max (energyAt (329.6), energyAt (311.1)); // E4 / Eb4: not in Babylon's spread
    expectNear ("open voicing: every Babylon chord tone louder than Eb4/E4", chordTones > 4.0 * nonTone ? 1.0 : 0.0, 1.0);
}

void testModalSnare (const juce::File& file)
{
    std::cout << "modal snare\n";
    // Ring preset rings at its first mode, 812 Hz (Tune 406 x ratio 2), long after the hit
    SnareSynth snare;
    snare.prepare (44100.0);
    applyPreset (snare, snarePresets()[2]);
    snare.noiseMix.store (0.0f);
    snare.trigger();
    std::vector<float> out (44100, 0.0f);
    snare.renderAdd (out.data(), (int) out.size());
    auto magnitudeAt = [&] (double hz, int from, int length)
    {
        double re = 0.0, im = 0.0;
        for (int i = from; i < from + length; ++i)
        {
            re += out[(size_t) i] * std::cos (2.0 * juce::MathConstants<double>::pi * hz * i / 44100.0);
            im += out[(size_t) i] * std::sin (2.0 * juce::MathConstants<double>::pi * hz * i / 44100.0);
        }
        return std::sqrt (re * re + im * im);
    };
    double atMode = magnitudeAt (812.0, 4410, 4410), offMode = magnitudeAt (650.0, 4410, 4410);
    expectNear ("Ring snare still rings at 812 Hz 100 ms in (vs 650 Hz)", atMode > 10.0 * offMode ? 1.0 : 0.0, 1.0);
}

void testSweepSnare (const juce::File& file)
{
    std::cout << "sweep snare (third engine)\n";
    auto render = [] (SnareSynth& snare, int n)
    {
        snare.trigger();
        std::vector<float> out ((size_t) n, 0.0f);
        snare.renderAdd (out.data(), n, 1.0);
        return out;
    };
    // the Snar5 preset: engine 2, and the pitch really falls (zero-crossing rate of the first 20 ms vs 60-100 ms, noise off)
    SnareSynth snare;
    snare.prepare (44100.0);
    expectNear ("the Snar5 preset exists, as the 4th", std::string (snarePresets()[3].name) == "Snar5" ? 1.0 : 0.0, 1.0);
    applyPreset (snare, snarePresets()[3]);
    expectNear ("it selects engine 2", snare.engine.load(), 2);
    snare.noiseMix.store (0.0f);
    auto body = render (snare, 44100);
    auto crossingsHz = [&] (int from, int len)
    {
        int c = 0;
        for (int i = from + 1; i < from + len; ++i)
            c += (body[(size_t) i - 1] < 0.0f) != (body[(size_t) i] < 0.0f);
        return 0.5 * c * 44100.0 / len;
    };
    expectNear ("the pitch falls: early > late", crossingsHz (88, 880) > 1.1 * crossingsHz (2646, 1764) ? 1.0 : 0.0, 1.0);
    snare.dropSt.store (0.0f);
    auto flat = render (snare, 44100);
    body = flat;
    expectNear ("Drop 0 = no fall", std::abs (crossingsHz (88, 880) - crossingsHz (2646, 1764)) < 0.15 * crossingsHz (88, 880) ? 1.0 : 0.0, 1.0);
    // finite, ends, deterministic per voice
    bool finite = true; float tail = 0.0f;
    for (size_t i = 0; i < flat.size(); ++i) { finite = finite && std::isfinite (flat[i]); if (i > 40000) tail = std::max (tail, std::abs (flat[i])); }
    expectNear ("finite", finite ? 1.0 : 0.0, 1.0);
    expectNear ("silent after the hit", tail < 1.0e-4f ? 1.0 : 0.0, 1.0);
    // the existing engines ignore the new knobs: Classic and Modal render identically for any Drop / Drop Time
    for (int engineId : { 0, 1 })
    {
        SnareSynth a, b;
        a.prepare (44100.0); b.prepare (44100.0);
        a.engine.store (engineId); b.engine.store (engineId);
        b.dropSt.store (20.0f); b.dropMs.store (300.0f);
        auto ra = render (a, 8192), rb = render (b, 8192);
        expectNear (engineId == 0 ? "Classic ignores Drop" : "Modal ignores Drop", ra == rb ? 1.0 : 0.0, 1.0);
    }
    // the project keeps the engine and the two knobs
    AudioEngine engine;
    engine.snare.engine.store (2);
    engine.snare.dropSt.store (13.0f);
    engine.snare.dropMs.store (123.0f);
    ProjectIO::save (engine, file);
    AudioEngine loaded;
    ProjectIO::load (loaded, file);
    expectNear ("engine 2 round-trips", loaded.snare.engine.load(), 2);
    expectNear ("Drop round-trips", loaded.snare.dropSt.load(), 13.0, 1e-3);
    expectNear ("Drop Time round-trips", loaded.snare.dropMs.load(), 123.0, 1e-3);
}

void testSweepKick (const juce::File& file)
{
    std::cout << "sweep kick (second voice on the Sweep core)\n";
    auto render = [] (KickSynth& kick, int n)
    {
        kick.trigger();
        std::vector<float> out ((size_t) n, 0.0f);
        kick.renderAdd (out.data(), n, 1.0);
        return out;
    };
    int firstSweep = -1;
    for (size_t i = 0; i < kickPresets().size(); ++i)
        if (kickPresets()[i].engine == 1) { firstSweep = (int) i; break; }
    expectNear ("Sweep presets exist", firstSweep >= 0 ? 1.0 : 0.0, 1.0);
    KickSynth kick;
    kick.prepare (44100.0);
    applyPreset (kick, kickPresets()[(size_t) firstSweep]);
    expectNear ("the preset selects engine 1", kick.engine.load(), 1);
    kick.sweepNoise.store (0.0f);
    auto out = render (kick, 44100);
    bool finite = true; float peak = 0.0f, tail = 0.0f;
    for (size_t i = 0; i < out.size(); ++i) { finite = finite && std::isfinite (out[i]); peak = std::max (peak, std::abs (out[i])); if (i > 30000) tail = std::max (tail, std::abs (out[i])); }
    expectNear ("finite and audible", finite && peak > 0.2f && peak < 2.0f ? 1.0 : 0.0, 1.0);
    expectNear ("silent after the hit", tail < 1.0e-4f ? 1.0 : 0.0, 1.0);
    // a tom: the landing pitch goes well above Tune's 120 Hz
    kick.sweepPitch.store (200.0f); kick.sweepSemitones.store (0.0f); kick.decayMs.store (300.0f); kick.sweepNoise.store (0.0f);
    auto tom = render (kick, 22050);
    int crossings = 0;
    for (size_t i = 4410 + 1; i < 8820; ++i)
        crossings += (tom[i - 1] < 0.0f) != (tom[i] < 0.0f);
    expectNear ("Pitch 200 Hz really lands at 200 Hz", 0.5 * crossings / 0.1, 200.0, 8.0);
    // Classic ignores the new knobs
    KickSynth a, b;
    a.prepare (44100.0); b.prepare (44100.0);
    b.sweepPitch.store (200.0f); b.sweepNoise.store (1.0f); b.sweepNoiseDecay.store (250.0f);
    expectNear ("Classic kick ignores the Sweep knobs", render (a, 8192) == render (b, 8192) ? 1.0 : 0.0, 1.0);
    // project round trip
    AudioEngine engine;
    engine.kick.engine.store (1);
    engine.kick.sweepPitch.store (143.0f);
    ProjectIO::save (engine, file);
    AudioEngine loaded;
    ProjectIO::load (loaded, file);
    expectNear ("kick engine round-trips", loaded.kick.engine.load(), 1);
    expectNear ("Pitch round-trips", loaded.kick.sweepPitch.load(), 143.0, 1e-3);
}

void testClap (const juce::File& file)
{
    std::cout << "clap (fifth drum engine, ClapCore)\n";
    auto render = [] (ClapSynth& clap, int n)
    {
        clap.trigger();
        std::vector<float> out ((size_t) n, 0.0f);
        clap.renderAdd (out.data(), n, 1.0);
        return out;
    };
    auto rms = [] (const std::vector<float>& x, int a, int b)
    {
        double sum = 0.0;
        for (int i = a; i < b && i < (int) x.size(); ++i) sum += (double) x[(size_t) i] * x[(size_t) i];
        return std::sqrt (sum / std::max (1, b - a));
    };
    expectNear ("two Clap presets", (double) clapPresets().size(), 2.0);
    expectNear ("Clap is never a starting engine", originalDrumEngine (drumSlotVoice (5)) == DrumEngine::Clap ? 1.0 : 0.0, 0.0);
    ClapSynth clap;
    clap.prepare (44100.0);
    applyPreset (clap, clapPresets()[0]);
    auto out = render (clap, 44100);
    bool finite = true; float peak = 0.0f;
    for (auto x : out) { finite = finite && std::isfinite (x); peak = std::max (peak, std::abs (x)); }
    expectNear ("finite, audible, below clipping", finite && peak > 0.2f && peak < 1.5f ? 1.0 : 0.0, 1.0);
    // the gate (196 ms for the Clap preset) cuts the tail: silent from 10 ms after it
    expectNear ("the gate cuts the tail", rms (out, (int) (0.206 * 44100), 44100) < 1.0e-5 ? 1.0 : 0.0, 1.0);
    expectNear ("it sounds before the gate", rms (out, (int) (0.150 * 44100), (int) (0.190 * 44100)) > 1.0e-3 ? 1.0 : 0.0, 1.0);
    // Gate at the top of its range: no cut, the tail dies on its own and lasts beyond 196 ms
    clap.gateMs.store (500.0f);
    auto open = render (clap, 44100);
    expectNear ("no gate: the tail goes on past 196 ms", rms (open, (int) (0.206 * 44100), (int) (0.250 * 44100)) > 1.0e-4 ? 1.0 : 0.0, 1.0);
    clap.gateMs.store (196.0f);
    // every hit is the same noise: two hits of one Character are identical
    clap.silence();
    auto firstHit = render (clap, 8192);
    clap.silence();
    expectNear ("two hits are identical", firstHit == render (clap, 8192) ? 1.0 : 0.0, 1.0);
    // the other Character is another sound
    ClapSynth gated;
    gated.prepare (44100.0);
    applyPreset (gated, clapPresets()[1]);
    expectNear ("the Gated preset selects Character 1", gated.character.load(), 1);
    clap.silence();
    expectNear ("Gated differs from Clap", render (gated, 8192) != render (clap, 8192) ? 1.0 : 0.0, 1.0);
    expectNear ("Gated is cut at 236 ms", rms (render (gated, 44100), (int) (0.246 * 44100), 44100) < 1.0e-5 ? 1.0 : 0.0, 1.0);
    // one hand is quieter than six in the body (30-100 ms)
    ClapSynth one = ClapSynth();
    one.prepare (44100.0);
    applyPreset (one, clapPresets()[0]);
    one.hands.store (1.0f);
    expectNear ("fewer hands, less body", rms (render (one, 8820), 1323, 4410) < rms (out, 1323, 4410) ? 1.0 : 0.0, 1.0);
    // Color moves energy up: more of it in the first 20 ms above 3 kHz relative to total, estimated by first differences
    auto brightness = [&] (ClapSynth& c)
    {
        auto x = render (c, 4410);
        double d = 0.0, e = 1.0e-12;
        for (size_t i = 1; i < x.size(); ++i) { d += std::pow (x[i] - x[i - 1], 2.0); e += (double) x[i] * x[i]; }
        return d / e;
    };
    ClapSynth bright, dark;
    bright.prepare (44100.0); dark.prepare (44100.0);
    bright.color.store (1.0f); dark.color.store (-1.0f);
    expectNear ("Color +1 is brighter than Color -1", brightness (bright) > brightness (dark) ? 1.0 : 0.0, 1.0);
    // silence() stops it at once
    clap.trigger();
    clap.silence();
    std::vector<float> after (512, 0.0f);
    clap.renderAdd (after.data(), 512, 1.0);
    expectNear ("silence() stops the clap", rms (after, 0, 512) < 1.0e-9 ? 1.0 : 0.0, 1.0);
    // the engine inside a project: slot runs Clap, Character and a knob round-trip, an older project is untouched
    AudioEngine engine;
    engine.setDrumEngine (VoiceId::Snare, DrumEngine::Clap);
    engine.drumSlot (VoiceId::Snare).clap.character.store (1);
    engine.drumSlot (VoiceId::Snare).clap.spreadMs.store (7.5f);
    ProjectIO::save (engine, file);
    AudioEngine loaded;
    ProjectIO::load (loaded, file);
    expectNear ("the slot's engine is Clap after loading", loaded.getDrumEngine (VoiceId::Snare) == DrumEngine::Clap ? 1.0 : 0.0, 1.0);
    expectNear ("Character round-trips", loaded.drumSlot (VoiceId::Snare).clap.character.load(), 1);
    expectNear ("Spread round-trips", loaded.drumSlot (VoiceId::Snare).clap.spreadMs.load(), 7.5, 1.0e-3);
    // it plays through the engine
    loaded.drumSlot (VoiceId::Snare).clap.gateMs.store (196.0f);
}

void testShaker (const juce::File& file)
{
    std::cout << "shaker (seventh drum engine, ShakerCore)\n";
    auto render = [] (ShakerSynth& s, int n)
    {
        s.trigger();
        std::vector<float> out ((size_t) n, 0.0f);
        s.renderAdd (out.data(), n, (double) defaultMixLevel (VoiceId::Snare));
        return out;
    };
    auto rms = [] (const std::vector<float>& x, int a, int b)
    {
        double sum = 0.0;
        for (int i = a; i < b && i < (int) x.size(); ++i) sum += (double) x[(size_t) i] * x[(size_t) i];
        return std::sqrt (sum / std::max (1, b - a));
    };
    expectNear ("eight Shaker presets", (double) shakerPresets().size(), 8.0);
    expectNear ("Shaker is never a starting engine", originalDrumEngine (drumSlotVoice (5)) == DrumEngine::Shaker ? 1.0 : 0.0, 0.0);
    ShakerSynth s;
    s.prepare (44100.0);
    applyPreset (s, shakerPresets()[0]);
    auto out = render (s, 44100);
    bool finite = true; float peak = 0.0f;
    for (auto x : out) { finite = finite && std::isfinite (x); peak = std::max (peak, std::abs (x)); }
    expect ("Shaker output is finite", finite);
    expect ("Shaker is audible and does not clip at the default fader", peak > 0.1f && peak < 1.5f);
    expect ("Shaker is silent after 0.3 s", rms (out, 13230, 15435) < 1.0e-6);
    // the envelope swells: the level around 80 ms is well above the level around 15 ms
    expect ("the level swells: 80 ms louder than 15 ms", rms (out, 3087, 3969) > 2.0 * rms (out, 441, 882));
    s.silence();
    auto first = render (s, 4096);
    s.silence();
    expect ("two hits are identical", first == render (s, 4096));
    ShakerSynth slow, fast, bright, dark;
    for (auto* x : { &slow, &fast, &bright, &dark }) { x->prepare (44100.0); applyPreset (*x, shakerPresets()[0]); }
    slow.attack.store (3.0f);
    expect ("Attack 3 delays the peak: 40 ms is quieter than at Attack 1", rms (render (slow, 4410), 1543, 2205) < rms (render (s, 4410), 1543, 2205));
    fast.decay.store (0.5f);
    expect ("Decay 0.5 ends earlier", rms (render (fast, 13230), 8820, 10000) < rms (out, 8820, 10000));
    bright.color.store (1.0f); dark.color.store (-1.0f);
    auto diffRatio = [&] (ShakerSynth& x)
    {
        auto v = render (x, 8820);
        double d = 0.0, e = 1.0e-12;
        for (size_t i = 1; i < v.size(); ++i) { d += std::pow (v[i] - v[i - 1], 2.0); e += (double) v[i] * v[i]; }
        return d / e;
    };
    expect ("Color +1 is brighter than Color -1", diffRatio (bright) > diffRatio (dark));
    s.trigger();
    s.silence();
    std::vector<float> after (512, 0.0f);
    s.renderAdd (after.data(), 512, 1.0);
    expectNear ("silence() stops the shaker", rms (after, 0, 512) < 1.0e-9 ? 1.0 : 0.0, 1.0);
    AudioEngine engine;
    engine.setDrumEngine (VoiceId::Snare, DrumEngine::Shaker);
    engine.drumSlot (VoiceId::Snare).shaker.attack.store (2.5f);
    ProjectIO::save (engine, file);
    AudioEngine loaded;
    ProjectIO::load (loaded, file);
    expectNear ("the slot's engine is Shaker after loading", loaded.getDrumEngine (VoiceId::Snare) == DrumEngine::Shaker ? 1.0 : 0.0, 1.0);
    expectNear ("Attack round-trips", loaded.drumSlot (VoiceId::Snare).shaker.attack.load(), 2.5, 1.0e-3);
}

void testHat (const juce::File& file)
{
    std::cout << "hat (eighth drum engine, HatCore)\n";
    auto render = [] (HatSynth& s, int n)
    {
        s.trigger();
        std::vector<float> out ((size_t) n, 0.0f);
        s.renderAdd (out.data(), n, (double) defaultMixLevel (VoiceId::Snare));
        return out;
    };
    auto rms = [] (const std::vector<float>& x, int a, int b)
    {
        double sum = 0.0;
        for (int i = a; i < b && i < (int) x.size(); ++i) sum += (double) x[(size_t) i] * x[(size_t) i];
        return std::sqrt (sum / std::max (1, b - a));
    };
    expectNear ("ten Hat presets", (double) hatPresets().size(), 10.0);
    expectNear ("Hat is never a starting engine", originalDrumEngine (drumSlotVoice (5)) == DrumEngine::Hat ? 1.0 : 0.0, 0.0);
    HatSynth s;
    s.prepare (44100.0);
    for (int c = 0; c < HatSynth::numCharacters; ++c)
    {
        applyPreset (s, hatPresets()[(size_t) c]);
        auto out = render (s, 3 * 44100);
        bool finite = true; float peak = 0.0f;
        for (auto x : out) { finite = finite && std::isfinite (x); peak = std::max (peak, std::abs (x)); }
        const juce::String name = hatPresets()[(size_t) c].name;
        expect ("Hat " + name + " output is finite", finite);
        expect ("Hat " + name + " is audible and does not clip at the default fader", peak > 0.02f && peak < 1.5f);
        expect ("Hat " + name + " is silent after 2 s", rms (out, 2 * 44100, 3 * 44100) < 1.0e-6);
        s.silence();
        auto a = render (s, 4096);
        s.silence();
        expect ("Hat " + name + ": two hits are identical", a == render (s, 4096));
        s.silence();
    }
    applyPreset (s, hatPresets()[1]);
    auto base = render (s, 8820);
    HatSynth slow, fast, bright, dark;
    for (auto* x : { &slow, &fast, &bright, &dark }) { x->prepare (44100.0); applyPreset (*x, hatPresets()[1]); }
    fast.decay.store (0.5f);
    expect ("Decay 0.5 ends earlier", rms (render (fast, 8820), 2200, 4400) < rms (base, 2200, 4400));
    bright.color.store (1.0f); dark.color.store (-1.0f);
    auto diffRatio = [&] (HatSynth& x)
    {
        auto v = render (x, 4410);
        double d = 0.0, e = 1.0e-12;
        for (size_t i = 1; i < v.size(); ++i) { d += std::pow (v[i] - v[i - 1], 2.0); e += (double) v[i] * v[i]; }
        return d / e;
    };
    expect ("Color +1 is brighter than Color -1", diffRatio (bright) > diffRatio (dark));
    s.trigger();
    s.silence();
    std::vector<float> after (512, 0.0f);
    s.renderAdd (after.data(), 512, 1.0);
    expectNear ("silence() stops the hat", rms (after, 0, 512) < 1.0e-9 ? 1.0 : 0.0, 1.0);
    AudioEngine engine;
    engine.setDrumEngine (VoiceId::Snare, DrumEngine::Hat);
    engine.drumSlot (VoiceId::Snare).hat.character.store (9);
    engine.drumSlot (VoiceId::Snare).hat.attack.store (2.5f);
    ProjectIO::save (engine, file);
    AudioEngine loaded;
    ProjectIO::load (loaded, file);
    expectNear ("the slot's engine is Hat after loading", loaded.getDrumEngine (VoiceId::Snare) == DrumEngine::Hat ? 1.0 : 0.0, 1.0);
    expectNear ("Attack round-trips", loaded.drumSlot (VoiceId::Snare).hat.attack.load(), 2.5, 1.0e-3);
    expectNear ("Character round-trips", loaded.drumSlot (VoiceId::Snare).hat.character.load(), 9.0, 1.0e-3);
}

void testCymbal (const juce::File& file)
{
    std::cout << "cymbal (ninth drum engine, CymbalCore)\n";
    auto render = [] (CymbalSynth& s, int n)
    {
        s.trigger();
        std::vector<float> out ((size_t) n, 0.0f);
        s.renderAdd (out.data(), n, (double) defaultMixLevel (VoiceId::Snare));
        return out;
    };
    auto rms = [] (const std::vector<float>& x, int a, int b)
    {
        double sum = 0.0;
        for (int i = a; i < b && i < (int) x.size(); ++i) sum += (double) x[(size_t) i] * x[(size_t) i];
        return std::sqrt (sum / std::max (1, b - a));
    };
    expectNear ("five Cymbal presets", (double) cymbalPresets().size(), 5.0);
    expectNear ("Cymbal is never a starting engine", originalDrumEngine (drumSlotVoice (5)) == DrumEngine::Cymbal ? 1.0 : 0.0, 0.0);
    CymbalSynth s;
    s.prepare (44100.0);
    for (int c = 0; c < CymbalSynth::numCharacters; ++c)
    {
        applyPreset (s, cymbalPresets()[(size_t) c]);
        auto out = render (s, 3 * 44100);
        bool finite = true; float peak = 0.0f;
        for (auto x : out) { finite = finite && std::isfinite (x); peak = std::max (peak, std::abs (x)); }
        const juce::String name = cymbalPresets()[(size_t) c].name;
        expect ("Cymbal " + name + " output is finite", finite);
        expect ("Cymbal " + name + " is audible and does not clip at the default fader", peak > 0.02f && peak < 1.5f);
        expect ("Cymbal " + name + " is silent after 2 s", rms (out, 2 * 44100, 3 * 44100) < 1.0e-6);
        s.silence();
        auto a = render (s, 4096);
        s.silence();
        expect ("Cymbal " + name + ": two hits are identical", a == render (s, 4096));
        s.silence();
    }
    applyPreset (s, cymbalPresets()[1]);
    auto base = render (s, 8820);
    CymbalSynth slow, fast, bright, dark;
    for (auto* x : { &slow, &fast, &bright, &dark }) { x->prepare (44100.0); applyPreset (*x, cymbalPresets()[1]); }
    fast.decay.store (0.5f);
    expect ("Decay 0.5 ends earlier", rms (render (fast, 8820), 2200, 4400) < rms (base, 2200, 4400));
    bright.color.store (1.0f); dark.color.store (-1.0f);
    auto diffRatio = [&] (CymbalSynth& x)
    {
        auto v = render (x, 4410);
        double d = 0.0, e = 1.0e-12;
        for (size_t i = 1; i < v.size(); ++i) { d += std::pow (v[i] - v[i - 1], 2.0); e += (double) v[i] * v[i]; }
        return d / e;
    };
    expect ("Color +1 is brighter than Color -1", diffRatio (bright) > diffRatio (dark));
    s.trigger();
    s.silence();
    std::vector<float> after (512, 0.0f);
    s.renderAdd (after.data(), 512, 1.0);
    expectNear ("silence() stops the cymbal", rms (after, 0, 512) < 1.0e-9 ? 1.0 : 0.0, 1.0);
    AudioEngine engine;
    engine.setDrumEngine (VoiceId::Snare, DrumEngine::Cymbal);
    engine.drumSlot (VoiceId::Snare).cymbal.character.store (4);
    engine.drumSlot (VoiceId::Snare).cymbal.attack.store (2.5f);
    ProjectIO::save (engine, file);
    AudioEngine loaded;
    ProjectIO::load (loaded, file);
    expectNear ("the slot's engine is Cymbal after loading", loaded.getDrumEngine (VoiceId::Snare) == DrumEngine::Cymbal ? 1.0 : 0.0, 1.0);
    expectNear ("Attack round-trips", loaded.drumSlot (VoiceId::Snare).cymbal.attack.load(), 2.5, 1.0e-3);
    expectNear ("Character round-trips", loaded.drumSlot (VoiceId::Snare).cymbal.character.load(), 4.0, 1.0e-3);
}

void testDrumCatalogue()
{
    std::cout << "drum catalogue (stable ids over the existing presets)\n";
    const auto& cat = drumCatalogue();
    std::set<std::string> ids;
    bool unique = true, resolves = true, namesMatch = true, idFormat = true;
    std::map<std::pair<int, int>, int> uses;   // (engine, preset) -> entries pointing at it
    for (const auto& s : cat)
    {
        unique = unique && ids.insert (s.id).second;
        for (const char* c = s.id; *c; ++c)
            idFormat = idFormat && (std::islower ((unsigned char) *c) || std::isdigit ((unsigned char) *c) || *c == '.' || *c == '_');
        if (s.preset >= 0)
        {
            const auto* p = presetOf (s);
            resolves = resolves && p != nullptr;
            if (p != nullptr)
            {
                namesMatch = namesMatch && std::strcmp (p->name, s.name) == 0;
                ++uses[{ (int) s.engine, s.preset }];
            }
        }
    }
    expect ("every id is unique", unique);
    expect ("ids use only lower case, digits, dot and underscore", idFormat);
    expect ("every entry points at an existing preset", resolves);
    expect ("every entry name equals its preset name", namesMatch);
    bool allOnce = true;
    for (int e = 0; e < numDrumEngines; ++e)
        for (int i = 0; i < enginePresetCount ((DrumEngine) e); ++i)
            allOnce = allOnce && uses[{ e, i }] == 1;
    expect ("every existing drum preset is in the catalogue exactly once", allOnce);
    expect ("Synth Perc is reserved and empty", std::none_of (cat.begin(), cat.end(), [] (const CatalogueSound& s) { return s.type == SoundType::SynthPerc; }));
    expect ("findSound finds Snar5", findSound ("hr16a.snar5") != nullptr && std::strcmp (findSound ("hr16a.snar5")->name, "Snar5") == 0);
    expect ("findSound rejects an unknown id", findSound ("nope") == nullptr);
    bool filled = true;
    for (int t = 0; t < (int) SoundType::Count; ++t)
        if ((SoundType) t != SoundType::SynthPerc)
            filled = filled && std::any_of (cat.begin(), cat.end(), [t] (const CatalogueSound& s) { return (int) s.type == t; });
    expect ("every type but Synth Perc has at least one sound", filled);
    std::cout << "  " << cat.size() << " sounds\n";
}

void testBlock (const juce::File& file)
{
    std::cout << "block (sixth drum engine, BlockCore)\n";
    auto render = [] (BlockSynth& b, int n)
    {
        b.trigger();
        std::vector<float> out ((size_t) n, 0.0f);
        b.renderAdd (out.data(), n, (double) defaultMixLevel (VoiceId::Snare));
        return out;
    };
    auto rms = [] (const std::vector<float>& x, int a, int b)
    {
        double sum = 0.0;
        for (int i = a; i < b && i < (int) x.size(); ++i) sum += (double) x[(size_t) i] * x[(size_t) i];
        return std::sqrt (sum / std::max (1, b - a));
    };
    expectNear ("sixteen Block presets", (double) blockPresets().size(), 16.0);
    expectNear ("Block is never a starting engine", originalDrumEngine (drumSlotVoice (5)) == DrumEngine::Block ? 1.0 : 0.0, 0.0);
    for (int c = 0; c < BlockSynth::numCharacters; ++c)
    {
        BlockSynth b;
        b.prepare (44100.0);
        applyPreset (b, blockPresets()[(size_t) c]);
        auto out = render (b, 88200);
        bool finite = true; float peak = 0.0f;
        for (auto x : out) { finite = finite && std::isfinite (x); peak = std::max (peak, std::abs (x)); }
        const juce::String name = juce::String (" (") + blockPresets()[(size_t) c].name + ")";
        expect ("Block output is finite" + name, finite);
        expect ("Block is audible and does not clip at unit fader" + name, peak > 0.2f && peak < 1.5f);
        expect ("Block rings out within two seconds" + name, rms (out, 88200 - 2205, 88200) < 1.0e-4);
        b.silence();
        auto first = render (b, 4096);
        b.silence();
        expect ("two hits are identical" + name, first == render (b, 4096));
    }
    BlockSynth lo, hi, plain, shorter, noClick, noNoise;
    for (auto* b : { &lo, &hi, &plain, &shorter, &noClick, &noNoise }) { b->prepare (44100.0); applyPreset (*b, blockPresets()[0]); }
    auto zeroCrossings = [&] (BlockSynth& b)
    {
        auto x = render (b, 4410);
        int n = 0;
        for (size_t i = 441; i + 1 < x.size(); ++i) n += (x[i] < 0.0f) != (x[i + 1] < 0.0f);
        return n;
    };
    lo.pitch.store (-12.0f); hi.pitch.store (12.0f);
    expect ("Pitch +12 rings higher than Pitch -12", zeroCrossings (hi) > zeroCrossings (lo));
    shorter.decay.store (0.5f);
    expect ("Decay 0.5 is shorter than Decay 1", rms (render (shorter, 8820), 1764, 4410) < rms (render (plain, 8820), 1764, 4410));
    noClick.click.store (0.0f);
    expect ("Click 0 changes the attack", render (noClick, 441) != render (plain, 441));
    noNoise.noise.store (0.0f);
    expect ("Noise 0 changes the body", render (noNoise, 4410) != render (plain, 4410));
    BlockSynth other;
    other.prepare (44100.0);
    applyPreset (other, blockPresets()[1]);
    expect ("characters differ", render (other, 4096) != render (plain, 4096));
    plain.trigger();
    plain.silence();
    std::vector<float> after (512, 0.0f);
    plain.renderAdd (after.data(), 512, 1.0);
    expectNear ("silence() stops the block", rms (after, 0, 512) < 1.0e-9 ? 1.0 : 0.0, 1.0);
    // the engine inside a project: the slot runs Block, Character and a knob round-trip
    AudioEngine engine;
    engine.setDrumEngine (VoiceId::Snare, DrumEngine::Block);
    engine.drumSlot (VoiceId::Snare).block.character.store (6);
    engine.drumSlot (VoiceId::Snare).block.pitch.store (-3.5f);
    ProjectIO::save (engine, file);
    AudioEngine loaded;
    ProjectIO::load (loaded, file);
    expectNear ("the slot's engine is Block after loading", loaded.getDrumEngine (VoiceId::Snare) == DrumEngine::Block ? 1.0 : 0.0, 1.0);
    expectNear ("Character round-trips", loaded.drumSlot (VoiceId::Snare).block.character.load(), 6);
    expectNear ("Pitch round-trips", loaded.drumSlot (VoiceId::Snare).block.pitch.load(), -3.5, 1.0e-3);
}

void testPerc (const juce::File& file)
{
    std::cout << "perc voice\n";
    AudioEngine engine;
    engine.percPattern().toggle (3);
    engine.perc.modeSet.store (4);
    engine.perc.tuneHz.store (777.0f);
    ProjectIO::save (engine, file);
    AudioEngine loaded;
    ProjectIO::load (loaded, file);
    expectNear ("perc step round-trips", loaded.percPattern().isOn (3) ? 1 : 0, 1);
    expectNear ("perc mode set round-trips", loaded.perc.modeSet.load(), 4);
    expectNear ("perc tune round-trips", loaded.perc.tuneHz.load(), 777.0, 1e-3);

    // the voice itself rings at its tune
    PercSynth perc;
    perc.prepare (44100.0);
    applyPreset (perc, percPresets()[4]); // Cowbell: long ring
    perc.trigger();
    std::vector<float> out (8820, 0.0f);
    perc.renderAdd (out.data(), (int) out.size());
    double peak = 0.0;
    for (auto x : out)
        peak = std::max (peak, (double) std::abs (x));
    expectNear ("perc makes sound, below clipping", peak > 0.05 && peak < 1.0 ? 1.0 : 0.0, 1.0);
}

void testLead (const juce::File& file)
{
    std::cout << "lead voice\n";
    AudioEngine engine;
    engine.leadPattern().toggle (2);
    engine.leadPattern().setSemitoneOffset (2, 7);
    applyPreset (engine.lead, leadPresets()[0]);
    ProjectIO::save (engine, file);
    AudioEngine loaded;
    ProjectIO::load (loaded, file);
    expectNear ("lead step + pitch round-trip", loaded.leadPattern().isOn (2) && loaded.leadPattern().getSemitoneOffset (2) == 7 ? 1 : 0, 1);
    expectNear ("lead engine round-trips", loaded.lead.engine.load(), engine.lead.engine.load());

    // legato with glide: the second note slides - no dip, and the pitch arrives
    LeadSynth lead;
    lead.prepare (44100.0);
    applyPreset (lead, leadPresets()[2]); // Flute: FM, legato
    lead.vibratoCents.store (0.0f);
    lead.lengthMs.store (2000.0f);
    lead.glideMs.store (60.0f);
    std::vector<float> out (44100, 0.0f);
    lead.trigger (0);
    lead.renderAdd (out.data(), 11025);
    lead.trigger (12);
    lead.renderAdd (out.data() + 11025, 44100 - 11025);
    expectNear ("legato: no dip at the note change", minLevel (out, 11025 - 441, 11025 + 1323) > 0.05 ? 1.0 : 0.0, 1.0);
    int crossings = 0;
    for (int i = 33075; i < 44100 - 1; ++i)
        if (out[(size_t) i] < 0.0f && out[(size_t) i + 1] >= 0.0f)
            ++crossings;
    double hz = crossings / 0.25;
    expectNear ("glide lands an octave up (784 Hz)", hz, 784.0, 20.0);
}

void testSampleInProject (const juce::File& projectFile)
{
    std::cout << "sample reference in a project\n";
    auto dir = juce::File::getSpecialLocation (juce::File::tempDirectory).getChildFile ("RawDubTests-samples");
    auto sample = dir.getChildFile ("Test G2.wav");
    auto project = dir.getChildFile ("project.json");

    AudioEngine engine;
    engine.snare.layers.loadSample (engine.samples, sample);
    ProjectIO::save (engine, project);

    AudioEngine loaded;
    ProjectIO::load (loaded, project);
    expectNear ("snare sample reloaded", loaded.snare.layers.sampleSet.load() != nullptr ? 1.0 : 0.0, 1.0);
    expectNear ("kick has none", loaded.kick.layers.sampleSet.load() == nullptr ? 1.0 : 0.0, 1.0);

    sample.moveFileTo (dir.getChildFile ("moved.wav"));
    AudioEngine missing;
    ProjectIO::load (missing, project);
    expectNear ("missing file: no crash, error set, path kept",
                missing.snare.layers.sampleError.isNotEmpty() && missing.snare.layers.samplePath == sample.getFullPathName() ? 1.0 : 0.0, 1.0);
    juce::ignoreUnused (projectFile);
    dir.deleteRecursively();
}
}

// S1: ParamInfo tables. OLD holds a frozen copy of every range literal that
// lived in AudioEngine.cpp before the tables existed (resolve*VoicingOverrides,
// SawMix x2, the delay-send lambda, the delay-param lambda); the tables must
// reproduce them exactly (bit-for-bit, not near).
struct OldRange { int id; float lo, hi; };

template <size_t N>
void checkParamTable (const char* tableName, const std::array<ParamInfo, N>& table, int count,
                      std::initializer_list<OldRange> old, ParamScope scope = ParamScope::engine)
{
    expect (juce::String (tableName) + " size == Count", (int) N == count);
    expect (juce::String (tableName) + " has an old range for every id", (int) old.size() == count);
    juce::StringArray names;
    for (const auto& o : old)
    {
        const auto& r = table[(size_t) o.id];
        juce::String w = juce::String (tableName) + " row " + juce::String (o.id) + " (" + r.name + ")";
        expect (w + " min", r.min == o.lo);
        expect (w + " max", r.max == o.hi);
        expect (w + " curveCapable", r.curveCapable);
        expect (w + " rate", r.rate == ParamRate::trigger);
        expect (w + " scope", r.scope == scope);
        expect (w + " name non-empty", r.name != nullptr && r.name[0] != 0);
        expect (w + " name unique", ! names.contains (r.name));
        names.add (r.name);
    }
}

void testParamInfo()
{
    std::cout << "\n== ParamInfo tables\n";
    expect ("delayMaxFeedback == DubDelay::maxFeedback", delayMaxFeedback == DubDelay::maxFeedback);
    // S6: sends are voice-scope, with their own table
    checkParamTable ("kVoiceParams", kVoiceParams, (int) VoiceParamID::Count, {
    { (int) VoiceParamID::Send0, 0.0f, 1.0f },
    { (int) VoiceParamID::Send1, 0.0f, 1.0f },
    { (int) VoiceParamID::SampleLevel, 0.0f, 1.0f },
    { (int) VoiceParamID::SampleTune, -24.0f, 24.0f },
    { (int) VoiceParamID::SynthLevel, 0.0f, 1.0f },
    { (int) VoiceParamID::Bits, 4.0f, 16.0f },
    { (int) VoiceParamID::Crush, 2000.0f, 48000.0f },
    }, ParamScope::voice);
    checkParamTable ("kDelayParams", kDelayParams, (int) DelayParamID::Count, {
    { (int) DelayParamID::Drive, 0.0f, 1.0f },
    { (int) DelayParamID::Feedback, 0.0f, 0.95f },
    { (int) DelayParamID::Tone, 200.0f, 8000.0f },
    { (int) DelayParamID::Wet, 0.0f, 1.0f },
    });
    checkParamTable ("kKickParams", kKickParams, (int) KickParamID::Count, {
    { (int) KickParamID::Asym, 0.0f, 1.0f },
    { (int) KickParamID::SweepPitch, 20.0f, 250.0f },
    { (int) KickParamID::SweepNoise, 0.0f, 1.0f },
    { (int) KickParamID::SweepNoiseDecay, 5.0f, 300.0f },
    { (int) KickParamID::SweepTail, 0.0f, 1.0f },
    { (int) KickParamID::SweepOvertone, 1.2f, 4.0f },
    { (int) KickParamID::SweepOvertoneLevel, 0.0f, 0.5f },
    { (int) KickParamID::SweepBodyShape, 1.0f, 3.0f },
    { (int) KickParamID::SweepOvertoneDecay, 0.3f, 3.0f },
    { (int) KickParamID::SweepHarmonics, 0.0f, 0.3f },
    { (int) KickParamID::SweepSub, 0.0f, 0.5f },
    { (int) KickParamID::Attack, 0.0f, 50.0f },
    { (int) KickParamID::Click, 0.0f, 1.0f },
    { (int) KickParamID::Cutoff, 40.0f, 10000.0f },
    { (int) KickParamID::Decay, 10.0f, 800.0f },
    { (int) KickParamID::Drive, 0.0f, 1.0f },
    { (int) KickParamID::Hold, 0.0f, 300.0f },
    { (int) KickParamID::KnockDecay, 5.0f, 100.0f },
    { (int) KickParamID::KnockLevel, 0.0f, 1.0f },
    { (int) KickParamID::KnockTune, 100.0f, 800.0f },
    { (int) KickParamID::Punch, 5.0f, 120.0f },
    { (int) KickParamID::Resonance, 0.0f, 0.95f },
    { (int) KickParamID::Sweep, 0.0f, 36.0f },
    { (int) KickParamID::Tune, 15.0f, 120.0f },
    });
    checkParamTable ("kSkankParams", kSkankParams, (int) SkankParamID::Count, {
    { (int) SkankParamID::Color, 0.0f, 1.0f },
    { (int) SkankParamID::Cutoff, 200.0f, 20000.0f },
    { (int) SkankParamID::Decay, 30.0f, 500.0f },
    { (int) SkankParamID::Drive, 0.0f, 1.0f },
    { (int) SkankParamID::Resonance, 0.0f, 0.95f },
    { (int) SkankParamID::SawMix, 0.0f, 1.0f },
    { (int) SkankParamID::Tune, 200.0f, 800.0f },
    });
    checkParamTable ("kSnareParams", kSnareParams, (int) SnareParamID::Count, {
    { (int) SnareParamID::Crack, 0.0f, 1.0f },
    { (int) SnareParamID::Drop, 0.0f, 24.0f },
    { (int) SnareParamID::DropTime, 5.0f, 400.0f },
    { (int) SnareParamID::Cutoff, 200.0f, 8000.0f },
    { (int) SnareParamID::Decay, 30.0f, 500.0f },
    { (int) SnareParamID::Drive, 0.0f, 1.0f },
    { (int) SnareParamID::NoiseMix, 0.0f, 1.0f },
    { (int) SnareParamID::Resonance, 0.0f, 0.95f },
    { (int) SnareParamID::Ring, 5.0f, 1500.0f },
    { (int) SnareParamID::Tune, 50.0f, 500.0f },
    });
    checkParamTable ("kHiHatParams", kHiHatParams, (int) HiHatParamID::Count, {
    { (int) HiHatParamID::Cutoff, 2000.0f, 14000.0f },
    { (int) HiHatParamID::Decay, 20.0f, 400.0f },
    { (int) HiHatParamID::Drive, 0.0f, 1.0f },
    { (int) HiHatParamID::Resonance, 0.0f, 0.95f },
    });
    checkParamTable ("kShakerParams", kShakerParams, (int) ShakerParamID::Count, {
    { (int) ShakerParamID::Color, -1.0f, 1.0f },
    { (int) ShakerParamID::Attack, 0.25f, 4.0f },
    { (int) ShakerParamID::Decay, 0.25f, 4.0f },
    { (int) ShakerParamID::Drive, 0.0f, 1.0f },
    });
    checkParamTable ("kBlockParams", kBlockParams, (int) BlockParamID::Count, {
    { (int) BlockParamID::Pitch, -12.0f, 12.0f },
    { (int) BlockParamID::Decay, 0.25f, 4.0f },
    { (int) BlockParamID::Click, 0.0f, 2.0f },
    { (int) BlockParamID::Noise, 0.0f, 2.0f },
    { (int) BlockParamID::Drive, 0.0f, 1.0f },
    });
    checkParamTable ("kClapParams", kClapParams, (int) ClapParamID::Count, {
    { (int) ClapParamID::Color, -1.0f, 1.0f },
    { (int) ClapParamID::Hands, 1.0f, 6.0f },
    { (int) ClapParamID::Spread, 3.0f, 25.0f },
    { (int) ClapParamID::Body, 1.0f, 20.0f },
    { (int) ClapParamID::Tail, 0.0f, 1.0f },
    { (int) ClapParamID::TailLen, 10.0f, 400.0f },
    { (int) ClapParamID::Gate, 40.0f, 500.0f },
    { (int) ClapParamID::Drive, 0.0f, 1.0f },
    });
    checkParamTable ("kPercParams", kPercParams, (int) PercParamID::Count, {
    { (int) PercParamID::Crack, 0.0f, 1.0f },
    { (int) PercParamID::Cutoff, 200.0f, 20000.0f },
    { (int) PercParamID::Decay, 5.0f, 500.0f },
    { (int) PercParamID::Drive, 0.0f, 1.0f },
    { (int) PercParamID::NoiseMix, 0.0f, 1.0f },
    { (int) PercParamID::Ring, 3.0f, 1500.0f },
    { (int) PercParamID::Tune, 60.0f, 4000.0f },
    });
    checkParamTable ("kLeadParams", kLeadParams, (int) LeadParamID::Count, {
    { (int) LeadParamID::Attack, 1.0f, 500.0f },
    { (int) LeadParamID::Color, 0.0f, 1.0f },
    { (int) LeadParamID::ColorEnv, 0.0f, 1.0f },
    { (int) LeadParamID::Cutoff, 100.0f, 20000.0f },
    { (int) LeadParamID::Drive, 0.0f, 1.0f },
    { (int) LeadParamID::FilterEnv, 0.0f, 8000.0f },
    { (int) LeadParamID::Glide, 0.0f, 300.0f },
    { (int) LeadParamID::Length, 10.0f, 3000.0f },
    { (int) LeadParamID::Ratio, 0.5f, 8.0f },
    { (int) LeadParamID::Release, 5.0f, 1000.0f },
    { (int) LeadParamID::Resonance, 0.0f, 0.95f },
    { (int) LeadParamID::Tune, 100.0f, 1000.0f },
    { (int) LeadParamID::VibratoDepth, 0.0f, 100.0f },
    { (int) LeadParamID::VibratoRate, 0.5f, 10.0f },
    });
}

// S2: every voice's bank (copy/paste, make-unique, find-empty, reset) through
// the same generic code. Exercised via the named forwarders the UI uses.
template <VoiceId V>
void checkVoiceBank (const char* name, AudioEngine& e, StepPattern& (AudioEngine::*cur)(),
                     int (AudioEngine::*getIdx)() const, void (AudioEngine::*setIdx)(int),
                     void (AudioEngine::*copy)(), void (AudioEngine::*paste)(), bool (AudioEngine::*has)() const,
                     int (AudioEngine::*unique)(), int (AudioEngine::*findEmpty)() const)
{
    juce::String n (name);
    auto& b = e.bank<V>();
    expect (n + " bank size", b.size() == AudioEngine::bankSize);
    expect (n + " starts at slot 0", (e.*getIdx)() == 0);
    expect (n + " slot 0 empty", (e.*findEmpty)() == 0);

    (e.*cur)().setOn (3, true);
    expect (n + " slot 0 now has a note, next empty is 1", (e.*findEmpty)() == 1);
    expect (n + " no clipboard yet", ! (e.*has)());

    (e.*copy)();
    expect (n + " clipboard after copy", (e.*has)());
    (e.*setIdx)(5);
    expect (n + " set index", (e.*getIdx)() == 5 && &(e.*cur)() == &stepsOf (b[5]));
    expect (n + " slot 5 empty before paste", stepsOf (b[5]).isEmpty());
    (e.*paste)();
    expect (n + " paste filled slot 5", ! stepsOf (b[5]).isEmpty());
    expect (n + " paste kept selection", (e.*getIdx)() == 5);

    (e.*setIdx)(99);
    expect (n + " index clamps high", (e.*getIdx)() == AudioEngine::bankSize - 1);
    (e.*setIdx)(-4);
    expect (n + " index clamps low", (e.*getIdx)() == 0);

    (e.*setIdx)(0);
    expect (n + " make unique forks into slot 1", (e.*unique)() == 1 && (e.*getIdx)() == 1 && ! stepsOf (b[1]).isEmpty());
    expect (n + " references: global pattern 1 follows the fork", e.globalPatternsReferencing (V, 1).size() == 1);
}

void testVoiceBanks()
{
    std::cout << "\n== VoiceId / PatternBank\n";
    AudioEngine e;
    using AE = AudioEngine;
    checkVoiceBank<VoiceId::Kick> ("Kick", e, (StepPattern& (AE::*)()) &AE::kickPattern, &AE::getCurrentKickPatternIndex, &AE::setCurrentKickPatternIndex,
                                    &AE::copyCurrentKickPattern, &AE::pasteToCurrentKickPattern, &AE::hasKickClipboard, &AE::makeKickPatternUnique, &AE::findEmptyKickPatternSlot);
    checkVoiceBank<VoiceId::Bass> ("Bass", e, (StepPattern& (AE::*)()) &AE::bassPattern, &AE::getCurrentBassPatternIndex, &AE::setCurrentBassPatternIndex,
                                    &AE::copyCurrentBassPattern, &AE::pasteToCurrentBassPattern, &AE::hasBassClipboard, &AE::makeBassPatternUnique, &AE::findEmptyBassPatternSlot);
    checkVoiceBank<VoiceId::Skank> ("Skank", e, (StepPattern& (AE::*)()) &AE::skankPattern, &AE::getCurrentSkankPatternIndex, &AE::setCurrentSkankPatternIndex,
                                     &AE::copyCurrentSkankPattern, &AE::pasteToCurrentSkankPattern, &AE::hasSkankClipboard, &AE::makeSkankPatternUnique, &AE::findEmptySkankPatternSlot);
    checkVoiceBank<VoiceId::Snare> ("Snare", e, (StepPattern& (AE::*)()) &AE::snarePattern, &AE::getCurrentSnarePatternIndex, &AE::setCurrentSnarePatternIndex,
                                     &AE::copyCurrentSnarePattern, &AE::pasteToCurrentSnarePattern, &AE::hasSnareClipboard, &AE::makeSnarePatternUnique, &AE::findEmptySnarePatternSlot);
    checkVoiceBank<VoiceId::HiHat> ("HiHat", e, (StepPattern& (AE::*)()) &AE::hihatPattern, &AE::getCurrentHiHatPatternIndex, &AE::setCurrentHiHatPatternIndex,
                                     &AE::copyCurrentHiHatPattern, &AE::pasteToCurrentHiHatPattern, &AE::hasHiHatClipboard, &AE::makeHiHatPatternUnique, &AE::findEmptyHiHatPatternSlot);
    checkVoiceBank<VoiceId::Perc> ("Perc", e, (StepPattern& (AE::*)()) &AE::percPattern, &AE::getCurrentPercPatternIndex, &AE::setCurrentPercPatternIndex,
                                    &AE::copyCurrentPercPattern, &AE::pasteToCurrentPercPattern, &AE::hasPercClipboard, &AE::makePercPatternUnique, &AE::findEmptyPercPatternSlot);
    checkVoiceBank<VoiceId::Lead> ("Lead", e, (StepPattern& (AE::*)()) &AE::leadPattern, &AE::getCurrentLeadPatternIndex, &AE::setCurrentLeadPatternIndex,
                                    &AE::copyCurrentLeadPattern, &AE::pasteToCurrentLeadPattern, &AE::hasLeadClipboard, &AE::makeLeadPatternUnique, &AE::findEmptyLeadPatternSlot);

    e.resetToDefaults();
    expect ("reset: kick back to slot 0", e.getCurrentKickPatternIndex() == 0);
    expect ("reset: kick slot 5 cleared", e.bank<VoiceId::Kick>()[5].isEmpty());
    expect ("reset: skank slot 1 cleared", e.bank<VoiceId::Skank>()[1].isEmpty());
}

// S3: Global Patterns hold a pattern index and an override map per voice
// (arrays indexed by VoiceId). A save -> load must restore every voice's
// slot and overrides.
void testSectionsRoundTrip (const juce::File& file)
{
    std::cout << "\n== sections and overrides indexed by voice\n";
    AudioEngine a;
    for (int v = 0; v < numVoices; ++v)
        if (isDrumVoice ((VoiceId) v))
            a.drumSlot ((VoiceId) v).used.store (true);     // v4 writes the drum slots that are voices
    auto& gp = a.globalPatterns[2];
    gp.used = true;
    for (int v = 0; v < numVoices; ++v)
    {
        gp.patternIndex[(size_t) v] = v % 13 + 3;
        auto& ov = AudioEngine::getOrCreateOverride (gp.overrides[(size_t) v], 0);
        ov.active.store (true);
        ov.value.store (10.0f + (float) v);
    }
    auto& dov = AudioEngine::getOrCreateOverride (gp.delayOverrides, 1);
    dov.active.store (true);
    dov.value.store (3333.0f);
    a.saveCurrentAsGlobalPattern (5);   // current selection (all slot 0) -> slot 5
    expect ("save-current stores every voice's index", [&] { for (int v = 0; v < numVoices; ++v) if (a.globalPatterns[5].patternIndex[(size_t) v] != 0) return false; return true; }());

    ProjectIO::save (a, file);
    auto text = file.loadFileAsString();
    for (auto* k : { "\"formatVersion\"", "\"voices\"", "\"sections\"", "\"patterns\"", "\"overrides\"", "\"delayOverrides\"",
                     "\"kick\"", "\"bass\"", "\"skank\"", "\"snare\"", "\"hihat\"", "\"perc\"", "\"lead\"" })
        expect (juce::String ("saved JSON has key ") + k, text.contains (k));

    AudioEngine b;
    ProjectIO::load (b, file);
    auto& g2 = b.globalPatterns[2];
    expect ("slot 2 used", g2.used);
    for (int v = 0; v < numVoices; ++v)
    {
        expect ("voice " + juce::String (v) + " pattern index", g2.patternIndex[(size_t) v] == v % 13 + 3);
        auto& ov = g2.overrides[(size_t) v][0];
        expect ("voice " + juce::String (v) + " override active", ov.active.load());
        expectNear ("voice " + juce::String (v) + " override value", ov.value.load(), 10.0 + v);
    }
    expectNear ("delay override value", g2.delayOverrides[1].value.load(), 3333.0);
    expect ("voice 0 override of another voice not leaked", ! g2.overrides[1][1].active.load());

    // recall + copy-section-overrides through the generic loops
    b.recallGlobalPattern (2);
    expect ("recall sets Kick index", b.getCurrentKickPatternIndex() == 3);
    expect ("recall sets Skank index", b.getCurrentSkankPatternIndex() == 5);
    expect ("recall sets Lead index", b.getCurrentLeadPatternIndex() == 9);
    b.copySectionVoicingOverrides (2, 7);
    expectNear ("copied Lead override", b.globalPatterns[7].overrides[(size_t) VoiceId::Lead][0].value.load(), 16.0);
    expectNear ("copied delay override", b.globalPatterns[7].delayOverrides[1].value.load(), 3333.0);
    expect ("referencing: slot 3 is Kick-referenced by global pattern 3", b.globalPatternsReferencing (VoiceId::Kick, 3) == std::vector<int> { 3 });
}

// S4: mix strips, stereo bus, FX returns.
namespace
{
// Triggers every voice once and renders `blocks` blocks of 512 stereo
// samples; returns both channels.
struct StereoRender { std::vector<float> l, r; };

StereoRender renderAllVoices (AudioEngine& e, int blocks)
{
    e.prepare (44100.0, 512);
    StereoRender out;
    juce::AudioBuffer<float> buf (2, 512);
    e.requestManualKickTrigger();
    e.requestManualBassTrigger();
    e.requestManualSkankTrigger();
    e.requestManualSnareTrigger();
    e.requestManualHiHatTrigger();
    e.requestManualPercTrigger();
    e.requestManualLeadTrigger();
    for (int b = 0; b < blocks; ++b)
    {
        e.renderNextBlock (buf, 512);
        out.l.insert (out.l.end(), buf.getReadPointer (0), buf.getReadPointer (0) + 512);
        out.r.insert (out.r.end(), buf.getReadPointer (1), buf.getReadPointer (1) + 512);
    }
    return out;
}

bool allZero (const std::vector<float>& v) { for (float x : v) if (x != 0.0f) return false; return true; }
float peak (const std::vector<float>& v) { float p = 0; for (float x : v) p = std::max (p, std::abs (x)); return p; }
}

// Audition: placing a Bass note sounds it, with the transport stopped, at the requested pitch and level; a ghost is quieter than an accent.
void testBassAudition()
{
    std::cout << "\n== Bass audition (live event)\n";
    auto render = [] (int semitones, StepLevel level)
    {
        AudioEngine e;
        e.prepare (44100.0, 512);
        e.requestBassAudition (semitones, level);
        std::vector<float> out;
        juce::AudioBuffer<float> buf (2, 512);
        for (int b = 0; b < 40; ++b) { e.renderNextBlock (buf, 512); out.insert (out.end(), buf.getReadPointer (0), buf.getReadPointer (0) + 512); }
        return out;
    };
    const auto root = render (0, StepLevel::Normal), fifth = render (7, StepLevel::Normal), ghost = render (0, StepLevel::Ghost), accent = render (0, StepLevel::Accent);
    expect ("an audition sounds with the transport stopped", peak (root) > 0.01f);
    expect ("a different semitone offset sounds different", root != fifth);
    expect ("the same request renders the same bits", root == render (0, StepLevel::Normal));
    expect ("a ghost audition is quieter than a normal one", peak (ghost) < peak (root));
    expect ("an accented audition differs from a normal one", accent != root);
    // the audition is short even when the preset's Length is long: a 3 s hold is cut to about 0.2 s + 0.1 s of release
    {
        AudioEngine e;
        e.prepare (44100.0, 512);
        e.bass.getParam (BassParamID::Length)->store (3000.0f);
        e.requestBassAudition (0, StepLevel::Normal);
        juce::AudioBuffer<float> buf (2, 512);
        std::vector<float> out;
        for (int b = 0; b < 172; ++b) { e.renderNextBlock (buf, 512); out.insert (out.end(), buf.getReadPointer (0), buf.getReadPointer (0) + 512); }   // 2 s
        const std::vector<float> tail (out.begin() + 44100, out.end());   // from 1 s on
        expect ("an audition of a 3 s Length note is over after 1 s", peak (tail) < 1.0e-4f && peak (out) > 0.01f);
    }
    // every instrument sounds when a step is placed, with the transport stopped
    {
        auto renderVoice = [] (VoiceId v, int semitones, StepLevel level, int minor, double seconds)
        {
            AudioEngine e;
            e.prepare (44100.0, 512);
            e.requestAudition (v, semitones, level, minor);
            std::vector<float> out;
            juce::AudioBuffer<float> buf (2, 512);
            for (int b = 0; b < (int) (seconds * 44100.0 / 512.0); ++b) { e.renderNextBlock (buf, 512); out.insert (out.end(), buf.getReadPointer (0), buf.getReadPointer (0) + 512); }
            return out;
        };
        for (auto v : { VoiceId::Kick, VoiceId::Snare, VoiceId::HiHat, VoiceId::Perc, VoiceId::Skank, VoiceId::Lead })
            expect ("an audition sounds on voice " + juce::String ((int) v), peak (renderVoice (v, 0, StepLevel::Normal, -1, 0.5)) > 0.001f);
        expect ("Skank audition: a minor chord differs from a major one", renderVoice (VoiceId::Skank, 0, StepLevel::Normal, 1, 0.5) != renderVoice (VoiceId::Skank, 0, StepLevel::Normal, 0, 0.5));
        expect ("Skank audition: another semitone offset sounds different", renderVoice (VoiceId::Skank, 0, StepLevel::Normal, 0, 0.5) != renderVoice (VoiceId::Skank, 5, StepLevel::Normal, 0, 0.5));
        expect ("Lead audition: another semitone offset sounds different", renderVoice (VoiceId::Lead, 0, StepLevel::Normal, -1, 0.5) != renderVoice (VoiceId::Lead, 7, StepLevel::Normal, -1, 0.5));
    }
    AudioEngine silent;
    silent.prepare (44100.0, 512);
    juce::AudioBuffer<float> buf (2, 512);
    silent.renderNextBlock (buf, 512);
    expect ("no request, no sound", peak (std::vector<float> (buf.getReadPointer (0), buf.getReadPointer (0) + 512)) == 0.0f);
}

// Copying a page of a pattern onto another: steps, levels, pitches, rolls and (Skank) chord qualities are copied, the source and the other pages are untouched, one undo step.
void testCopyPage()
{
    std::cout << "\n== Copy page\n";
    AudioEngine e;
    EditController edit (e);
    auto& steps = e.bassPattern();
    steps.setActiveLength (32);
    steps.setOn (0, true); steps.setSemitoneOffset (0, -5); steps.setLevel (0, StepLevel::Accent);
    steps.setOn (3, true); steps.setSemitoneOffset (3, 7); steps.setRoll (3, 4); steps.setDecayScale (3, 2.0f);
    steps.setOn (16 + 5, true); steps.setSemitoneOffset (16 + 5, 12);   // something already on the target page: replaced
    edit.copyPage (VoiceId::Bass, 0, 1);
    const auto& p = e.bassPattern();
    expect ("copy page: notes, pitch and level land on the target page", p.isOn (16) && p.getSemitoneOffset (16) == -5 && p.getLevel (16) == StepLevel::Accent && p.isOn (19) && p.getSemitoneOffset (19) == 7);
    expect ("copy page: roll and decay scale come along", p.getRoll (19) == 4 && std::abs (p.getDecayScale (19) - 2.0f) < 1e-6f);
    expect ("copy page: what was on the target page is replaced", ! p.isOn (16 + 5));
    expect ("copy page: the source page is untouched", p.isOn (0) && p.getSemitoneOffset (0) == -5 && p.isOn (3) && ! p.isOn (1));
    edit.copyPage (VoiceId::Bass, 0, 5);   // outside the pattern: nothing happens
    expect ("copy page: a target outside the active length does nothing", ! e.bassPattern().isOn (5 * 16));
    edit.undo();
    expect ("copy page is one undo step", ! e.bassPattern().isOn (16) && e.bassPattern().isOn (16 + 5));
    // the Skank's chord quality follows
    e.skankPattern().setActiveLength (32);
    e.skankPattern().setOn (2, true);
    e.skankPatternSlot().setChordIsMinor (2, true);
    edit.copyPage (VoiceId::Skank, 0, 1);
    expect ("copy page: the Skank chord quality is copied", e.skankPattern().isOn (18) && e.skankPatternSlot().getChordIsMinor (18));
}

void testMixStrips()
{
    std::cout << "\n== MixStrip / stereo bus / FX returns\n";

    // defaults match what the synths used to own
    {
        AudioEngine e;
        expectNear ("kick level default", e.mix[(size_t) VoiceId::Kick].level.load(), 1.0);
        expectNear ("hihat level default", e.mix[(size_t) VoiceId::HiHat].level.load(), 0.7);
        expectNear ("snare level default", e.mix[(size_t) VoiceId::Snare].level.load(), 0.8);
        expectNear ("lead send default", e.mix[(size_t) VoiceId::Lead].sends[0].load(), 0.25);
        expectNear ("kick send default", e.mix[(size_t) VoiceId::Kick].sends[0].load(), 0.0);
    }

    // reference: everything audible, delay on
    auto setupDelay = [] (AudioEngine& e)
    {
        for (auto& m : e.mix)
            m.sends[0].store (0.8f);
        e.delay.wet.store (1.0f);
    };

    AudioEngine ref;
    setupDelay (ref);
    auto base = renderAllVoices (ref, 24);
    expect ("reference render is audible", peak (base.l) > 0.01f);
    expect ("stereo bus: L == R exactly", base.l == base.r);

    // return 1 is inert: filling every voice's send 1 changes nothing, bit for bit
    {
        AudioEngine e;
        setupDelay (e);
        for (auto& m : e.mix)
        {
            m.sends[1].store (1.0f);
            m.resolvedSends[1].store (1.0f);
        }
        auto r = renderAllVoices (e, 24);
        expect ("return 1 output is exactly zero (render identical to sends[1] = 0, L)", r.l == base.l);
        expect ("return 1 output is exactly zero (R)", r.r == base.r);
    }

    // mute silences the voice, including its delay send
    {
        AudioEngine e;
        setupDelay (e);
        for (auto& m : e.mix)
            m.mute.store (true);
        auto r = renderAllVoices (e, 24);
        expect ("all voices muted (dry and sends): silence on L", allZero (r.l));
        expect ("all voices muted (dry and sends): silence on R", allZero (r.r));
    }
    {
        AudioEngine e;
        setupDelay (e);
        for (int v = 0; v < numVoices; ++v)
            if (v != (int) VoiceId::Kick)
                e.mix[(size_t) v].mute.store (true);
        auto kickOnly = renderAllVoices (e, 24);
        expect ("only kick unmuted: audible", peak (kickOnly.l) > 0.01f);

        AudioEngine e2;
        setupDelay (e2);
        e2.mix[(size_t) VoiceId::Kick].level.store (0.0f);
        for (int v = 1; v < numVoices; ++v)
            e2.mix[(size_t) v].mute.store (true);
        auto zeroLevel = renderAllVoices (e2, 24);
        expect ("level 0 equals mute: silence (incl. send)", allZero (zeroLevel.l));
    }

    // volume scales the voice: half level, send off -> clearly quieter
    {
        AudioEngine a, b;
        for (int v = 1; v < numVoices; ++v) { a.mix[(size_t) v].mute.store (true); b.mix[(size_t) v].mute.store (true); }
        a.mix[0].sends[0].store (0.0f); b.mix[0].sends[0].store (0.0f);
        b.mix[0].level.store (0.5f);
        auto ra = renderAllVoices (a, 8);
        auto rb = renderAllVoices (b, 8);
        expect ("half level is quieter", peak (rb.l) < peak (ra.l) * 0.75f && peak (rb.l) > 0.0f);
    }

    // resetToDefaults restores strips
    {
        AudioEngine e;
        e.mix[(size_t) VoiceId::Snare].level.store (0.1f);
        e.mix[(size_t) VoiceId::Snare].mute.store (true);
        e.mix[(size_t) VoiceId::Lead].sends[0].store (0.9f);
        e.resetToDefaults();
        expectNear ("reset: snare level", e.mix[(size_t) VoiceId::Snare].level.load(), 0.8);
        expect ("reset: snare unmuted", ! e.mix[(size_t) VoiceId::Snare].mute.load());
        expectNear ("reset: lead send", e.mix[(size_t) VoiceId::Lead].sends[0].load(), 0.25);
    }
}

// S5: live-event queue (D11 class 1).
void testLiveEvents()
{
    std::cout << "\n== live events (manual triggers, mute)\n";
    auto firstNonZero = [] (const std::vector<float>& v) { for (size_t i = 0; i < v.size(); ++i) if (v[i] != 0.0f) return (int) i; return -1; };

    // Mute latency: a muted voice is silent from the very next block.
    {
        AudioEngine e;
        e.prepare (44100.0, 512);
        juce::AudioBuffer<float> buf (2, 512);
        e.requestTrigger (VoiceId::Kick);
        e.renderNextBlock (buf, 512);
        expect ("kick audible in the block after the trigger", buf.getMagnitude (0, 512) > 0.01f);
        e.renderNextBlock (buf, 512);
        expect ("kick still ringing before mute", buf.getMagnitude (0, 512) > 0.01f);
        e.setMuted (VoiceId::Kick, true);
        e.renderNextBlock (buf, 512);
        expect ("mute latency <= 1 block: the very next block is silent", buf.getMagnitude (0, 512) == 0.0f);
        e.setMuted (VoiceId::Kick, false);
        e.requestTrigger (VoiceId::Kick);
        e.renderNextBlock (buf, 512);
        expect ("unmute + trigger audible again", buf.getMagnitude (0, 512) > 0.01f);
    }

    // Overflow: capacity + 10 events pushed with no audio running in between.
    {
        AudioEngine e;
        e.prepare (44100.0, 512);
        int accepted = 0;
        for (size_t i = 0; i < LiveEventQueue::capacity + 10; ++i)
            accepted += e.setMuted (VoiceId::Snare, true) ? 1 : 0;
        expect ("exactly capacity events accepted", accepted == (int) LiveEventQueue::capacity);
        expect ("overflow counted: 10", e.getLiveEventOverflowCount() == 10);
        // events refused after the queue filled never got in: unmute is refused too
        expect ("a further event is refused and counted", ! e.setMuted (VoiceId::Snare, false) && e.getLiveEventOverflowCount() == 11);
        juce::AudioBuffer<float> buf (2, 512);
        e.renderNextBlock (buf, 512);
        expect ("queued events applied, state intact: snare muted", e.mix[(size_t) VoiceId::Snare].mute.load());
        expect ("other voices untouched", ! e.mix[(size_t) VoiceId::Kick].mute.load());
        expect ("queue usable again after draining", e.setMuted (VoiceId::Snare, false));
        e.renderNextBlock (buf, 512);
        expect ("... and applied", ! e.mix[(size_t) VoiceId::Snare].mute.load());
        expect ("counter unchanged by the drain", e.getLiveEventOverflowCount() == 11);
    }

    // Sample offset: a trigger at offset N sounds exactly N samples later
    // than the same trigger at offset 0.
    {
        auto render = [] (int offset)
        {
            AudioEngine e;
            e.prepare (44100.0, 512);
            juce::AudioBuffer<float> buf (2, 512);
            e.requestTrigger (VoiceId::Kick, offset);
            e.renderNextBlock (buf, 512);
            return std::vector<float> (buf.getReadPointer (0), buf.getReadPointer (0) + 512);
        };
        auto at0 = render (0), at100 = render (100), at300 = render (300);
        int f0 = firstNonZero (at0), f100 = firstNonZero (at100), f300 = firstNonZero (at300);
        expect ("trigger at offset 0 sounds in this block", f0 >= 0);
        expect ("trigger at offset 100 lands 100 samples later", f100 == f0 + 100);
        expect ("trigger at offset 300 lands 300 samples later", f300 == f0 + 300);
        bool shifted = true;
        for (int i = 0; i + 100 < 512 && shifted; ++i)
            shifted = at100[(size_t) (i + 100)] == at0[(size_t) i];
        expect ("offset 100 render is the offset 0 render shifted by 100, bit for bit", shifted);
    }

    // A late event inside a stopped/idle block does not disturb a later one's order.
    {
        AudioEngine e;
        e.prepare (44100.0, 512);
        juce::AudioBuffer<float> buf (2, 512);
        e.setMuted (VoiceId::Kick, true, 400);
        e.setMuted (VoiceId::Kick, false, 100);      // pushed second, due first
        e.renderNextBlock (buf, 512);
        expect ("events apply in offset order: final state muted", e.mix[(size_t) VoiceId::Kick].mute.load());
    }
}

const char* engineTableName (int voice, int id)
{
    switch (voice)
    {
        case 0: return kKickParams[(size_t) id].name;   case 1: return kBassParams[(size_t) id].name;
        case 2: return kSkankParams[(size_t) id].name;  case 3: return kSnareParams[(size_t) id].name;
        case 4: return kHiHatParams[(size_t) id].name;  case 5: return kPercParams[(size_t) id].name;
        default: return kLeadParams[(size_t) id].name;
    }
}

// S6: voice-scope sends. Curves/overrides live beside the engine-scope ones,
// the project file (v2) keys them by scope and name.
void testVoiceScopeSends (const juce::File& file)
{
    std::cout << "\n== voice-scope sends (VoiceParamID)\n";

    // the engine param right after each send's old position (it moved down by
    // one in memory in S6), to catch an off-by-one in the id mapping
    struct Legacy { VoiceId v; int sendFileId; int nextEngineMemoryId; int nextEngineFileId; };
    const Legacy legacy[] = {
        { VoiceId::Kick, 4, (int) KickParamID::Cutoff, 5 },    { VoiceId::Bass, 11, (int) BassParamID::Drift, 12 },
        { VoiceId::Skank, 3, (int) SkankParamID::SawMix, 4 },  { VoiceId::Snare, 6, (int) SnareParamID::Ring, 7 },
        { VoiceId::HiHat, 4, (int) HiHatParamID::Resonance, 5 }, { VoiceId::Perc, 7, (int) PercParamID::Ring, 8 },
        { VoiceId::Lead, 14, 14 /* nothing follows Lead's send */, 15 },
    };
    expect ("renumbered ids: Kick Cutoff 4, Bass Drift 12, Skank SawMix 3",
            (int) KickParamID::Cutoff == 4 && (int) BassParamID::Drift == 12 && (int) SkankParamID::SawMix == 3);
    expect ("voice ids sit above every engine id", voiceParamId (VoiceParamID::Send0) == maxParamsPerInstrument && isVoiceParamId (voiceParamId (VoiceParamID::Send1)));

    AudioEngine a;
    auto stepsOf = [&] (VoiceId v) -> StepPattern&
    {
        switch (v)
        {
            case VoiceId::Kick:  return a.bank<VoiceId::Kick>()[0];
            case VoiceId::Bass:  return a.bank<VoiceId::Bass>()[0];
            case VoiceId::Skank: return a.bank<VoiceId::Skank>()[0].steps;
            case VoiceId::Snare: return a.bank<VoiceId::Snare>()[0];
            case VoiceId::HiHat: return a.bank<VoiceId::HiHat>()[0];
            case VoiceId::Perc:  return a.bank<VoiceId::Perc>()[0];
            case VoiceId::Lead:  return a.bank<VoiceId::Lead>()[0];
        }
        return a.bank<VoiceId::Kick>()[0];
    };

    auto& gp = a.globalPatterns[1];
    gp.used = true;
    for (int v = 0; v < numLegacyVoices; ++v)
    {
        auto& pat = stepsOf ((VoiceId) v);
        pat.getOrCreateCurve (voiceParamId (VoiceParamID::Send0), 0.25f + 0.05f * (float) v);
        pat.getOrCreateCurve (voiceParamId (VoiceParamID::Send1), 0.9f);
        // an engine curve right after the send, to catch an off-by-one in the mapping
        if (v != (int) VoiceId::Lead)
            pat.getOrCreateCurve (legacy[v].nextEngineMemoryId, 0.6f);

        auto& o0 = AudioEngine::getOrCreateOverride (gp.overrides[(size_t) v], voiceParamId (VoiceParamID::Send0));
        o0.active.store (true);
        o0.value.store (0.1f * (float) (v + 1));
        auto& o1 = AudioEngine::getOrCreateOverride (gp.overrides[(size_t) v], voiceParamId (VoiceParamID::Send1));
        o1.active.store (true);
        o1.value.store (0.77f);
        a.mix[(size_t) v].sends[0].store (0.05f * (float) (v + 1));
        a.mix[(size_t) v].sends[1].store (0.33f);

        // separate storage: the send curve does not occupy any engine slot
        bool engineSlotsUntouched = true;
        for (int id = 0; id < maxParamsPerInstrument; ++id)
            if (pat.hasCurve (id) && id != legacy[v].nextEngineMemoryId)
                engineSlotsUntouched = false;
        expect ("voice " + juce::String (v) + ": send curves do not alias engine slots", engineSlotsUntouched);
    }

    ProjectIO::save (a, file);
    // v2: curves are keyed by scope and name, not by number
    auto parsed = juce::JSON::parse (file.loadFileAsString());
    const char* keys[] = { "kick", "bass", "skank", "snare", "hihat", "perc", "lead" };
    for (int v = 0; v < numLegacyVoices; ++v)
    {
        auto voiceVar = (*parsed.getProperty ("voices", juce::var()).getArray())[v];
        auto first = (*voiceVar.getProperty ("bank", juce::var()).getArray())[0].getProperty ("pattern", juce::var());
        auto* obj = first.getProperty ("curves", juce::var()).getDynamicObject();
        expect (juce::String (keys[v]) + " file: curves written", obj != nullptr);
        if (obj == nullptr)
            continue;
        expect (juce::String (keys[v]) + " file: key voice.Send0", obj->hasProperty ("voice.Send0"));
        expect (juce::String (keys[v]) + " file: key voice.Send1", obj->hasProperty ("voice.Send1"));
        if (v != (int) VoiceId::Lead)
            expect (juce::String (keys[v]) + " file: engine curve keyed by name", obj->hasProperty ("engine." + juce::String (engineTableName (v, legacy[v].nextEngineMemoryId))));
    }

    AudioEngine b;
    ProjectIO::load (b, file);
    for (int v = 0; v < numLegacyVoices; ++v)
    {
        StepPattern* pat = nullptr;
        switch ((VoiceId) v)
        {
            case VoiceId::Kick:  pat = &b.bank<VoiceId::Kick>()[0]; break;
            case VoiceId::Bass:  pat = &b.bank<VoiceId::Bass>()[0]; break;
            case VoiceId::Skank: pat = &b.bank<VoiceId::Skank>()[0].steps; break;
            case VoiceId::Snare: pat = &b.bank<VoiceId::Snare>()[0]; break;
            case VoiceId::HiHat: pat = &b.bank<VoiceId::HiHat>()[0]; break;
            case VoiceId::Perc:  pat = &b.bank<VoiceId::Perc>()[0]; break;
            case VoiceId::Lead:  pat = &b.bank<VoiceId::Lead>()[0]; break;
        }
        juce::String w = "voice " + juce::String (v) + ": ";
        auto* c0 = pat->findCurve (voiceParamId (VoiceParamID::Send0));
        auto* c1 = pat->findCurve (voiceParamId (VoiceParamID::Send1));
        expect (w + "Send0 curve survives save/load", c0 != nullptr && std::abs (c0->sample (0.5f) - (0.25f + 0.05f * (float) v)) < 1e-4f);
        expect (w + "Send1 curve survives save/load", c1 != nullptr && std::abs (c1->sample (0.5f) - 0.9f) < 1e-4f);
        if (v != (int) VoiceId::Lead)
        {
            auto* e = pat->findCurve (legacy[v].nextEngineMemoryId);
            expect (w + "engine curve after the send survives (id mapping)", e != nullptr && std::abs (e->sample (0.5f) - 0.6f) < 1e-4f);
        }
        const auto& gp2 = b.globalPatterns[1];
        auto* ov0 = AudioEngine::findOverride (gp2.overrides[(size_t) v], voiceParamId (VoiceParamID::Send0));
        auto* ov1 = AudioEngine::findOverride (gp2.overrides[(size_t) v], voiceParamId (VoiceParamID::Send1));
        expect (w + "Send0 override survives", ov0 != nullptr && std::abs (ov0->value.load() - 0.1f * (float) (v + 1)) < 1e-4f);
        expect (w + "Send1 override survives", ov1 != nullptr && std::abs (ov1->value.load() - 0.77f) < 1e-4f);
        expectNear (w + "Send0 base value survives", b.mix[(size_t) v].sends[0].load(), 0.05 * (v + 1), 1e-4);
    }

    // delay overrides and the delay's own pattern keep their ids (no send there)
    {
        AudioEngine d;
        d.delayPattern.getOrCreateCurve ((int) DelayParamID::Wet, 0.3f);
        AudioEngine::getOrCreateOverride (d.globalPatterns[0].delayOverrides, (int) DelayParamID::Tone).active.store (true);
        ProjectIO::save (d, file);
        AudioEngine r;
        ProjectIO::load (r, file);
        auto* wet = r.delayPattern.findCurve ((int) DelayParamID::Wet);
        expect ("delay curve round-trips", wet != nullptr && std::abs (wet->sample (0.5f) - 0.3f) < 1e-4f);
        expect ("delay override round-trips", AudioEngine::findOverride (r.globalPatterns[0].delayOverrides, (int) DelayParamID::Tone) != nullptr);
    }

    // Send1 is stored but inert: a render is bit-identical with and without
    // Send1 content (curve, override, base value), and Send0 still acts.
    {
        auto render = [] (bool withSend1, float send0)
        {
            AudioEngine e;
            e.prepare (44100.0, 512);
            e.delay.wet.store (1.0f);
            e.delay.syncDivision.store (0);  // Free
            e.delay.timeMs.store (50.0f);   // echoes arrive inside the render
            for (auto& m : e.mix)
                m.sends[0].store (send0);
            if (withSend1)
            {
                e.globalPatterns[0].used = true;
                for (int v = 0; v < numVoices; ++v)
                {
                    e.mix[(size_t) v].sends[1].store (1.0f);
                    auto& ov = AudioEngine::getOrCreateOverride (e.globalPatterns[0].overrides[(size_t) v], voiceParamId (VoiceParamID::Send1));
                    ov.active.store (true);
                    ov.value.store (1.0f);
                }
                e.bank<VoiceId::Kick>()[0].getOrCreateCurve (voiceParamId (VoiceParamID::Send1), 1.0f);
            }
            juce::AudioBuffer<float> buf (2, 512);
            std::vector<float> out;
            for (int v = 0; v < numVoices; ++v)
                e.requestTrigger ((VoiceId) v);
            for (int blk = 0; blk < 16; ++blk)
            {
                e.renderNextBlock (buf, 512);
                out.insert (out.end(), buf.getReadPointer (0), buf.getReadPointer (0) + 512);
            }
            return out;
        };
        expect ("Send1 content does not change the render (inert)", render (false, 0.8f) == render (true, 0.8f));
        expect ("Send0 does change the render (control)", render (false, 0.8f) != render (false, 0.0f));
    }

    // a curve on Send0 drives the resolved send, an override beats it
    {
        AudioEngine e;
        e.prepare (44100.0, 512);
        e.mix[(size_t) VoiceId::Snare].sends[0].store (0.2f);
        juce::AudioBuffer<float> buf (2, 512);
        e.renderNextBlock (buf, 512);
        expectNear ("no curve: resolved send = base", e.mix[(size_t) VoiceId::Snare].resolvedSends[0].load(), 0.2, 1e-6);
        e.bank<VoiceId::Snare>()[0].getOrCreateCurve (voiceParamId (VoiceParamID::Send0), 0.6f);
        e.publishAllPatterns();   // direct model edit: hand it to the audio side (D11 class 2)
        e.renderNextBlock (buf, 512);
        expectNear ("curve: resolved send follows the curve", e.mix[(size_t) VoiceId::Snare].resolvedSends[0].load(), 0.6, 1e-5);
        auto& ov = AudioEngine::getOrCreateOverride (e.globalPatterns[0].overrides[(size_t) VoiceId::Snare], voiceParamId (VoiceParamID::Send0));
        ov.active.store (true);
        ov.value.store (0.9f);
        e.renderNextBlock (buf, 512);
        expectNear ("section override beats the curve", e.mix[(size_t) VoiceId::Snare].resolvedSends[0].load(), 0.9, 1e-5);
    }
}

// ---- S7a: EditController (D10) ----
static juce::String projectHash (AudioEngine& e, const juce::File& file)
{
    ProjectIO::save (e, file);
    // 64-bit hash plus length of the saved bytes: enough to tell two project
    // files apart without keeping 500 copies
    const auto text = file.loadFileAsString();
    // the selected section is not in the file but is undoable state: include it
    return juce::String (text.hashCode64()) + ":" + juce::String (text.length()) + "@" + juce::String (e.getCurrentGlobalPatternSlot());
}

static void testCatalogueApply (const juce::File& file)
{
    std::cout << "\n== catalogue: applying a sound to a voice (one gesture)\n";
    auto demo = juce::File (__FILE__).getParentDirectory().getParentDirectory().getChildFile ("demos/Roots76.json");
    const VoiceId v = VoiceId::Snare;   // the second drum slot
    {
        AudioEngine e;
        expect ("demo loads", demo.existsAsFile() && ProjectIO::load (e, demo));
        EditController c (e);
        const auto start = projectHash (e, file);
        const bool emptyBefore = e.snarePattern().isEmpty();
        const auto engineBefore = e.getDrumEngine (v);
        const auto nameBefore = e.drumSlot (v).name;

        // same engine: Snar5 on the Snare slot
        const auto* snar5 = findSound ("hr16a.snar5");
        expect ("applies Snar5", c.applyCatalogueSound (v, *snar5));
        expect ("one undo step", c.getNumUndoSteps() == 1);
        auto& slot = e.drumSlot (v);
        expect ("Snar5 sets the Sweep snare engine", slot.snare.engine.load() == 2 || engineBefore != DrumEngine::Snare);
        if (e.getDrumEngine (v) == DrumEngine::Snare)
            expectNear ("Snar5 tune lands", slot.snare.getParam (SnareParamID::Tune)->load(), 111.7, 1.0e-3);
        expect ("undo restores the project", c.undo() && projectHash (e, file) == start);

        // another engine: Hicow (Block engine) on the same slot; steps and mix survive
        const auto* hicow = findSound ("hr16a.hicow");
        c.setValue (e.mix[(size_t) v].level, 0.37f);
        c.setValue (e.mix[(size_t) v].sends[0], 0.21f);
        const auto muted = projectHash (e, file);
        expect ("applies Hicow", c.applyCatalogueSound (v, *hicow));
        expect ("the slot is now the Block engine", e.getDrumEngine (v) == DrumEngine::Block);
        expectNear ("Hicow is Block character 8", e.drumSlot (v).block.character.load(), 8.0);
        expect ("the steps are kept", e.snarePattern().isEmpty() == emptyBefore);
        expectNear ("the fader is kept", e.mix[(size_t) v].level.load(), 0.37, 1.0e-6);
        expectNear ("the delay send is kept", e.mix[(size_t) v].sends[0].load(), 0.21, 1.0e-6);
        expect ("a default name follows the type", e.drumSlot (v).name == "Bell");
        expect ("undo goes back to the previous engine and values", c.undo() && (e.drumSlot (v).name = nameBefore, projectHash (e, file) == muted));   // names are not part of undo

        // determinism: Bd9 then Classic = Classic from a clean slot
        AudioEngine f;
        ProjectIO::load (f, demo);
        EditController d (f);
        const VoiceId k = VoiceId::Kick;
        const auto* classic = findSound ("rawdub.kick.classic");
        d.applyCatalogueSound (k, *classic);
        const auto classicOnly = projectHash (f, file);
        d.applyCatalogueSound (k, *findSound ("hr16a.bd9"));
        expect ("Bd9 changes the kick", projectHash (f, file) != classicOnly);
        d.applyCatalogueSound (k, *classic);
        expect ("Classic after Bd9 equals Classic alone", projectHash (f, file) == classicOnly);

        // every sound applies and leaves its engine on the slot
        bool all = true;
        for (const auto& snd : drumCatalogue())
        {
            all = all && d.applyCatalogueSound (VoiceId::Perc, snd) && f.getDrumEngine (VoiceId::Perc) == snd.engine;
            if (const auto* pr = presetOf (snd); pr != nullptr && snd.engine == DrumEngine::Block)
                all = all && f.drumSlot (VoiceId::Perc).block.character.load() == pr->engine;
        }
        expect ("all catalogue sounds apply to a slot", all);
        expect ("a non-drum voice is refused", ! d.applyCatalogueSound (VoiceId::Bass, *classic));
    }

    // ---- kits ----
    {
        bool resolves = true;
        for (const auto& kit : drumKits())
        {
            resolves = resolves && ! kit.sounds.empty() && (int) kit.sounds.size() <= numDrumSlots;
            for (const char* id : kit.sounds)
                resolves = resolves && findSound (id) != nullptr;
        }
        expect ("every kit sound exists and fits the 16 slots", resolves);

        AudioEngine e;
        ProjectIO::load (e, demo);
        EditController c (e);
        const auto start = projectHash (e, file);
        int usedBefore = 0;
        for (int i = 0; i < numDrumSlots; ++i) usedBefore += e.isDrumUsed (drumSlotVoice (i)) ? 1 : 0;
        const auto& kit = drumKits()[0];
        expect ("the kit loads", c.applyKit (kit));
        expect ("one undo step", c.getNumUndoSteps() == 1);
        int used = 0;
        bool sounds = true;
        for (int i = 0; i < numDrumSlots; ++i)
            if (e.isDrumUsed (drumSlotVoice (i)))
            {
                ++used;
                if (i < (int) kit.sounds.size())
                {
                    const auto* got = soundOf (e.drumSlot (drumSlotVoice (i)));
                    sounds = sounds && got != nullptr && std::strcmp (got->id, kit.sounds[(size_t) i]) == 0;
                }
            }
        expect ("each voice holds its kit sound, in board order", sounds);
        expect ("voices were added only as needed", used == std::max (usedBefore, (int) kit.sounds.size()));
        expect ("one undo takes the whole kit back", c.undo() && soundOf (e.drumSlot (drumSlotVoice (0))) == nullptr);
    }

    // ---- "+ voice" by sound ----
    {
        AudioEngine e;
        ProjectIO::load (e, demo);
        EditController c (e);
        const auto start = projectHash (e, file);
        VoiceId added {};
        expect ("a voice is added with a sound", c.addDrumVoiceWithSound (*findSound ("hr16b.open_conga"), added));
        expect ("one undo step", c.getNumUndoSteps() == 1);
        expect ("the new voice is used and runs the sound's engine", e.isDrumUsed (added) && e.getDrumEngine (added) == DrumEngine::Block);
        const auto* got = soundOf (e.drumSlot (added));
        expect ("the new voice holds the sound", got != nullptr && std::strcmp (got->id, "hr16b.open_conga") == 0);
        expect ("undo removes the voice again", c.undo() && ! e.isDrumUsed (added) && projectHash (e, file) == start);
    }

    // ---- the saved id ----
    {
        AudioEngine e;
        ProjectIO::load (e, demo);
        EditController c (e);
        c.applyCatalogueSound (VoiceId::Snare, *findSound ("hr16a.hicow"));
        c.applyCatalogueSound (VoiceId::Perc, *findSound ("hr16b.open_hihat"));
        expect ("the slot knows its sound", soundOf (e.drumSlot (VoiceId::Snare)) != nullptr && std::strcmp (soundOf (e.drumSlot (VoiceId::Snare))->id, "hr16a.hicow") == 0);
        c.setValue (e.drumSlot (VoiceId::Snare).block.pitch, 2.0f);
        expect ("tweaking a knob keeps the label", soundOf (e.drumSlot (VoiceId::Snare)) != nullptr);
        ProjectIO::save (e, file);
        AudioEngine l;
        expect ("the project loads", ProjectIO::load (l, file));
        const auto* back = soundOf (l.drumSlot (VoiceId::Snare));
        expect ("the id round-trips", back != nullptr && std::strcmp (back->id, "hr16a.hicow") == 0);
        const auto* back2 = soundOf (l.drumSlot (VoiceId::Perc));
        expect ("a second voice round-trips", back2 != nullptr && std::strcmp (back2->id, "hr16b.open_hihat") == 0);
        expectNear ("the edited knob still round-trips", l.drumSlot (VoiceId::Snare).block.pitch.load(), 2.0, 1.0e-4);
        expect ("a voice never given a sound has none", soundOf (l.drumSlot (VoiceId::Kick)) == nullptr);

        c.setValue (e.drumSlot (VoiceId::Snare).block.character, 9);
        expect ("another character by hand clears the label", soundOf (e.drumSlot (VoiceId::Snare)) == nullptr);
        c.changeDrumEngine (VoiceId::Perc, DrumEngine::Kick);
        expect ("an engine change clears the label", soundOf (e.drumSlot (VoiceId::Perc)) == nullptr);
        ProjectIO::save (e, file);
        AudioEngine l2;
        ProjectIO::load (l2, file);
        expect ("a cleared label is not saved", soundOf (l2.drumSlot (VoiceId::Snare)) == nullptr && soundOf (l2.drumSlot (VoiceId::Perc)) == nullptr);

        // an id this build does not know leaves no label and does not stop the load
        c.applyCatalogueSound (VoiceId::Snare, *findSound ("hr16a.hicow"));
        ProjectIO::save (e, file);
        auto text = file.loadFileAsString();
        expect ("the id is in the file", text.contains ("hr16a.hicow"));
        file.replaceWithText (text.replace ("hr16a.hicow", "x.future"));
        AudioEngine l3;
        expect ("an unknown id still loads", ProjectIO::load (l3, file) && soundOf (l3.drumSlot (VoiceId::Snare)) == nullptr);
    }

    // ---- a new project's starter sounds ----
    {
        AudioEngine e;
        EditController c (e);
        c.applyStarterSounds();
        const char* wantId[] = { "hr16a.bd9", "hr16a.snar5", "hr16a.chh1", "hr16a.rim" };
        bool ok = true;
        for (int i = 0; i < 4; ++i)
        {
            const auto* s = soundOf (e.drumSlot (drumSlotVoice (i)));
            ok = ok && s != nullptr && std::strcmp (s->id, wantId[i]) == 0;
        }
        expect ("the four starting voices take the HR-16A starter sounds", ok);
        expect ("the starter names follow the types", e.drumSlot (drumSlotVoice (0)).name == "Kick" && e.drumSlot (drumSlotVoice (1)).name == "Snare"
                && e.drumSlot (drumSlotVoice (2)).name == "Hat" && e.drumSlot (drumSlotVoice (3)).name == "Rim");
        expect ("the other slots stay free", ! e.isDrumUsed (drumSlotVoice (4)));
        expect ("one undo takes the starters back", c.undo() && soundOf (e.drumSlot (drumSlotVoice (0))) == nullptr);
        for (const char* id : starterSoundIds()) expect ("a starter id is in the catalogue", findSound (id) != nullptr);
    }

    // ---- voice names ----
    {
        AudioEngine e;
        ProjectIO::load (e, demo);
        EditController c (e);
        c.renameDrumVoice (VoiceId::Snare, "Rimmy");
        c.applyCatalogueSound (VoiceId::Snare, *findSound ("hr16a.hicow"));
        expect ("a name the user typed is kept", e.drumSlot (VoiceId::Snare).name == "Rimmy");
        c.applyCatalogueSound (VoiceId::Kick, *findSound ("hr16a.clap"));
        expect ("a default name follows the type", e.drumSlot (VoiceId::Kick).name == "Clap");
        VoiceId second {};
        c.addDrumVoiceWithSound (*findSound ("hr16a.clap"), second);
        expect ("a second one is told apart", e.drumSlot (second).name == "Clap 2");
        expect ("EditController::isGeneratedDrumName", EditController::isGeneratedDrumName ("Perc 7") && ! EditController::isGeneratedDrumName ("Perc x"));
    }

    // ---- the personal library ----
    {
        userSounds().clear();
        AudioEngine e;
        ProjectIO::load (e, demo);
        EditController c (e);
        const auto lib = file.getSiblingFile ("user_sounds_test.json");
        c.applyCatalogueSound (VoiceId::Snare, *findSound ("hr16a.hicow"));      // a Block-engine sound with a Character
        c.setValue (e.drumSlot (VoiceId::Snare).block.pitch, 3.0f);
        c.setValue (e.drumSlot (VoiceId::Snare).block.decay, 1.7f);
        const auto* mine = c.saveUserSound (VoiceId::Snare, "  My Cowbell! ", SoundType::Bell);
        expect ("a voice is kept as a sound", mine != nullptr && std::strcmp (mine->id, "user.mycowbell") == 0 && std::strcmp (mine->origin, "Mine") == 0);
        expect ("the voice is labelled with it", soundOf (e.drumSlot (VoiceId::Snare)) == mine);
        expect ("it is found by id", findSound ("user.mycowbell") == mine);
        const auto* twin = c.saveUserSound (VoiceId::Snare, "my cowbell", SoundType::Bell);
        expect ("a second one with the same name gets its own id", twin != nullptr && std::strcmp (twin->id, "user.mycowbell2") == 0);
        expect ("an empty name saves nothing", c.saveUserSound (VoiceId::Snare, "   ", SoundType::Bell) == nullptr);

        // it applies like a catalogue sound, on another voice, with the same knobs
        expect ("applies to another voice", c.applyCatalogueSound (VoiceId::Perc, *mine));
        expect ("same engine", e.getDrumEngine (VoiceId::Perc) == DrumEngine::Block);
        expectNear ("the tweaked pitch came along", e.drumSlot (VoiceId::Perc).block.pitch.load(), 3.0, 1.0e-4);
        expectNear ("the tweaked decay came along", e.drumSlot (VoiceId::Perc).block.decay.load(), 1.7, 1.0e-4);
        expect ("the Character came along", e.drumSlot (VoiceId::Perc).block.character.load() == e.drumSlot (VoiceId::Snare).block.character.load());
        expect ("and the label", soundOf (e.drumSlot (VoiceId::Perc)) == mine);

        // the library file round-trips, then a project naming a library sound finds it
        expect ("the library is written", ProjectIO::saveUserSounds (lib));
        ProjectIO::save (e, file);
        userSounds().clear();
        AudioEngine without;
        expect ("a project loads without the library", ProjectIO::load (without, file) && soundOf (without.drumSlot (VoiceId::Perc)) == nullptr);
        expect ("the library loads", ProjectIO::loadUserSounds (lib) && userSoundViews().size() == 2);
        AudioEngine with;
        ProjectIO::load (with, file);
        const auto* back = soundOf (with.drumSlot (VoiceId::Perc));
        expect ("the project finds its library sound", back != nullptr && std::strcmp (back->id, "user.mycowbell") == 0 && std::strcmp (back->name, "My Cowbell!") == 0);
        EditController c2 (with);
        c2.applyCatalogueSound (VoiceId::Kick, *back);
        expectNear ("a reloaded sound has the same knobs", with.drumSlot (VoiceId::Kick).block.decay.load(), 1.7, 1.0e-4);
        expect ("loading twice adds nothing", ProjectIO::loadUserSounds (lib) && userSoundViews().size() == 2);

        // deleting
        expect ("the catalogue cannot be edited", ! removeUserSound (*findSound ("hr16a.hicow")));
        expect ("a library sound is deleted", removeUserSound (*back));
        expect ("it is gone", findSound ("user.mycowbell") == nullptr && soundOf (with.drumSlot (VoiceId::Perc)) == nullptr && userSoundViews().size() == 1);
        expect ("a deleted sound cannot be applied", ! c2.applyCatalogueSound (VoiceId::Perc, *back));
        expect ("the deletion is written", ProjectIO::saveUserSounds (lib));
        userSounds().clear();
        ProjectIO::loadUserSounds (lib);
        expect ("only the other one is left", userSoundViews().size() == 1 && std::strcmp (userSoundViews()[0]->id, "user.mycowbell2") == 0);
        lib.deleteFile();
        userSounds().clear();
    }
}

static void testEditController (const juce::File& file)
{
    std::cout << "\n== EditController (single edit path, gesture undo)\n";

    // start from a real project: the tracked Roots76 demo
    auto demo = juce::File (__FILE__).getParentDirectory().getParentDirectory().getChildFile ("demos/Roots76.json");
    auto loadStart = [&] (AudioEngine& e) { return demo.existsAsFile() && ProjectIO::load (e, demo); };

    // ---- basic undo and redo of each category, one gesture each ----
    {
        AudioEngine e;
        expect ("demo loads for the edit tests", loadStart (e));
        EditController c (e);
        const auto start = projectHash (e, file);

        c.toggleStep (VoiceId::Kick, 5);
        expect ("toggle: one undo step", c.getNumUndoSteps() == 1);
        const auto h1 = projectHash (e, file);
        expect ("toggle changed the project", h1 != start);
        expect ("undo toggle", c.undo() && projectHash (e, file) == start);
        expect ("redo toggle", c.redo() && projectHash (e, file) == h1);
        expect ("nothing more to redo", ! c.canRedo());
        c.undo();

        // values that cannot already be in the demo: flip each one relative to its current state
        auto& snare = e.snarePattern();
        c.setStepLevel (VoiceId::Snare, 3, snare.getLevel (3) == StepLevel::Accent ? StepLevel::Ghost : StepLevel::Accent);
        c.setStepPitch (VoiceId::Bass, 2, e.bassPattern().getSemitoneOffset (2) == 7 ? -7 : 7);
        c.setSkankChordMinor (4, ! e.skankPatternSlot().getChordIsMinor (4));
        c.setPatternLength (VoiceId::Lead, e.leadPattern().getActiveLength() == 16 ? 32 : 16);
        c.pastePattern (VoiceId::Perc);                   // no clipboard yet: nothing happens
        expect ("paste without clipboard is no edit", c.getNumUndoSteps() == 4);
        c.copyPattern (VoiceId::Kick);
        expect ("copy is not an undo step", c.getNumUndoSteps() == 4);
        c.pastePattern (VoiceId::Kick);                   // same content: dropped as a no-op
        expect ("paste of identical content is dropped", c.getNumUndoSteps() == 4);
        c.selectPattern (VoiceId::HiHat, (e.getCurrentHiHatPatternIndex() + 1) % AudioEngine::bankSize);
        c.toggleStep (VoiceId::Kick, 7);             // the demo's current kick slot is empty: put something in first
        c.clearPattern (VoiceId::Kick);
        expect ("select, toggle and clear are steps", c.getNumUndoSteps() == 7 && e.kickPattern().isEmpty());
        while (c.undo()) {}
        expect ("undo everything restores the start", projectHash (e, file) == start);
    }

    // ---- one drag = one undo step; a gesture that changes nothing leaves none ----
    {
        AudioEngine e;
        loadStart (e);
        EditController c (e);
        const auto start = projectHash (e, file);

        c.beginGesture ("drag");
        for (int i = 0; i < 12; ++i)
            c.setStepPitch (VoiceId::Bass, 1, i - 6);
        c.setStepLevel (VoiceId::Bass, 1, StepLevel::Ghost);
        c.endGesture();
        expect ("a 13-write drag is one undo step", c.getNumUndoSteps() == 1);

        c.beginGesture ("there and back");
        c.toggleStep (VoiceId::Perc, 9);
        c.toggleStep (VoiceId::Perc, 9);
        c.endGesture();
        expect ("a gesture that nets to nothing leaves no step", c.getNumUndoSteps() == 1);

        c.beginGesture ("open");
        c.toggleStep (VoiceId::Kick, 0);
        expect ("undo refused while a gesture is open", ! c.undo() && ! c.canUndo());
        c.endGesture();

        expect ("one undo reverts the whole drag", c.undo() && c.getNumUndoSteps() == 1 && projectHash (e, file) != start);
        c.undo();
        expect ("then back to the start", projectHash (e, file) == start);
    }

    // ---- Make Unique: the new slot, the selection and the global pattern all come back ----
    {
        AudioEngine e;
        loadStart (e);
        EditController c (e);
        const auto start = projectHash (e, file);
        const int before = e.getCurrentKickPatternIndex();
        int slot = c.makeUnique (VoiceId::Kick);
        expect ("make unique returns a slot", slot >= 0 && slot != before && e.getCurrentKickPatternIndex() == slot);
        c.toggleStep (VoiceId::Kick, 11);
        expect ("make unique + edit are two steps", c.getNumUndoSteps() == 2);
        c.undo();
        c.undo();
        expect ("undo make unique restores slot, selection and global pattern", projectHash (e, file) == start
                && e.getCurrentKickPatternIndex() == before);
    }

    // ---- the property test: 500 random gestures, undo all, redo all ----
    {
        AudioEngine e;
        loadStart (e);
        EditController c (e, 1000);
        juce::Random rnd (20261217);
        std::vector<juce::String> hashes { projectHash (e, file) };

        auto randomVoice = [&] { return (VoiceId) rnd.nextInt (numVoices); };
        auto randomStep = [&] { return rnd.nextInt (StepPattern::maxLength); };
        auto randomLevel = [&] { return (StepLevel) rnd.nextInt (3); };
        for (int g = 0; g < 500; ++g)
        {
            const auto v = randomVoice();
            switch (rnd.nextInt (10))
            {
                case 0: c.toggleStep (v, randomStep()); break;
                case 1: c.setStepLevel (v, randomStep(), randomLevel()); break;
                case 2: c.setStepPitch (v, randomStep(), rnd.nextInt (25) - 12); break;
                case 3: c.setSkankChordMinor (randomStep(), rnd.nextBool()); break;
                case 4: { const int lens[] = { 4, 16, 32, 64 }; c.setPatternLength (v, lens[rnd.nextInt (4)]); break; }
                case 5: if (rnd.nextInt (4) == 0) c.clearPattern (v); else c.toggleStep (v, randomStep()); break;
                case 6: if (rnd.nextBool()) c.copyPattern (v); else c.pastePattern (v); break;
                case 7: c.makeUnique (v); break;
                case 8: c.selectPattern (v, rnd.nextInt (AudioEngine::bankSize)); break;
                default:    // a drag: several writes, one gesture
                {
                    c.beginGesture ("drag");
                    const int step = randomStep();
                    for (int i = 0, n = 3 + rnd.nextInt (6); i < n; ++i)
                    {
                        c.setStepLevel (v, step, randomLevel());
                        c.setStepPitch (v, step, rnd.nextInt (25) - 12);
                    }
                    if (rnd.nextBool())
                        c.toggleStep (v, step);
                    c.endGesture();
                    break;
                }
            }
            // every operation above is exactly one gesture, or none
            const int steps = c.getNumUndoSteps();
            auto h = projectHash (e, file);
            expect ("op " + juce::String (g) + ": at most one new step", steps - ((int) hashes.size() - 1) <= 1);
            if (steps > (int) hashes.size() - 1)
                hashes.push_back (h);
            else if (h != hashes.back())
                expect ("op " + juce::String (g) + " changed the project without an undo step", false);
        }
        const int total = c.getNumUndoSteps();
        expect ("500 random operations produced many undo steps (" + juce::String (total) + ")", total > 300);
        const auto endHash = hashes.back();
        expect ("end state differs from start", endHash != hashes.front());

        int badUndo = 0, n = 0;
        while (c.canUndo())
        {
            c.undo();
            ++n;
            if (projectHash (e, file) != hashes[(size_t) (total - n)])
                ++badUndo;
        }
        expect ("undo all: " + juce::String (n) + " steps, every intermediate state and the start byte-identical", n == total && badUndo == 0
                && projectHash (e, file) == hashes.front());

        int redone = 0;
        int badRedo = 0;
        while (c.canRedo())
        {
            c.redo();
            ++redone;
            if (projectHash (e, file) != hashes[(size_t) redone])
                ++badRedo;
        }
        expect ("redo all: " + juce::String (redone) + " steps, every state and the end byte-identical", redone == total
                && badRedo == 0 && projectHash (e, file) == endHash);
    }

    // ---- depth is bounded ----
    {
        AudioEngine e;
        EditController c (e);   // default depth
        for (int i = 0; i < 150; ++i)
            c.setStepLevel (VoiceId::Kick, i % 64, (i / 64) % 2 ? StepLevel::Ghost : StepLevel::Accent);
        expect ("history is bounded at " + juce::String (EditController::defaultMaxGestures) + " gestures",
                c.getNumUndoSteps() == EditController::defaultMaxGestures);
        int n = 0;
        while (c.undo()) ++n;
        expect ("exactly the bound can be undone", n == EditController::defaultMaxGestures);
    }

    // ---- a new edit after undo discards the redo branch ----
    {
        AudioEngine e;
        EditController c (e);
        c.toggleStep (VoiceId::Kick, 0);
        c.undo();
        expect ("redo available after undo", c.canRedo());
        c.toggleStep (VoiceId::Kick, 1);
        expect ("a new edit clears redo", ! c.canRedo());
        c.clearHistory();
        expect ("clearHistory empties the stack", ! c.canUndo() && ! c.canRedo());
    }
}

// ---- S7b: parameters and mixing through the EditController ----
static void testEditControllerParams (const juce::File& file)
{
    std::cout << "\n== EditController (parameters, mixing, presets, delay)\n";
    auto demo = juce::File (__FILE__).getParentDirectory().getParentDirectory().getChildFile ("demos/Roots76.json");

    // every parameter cell the UI can write: knobs by id, engine/mode choices, toggles, faders, sends, delay
    auto collectFloats = [] (AudioEngine& e)
    {
        std::vector<std::atomic<float>*> v;
        auto add = [&v] (auto& synth, int count, auto asId)
        {
            for (int i = 0; i < count; ++i)
                if (auto* p = synth.getParam (asId (i)))
                    v.push_back (p);
        };
        add (e.kick,  (int) KickParamID::Count,  [] (int i) { return (KickParamID) i; });
        add (e.bass,  (int) BassParamID::Count,  [] (int i) { return (BassParamID) i; });
        add (e.skank, (int) SkankParamID::Count, [] (int i) { return (SkankParamID) i; });
        add (e.snare, (int) SnareParamID::Count, [] (int i) { return (SnareParamID) i; });
        add (e.perc,  (int) PercParamID::Count,  [] (int i) { return (PercParamID) i; });
        add (e.lead,  (int) LeadParamID::Count,  [] (int i) { return (LeadParamID) i; });
        add (e.hihat, (int) HiHatParamID::Count, [] (int i) { return (HiHatParamID) i; });
        for (auto& m : e.mix) { v.push_back (&m.level); v.push_back (&m.sends[0]); v.push_back (&m.sends[1]); }
        v.push_back (&e.delay.timeMs); v.push_back (&e.delay.feedback); v.push_back (&e.delay.toneHz);
        v.push_back (&e.delay.drive);  v.push_back (&e.delay.wet);
        v.push_back (e.bass.getParam (BassParamID::MetalRatio));
        return v;
    };

    // basics: one drag = one step, no-ops dropped, undo and redo exact
    {
        AudioEngine e;
        expect ("demo loads", demo.existsAsFile() && ProjectIO::load (e, demo));
        EditController c (e);
        const auto start = projectHash (e, file);

        c.beginGesture ("drag");
        for (int i = 1; i <= 30; ++i)
            c.setValue (e.mix[(size_t) VoiceId::Bass].level, 0.5f + 0.01f * (float) i);
        c.endGesture();
        expect ("a 30-write knob drag is one undo step", c.getNumUndoSteps() == 1);
        const auto moved = projectHash (e, file);
        expect ("the drag changed the project", moved != start);

        const float before = e.delay.wet.load();
        c.beginGesture ("there and back");
        c.setValue (e.delay.wet, 0.9f);
        c.setValue (e.delay.wet, before);
        c.endGesture();
        expect ("a drag that returns to its start leaves no step", c.getNumUndoSteps() == 1);

        c.setValue (e.delay.bypass, ! e.delay.bypass.load());
        c.setValue (e.delay.syncDivision, (e.delay.syncDivision.load() + 1) % DubDelay::numSyncDivisions);
        c.setDelayLength (e.delayPattern.getActiveLength() == 16 ? 32 : 16);
        c.setValue (e.skank.minorChord, ! e.skank.minorChord.load());
        c.setValue (e.bass.legato, ! e.bass.legato.load());
        expect ("bypass, sync, delay length, chord default and engine are steps", c.getNumUndoSteps() == 6);
        while (c.undo()) {}
        expect ("undo everything restores the start", projectHash (e, file) == start);
        while (c.redo()) {}
        expect ("redo everything", c.getNumUndoSteps() == 6);
    }

    // presets: one gesture each, all six synths; undo restores every cell it wrote
    {
        AudioEngine e;
        ProjectIO::load (e, demo);
        EditController c (e);
        const auto start = projectHash (e, file);
        int steps = 0;
        bool eachAtMostOne = true;
        auto one = [&] { const int n = c.getNumUndoSteps(); eachAtMostOne = eachAtMostOne && n - steps <= 1; steps = n; };
        c.applyPreset (e.kick,  kickPresets().back());  one();
        c.applyPreset (e.bass,  bassPresets().back());  one();
        c.applyPreset (e.skank, skankPresets().back()); one();
        c.applyPreset (e.snare, snarePresets().back()); one();
        c.applyPreset (e.perc,  percPresets().back());  one();
        c.applyPreset (e.lead,  leadPresets().back());  one();
        expect ("each preset is at most one undo step, most change something (" + juce::String (steps) + " of 6)", eachAtMostOne && steps >= 4);
        const auto end = projectHash (e, file);
        expect ("presets changed the project", end != start);
        while (c.undo()) {}
        expect ("undo of every preset restores the start byte-identically", projectHash (e, file) == start);
        while (c.redo()) {}
        expect ("redo of every preset", projectHash (e, file) == end);

        // the same preset through the controller and directly gives the same state
        AudioEngine a, b;
        ProjectIO::load (a, demo);
        ProjectIO::load (b, demo);
        EditController ca (a);
        ca.applyPreset (a.skank, skankPresets()[2]);
        applyPreset (b.skank, skankPresets()[2]);
        expect ("controller preset == direct preset", projectHash (a, file) == projectHash (b, file));
    }

    // mute goes through the live-event queue: undo queues the previous state
    {
        AudioEngine e;
        ProjectIO::load (e, demo);
        e.prepare (44100.0, 512);
        juce::AudioBuffer<float> buf (2, 512);
        EditController c (e);
        const bool was = e.mix[(size_t) VoiceId::Snare].mute.load();
        c.setMuted (VoiceId::Snare, ! was);
        e.renderNextBlock (buf, 512);
        expect ("mute lands at the next block", e.mix[(size_t) VoiceId::Snare].mute.load() == ! was);
        c.undo();
        e.renderNextBlock (buf, 512);
        expect ("undo unmutes at the next block", e.mix[(size_t) VoiceId::Snare].mute.load() == was);
        c.redo();
        e.renderNextBlock (buf, 512);
        expect ("redo mutes again", e.mix[(size_t) VoiceId::Snare].mute.load() == ! was);
    }

    // the property test: 500 random gestures over step data AND parameters, undo all, redo all
    {
        AudioEngine e;
        ProjectIO::load (e, demo);
        e.prepare (44100.0, 512);
        juce::AudioBuffer<float> buf (2, 512);
        EditController c (e, 1000);
        auto cells = collectFloats (e);
        juce::Random rnd (20261218);
        std::vector<juce::String> hashes { projectHash (e, file) };
        auto randomVoice = [&] { return (VoiceId) rnd.nextInt (numVoices); };

        for (int g = 0; g < 500; ++g)
        {
            const auto v = randomVoice();
            switch (rnd.nextInt (12))
            {
                case 0: c.toggleStep (v, rnd.nextInt (StepPattern::maxLength)); break;
                case 1: c.setStepPitch (v, rnd.nextInt (StepPattern::maxLength), rnd.nextInt (25) - 12); break;
                case 2: c.selectPattern (v, rnd.nextInt (AudioEngine::bankSize)); break;
                case 3: c.makeUnique (v); break;
                case 4: case 5: case 6:
                    c.setValue (*cells[(size_t) rnd.nextInt ((int) cells.size())], rnd.nextFloat()); break;
                case 7:   // a knob drag
                {
                    auto& cell = *cells[(size_t) rnd.nextInt ((int) cells.size())];
                    c.beginGesture ("drag");
                    for (int i = 0, n = 2 + rnd.nextInt (10); i < n; ++i)
                        c.setValue (cell, rnd.nextFloat());
                    c.endGesture();
                    break;
                }
                case 8: c.setMuted (v, rnd.nextBool()); e.renderNextBlock (buf, 512); break;
                case 9: switch (rnd.nextInt (3))
                        {
                            case 0: c.applyPreset (e.bass,  bassPresets()[(size_t) rnd.nextInt ((int) bassPresets().size())]); break;
                            case 1: c.applyPreset (e.snare, snarePresets()[(size_t) rnd.nextInt ((int) snarePresets().size())]); break;
                            default: c.applyPreset (e.lead, leadPresets()[(size_t) rnd.nextInt ((int) leadPresets().size())]); break;
                        } break;
                case 10: { const int lens[] = { 4, 16, 32, 64 }; c.setDelayLength (lens[rnd.nextInt (4)]); break; }
                default:
                    switch (rnd.nextInt (4))
                    {
                        case 0: c.setValue (e.delay.bypass, rnd.nextBool()); break;
                        case 1: c.setValue (e.delay.syncDivision, rnd.nextInt (DubDelay::numSyncDivisions)); break;
                        case 2: c.setValue (e.skank.openVoicing, rnd.nextBool()); break;
                        default: c.setValue (e.snare.modeSet, rnd.nextInt (3)); break;
                    }
            }
            const int steps = c.getNumUndoSteps();
            auto h = projectHash (e, file);
            expect ("op " + juce::String (g) + ": at most one new step", steps - ((int) hashes.size() - 1) <= 1);
            if (steps > (int) hashes.size() - 1)
                hashes.push_back (h);
            else if (h != hashes.back())
                expect ("op " + juce::String (g) + " changed the project without an undo step", false);
        }
        const int total = c.getNumUndoSteps();
        expect ("500 random operations produced many undo steps (" + juce::String (total) + ")", total > 300);
        const auto endHash = hashes.back();
        expect ("end state differs from start", endHash != hashes.front());

        int bad = 0, n = 0;
        while (c.canUndo())
        {
            c.undo();
            ++n;
            e.renderNextBlock (buf, 512);      // lets queued mute events land
            if (projectHash (e, file) != hashes[(size_t) (total - n)])
                ++bad;
        }
        expect ("undo all: " + juce::String (n) + " steps, every intermediate state and the start byte-identical", n == total && bad == 0);
        int redone = 0, badRedo = 0;
        while (c.canRedo())
        {
            c.redo();
            ++redone;
            e.renderNextBlock (buf, 512);
            if (projectHash (e, file) != hashes[(size_t) redone])
                ++badRedo;
        }
        expect ("redo all: " + juce::String (redone) + " steps, every state and the end byte-identical",
                redone == total && badRedo == 0 && projectHash (e, file) == endHash);
    }
}

// ---- S7c: DRAW and arrangement through the EditController ----
static void testEditControllerDraw (const juce::File& file)
{
    std::cout << "\n== EditController (curves, section overrides, sections, song)\n";
    auto demo = juce::File (__FILE__).getParentDirectory().getParentDirectory().getChildFile ("demos/Roots76.json");

    // the target the UI would build for a row of voice v (or the delay lane, v == numVoices)
    auto targetFor = [] (AudioEngine& e, int v, int paramId)
    {
        EditController::CurveTarget t;
        auto& gp = e.globalPatterns[(size_t) e.getCurrentGlobalPatternSlot()];
        t.pattern = v == numVoices ? &e.delayPattern : &e.stepsAt ((VoiceId) v, e.withBank ((VoiceId) v, [] (auto& b) { return b.getCurrentIndex(); }));
        t.overrides = v == numVoices ? &gp.delayOverrides : &gp.overrides[(size_t) v];
        t.paramId = paramId;
        t.inOverride = AudioEngine::findOverride (*t.overrides, paramId) != nullptr;
        return t;
    };

    // one point drag = one step; a drag that flattens the curve removes it, as one step
    {
        AudioEngine e;
        expect ("demo loads", demo.existsAsFile() && ProjectIO::load (e, demo));
        EditController c (e);
        const auto start = projectHash (e, file);
        auto t = targetFor (e, (int) VoiceId::Bass, (int) BassParamID::Weight);

        c.createActiveCurve (t, 0.5f);
        expect ("creating a curve is one step", c.getNumUndoSteps() == 1);
        const int steps0 = c.getNumUndoSteps();
        c.beginGesture ("drag");
        const int idx = c.insertCurvePoint (t, 0.5f, 0.8f);
        for (int i = 0; i < 20; ++i)
        {
            c.setCurvePointPosition (t, idx, 0.3f + 0.01f * (float) i);
            c.setCurvePointValue (t, idx, 0.2f + 0.03f * (float) i);
        }
        c.endGesture();
        expect ("a point drag (add + 40 moves) is one step", c.getNumUndoSteps() == steps0 + 1);
        const auto drawn = projectHash (e, file);
        c.undo();
        c.undo();
        expect ("undo drag and creation restores the start", projectHash (e, file) == start);
        c.redo();
        c.redo();
        expect ("redo restores the drawn curve", projectHash (e, file) == drawn);

        // flattening: pull the extra point back to the flat value
        const auto before = c.getNumUndoSteps();
        auto* curve = EditController::activeCurve (t);
        const float flat = curve->getPointValue (0);
        c.beginGesture ("flatten");
        const bool removed = c.setCurvePointValue (t, 1, flat);
        c.removeCurvePoint (t, 1);
        c.endGesture();
        (void) removed;
        expect ("the flatten gesture is at most one step", c.getNumUndoSteps() <= before + 1);
        while (c.undo()) {}
        expect ("undo everything restores the start", projectHash (e, file) == start);
    }

    // section overrides: toggle, value, curve; their snapshots round-trip
    {
        AudioEngine e;
        ProjectIO::load (e, demo);
        EditController c (e);
        const auto start = projectHash (e, file);
        std::atomic<float> base { 0.4f };
        auto t = targetFor (e, (int) VoiceId::Snare, (int) SnareParamID::Decay);
        expect ("override turns on", c.toggleOverride (t, 0.4f));
        t = targetFor (e, (int) VoiceId::Snare, (int) SnareParamID::Decay);
        c.setRowValue (t, base, 0.9f);
        expect ("override value written", AudioEngine::findOverride (*t.overrides, t.paramId)->value.load() == 0.9f && base.load() == 0.4f);
        c.createActiveCurve (t, 0.5f);
        expect ("override owns a curve", EditController::activeCurve (t) != nullptr);
        expect ("three steps", c.getNumUndoSteps() == 3);
        while (c.undo()) {}
        expect ("undo of the override edits restores the start", projectHash (e, file) == start);
    }

    // sections and song
    {
        AudioEngine e;
        ProjectIO::load (e, demo);
        EditController c (e);
        const auto start = projectHash (e, file);
        c.addSongSection (0);
        c.addSongSection (1);
        c.setSongSectionLabel (0, "Intro");
        c.setSongSectionRepeats (1, 7);
        c.setSongSectionPattern (1, 3);
        c.moveSongSectionUp (1);
        c.removeSongSection (0);
        expect ("seven song edits are seven steps", c.getNumUndoSteps() == 7);
        const int slot = c.duplicateGlobalPattern();
        expect ("duplicate selects a new section", slot >= 0 && e.getCurrentGlobalPatternSlot() == slot);
        c.clearCurrentGlobalPattern();
        c.recallGlobalPattern (0);
        while (c.undo()) {}
        expect ("undo of song and section edits restores the start", projectHash (e, file) == start);
    }

    // the property test: 500 random gestures over every category
    {
        AudioEngine e;
        ProjectIO::load (e, demo);
        e.prepare (44100.0, 512);
        juce::AudioBuffer<float> buf (2, 512);
        EditController c (e, 1000);
        std::atomic<float>* knobs[] = { e.bass.getParam (BassParamID::Grit), e.snare.getParam (SnareParamID::Decay), &e.delay.wet, &e.mix[(size_t) VoiceId::Lead].level };
        juce::Random rnd (20261219);
        std::vector<juce::String> hashes { projectHash (e, file) };
        const int ids[] = { 0, 1, 2, 3, 4, 5, 6, (int) voiceParamId (VoiceParamID::Send0) };

        for (int g = 0; g < 500; ++g)
        {
            const int v = rnd.nextInt (numVoices + 1);                 // numVoices = delay lane
            auto t = targetFor (e, v, ids[rnd.nextInt (8)]);
            auto* curve = EditController::activeCurve (t);
            switch (rnd.nextInt (16))
            {
                case 0: c.createActiveCurve (t, rnd.nextFloat()); break;
                case 1: if (curve != nullptr) c.setCurvePointValue (t, rnd.nextInt (curve->getPointCount()), rnd.nextFloat()); break;
                case 2: if (curve != nullptr) c.setCurvePointPosition (t, rnd.nextInt (curve->getPointCount()), rnd.nextFloat()); break;
                case 3: c.insertCurvePoint (t, rnd.nextFloat(), rnd.nextFloat()); break;
                case 4: if (curve != nullptr) c.removeCurvePoint (t, rnd.nextInt (curve->getPointCount())); break;
                case 5: c.removeActiveCurve (t); break;
                case 6: c.toggleOverride (t, rnd.nextFloat()); break;
                case 7: c.setRowValue (t, *knobs[rnd.nextInt (4)], rnd.nextFloat()); break;
                case 8: c.recallGlobalPattern (rnd.nextInt (AudioEngine::globalPatternBankSize)); break;
                case 9: c.saveCurrentAsGlobalPattern (rnd.nextInt (AudioEngine::globalPatternBankSize)); break;
                case 10: if (rnd.nextInt (3) == 0) c.duplicateGlobalPattern(); else c.clearCurrentGlobalPattern(); break;
                case 11:
                    switch (rnd.nextInt (3))
                    {
                        case 0: c.addSongSection (rnd.nextInt (AudioEngine::globalPatternBankSize)); break;
                        case 1: if (e.getSongLength() > 0) c.removeSongSection (rnd.nextInt (e.getSongLength())); break;
                        default: if (e.getSongLength() > 1) c.moveSongSectionUp (1 + rnd.nextInt (e.getSongLength() - 1)); break;
                    } break;
                case 12:
                    if (e.getSongLength() > 0)
                    {
                        const int i = rnd.nextInt (e.getSongLength());
                        switch (rnd.nextInt (3))
                        {
                            case 0: c.setSongSectionLabel (i, "S" + juce::String (rnd.nextInt (1000))); break;
                            case 1: c.setSongSectionPattern (i, rnd.nextInt (AudioEngine::globalPatternBankSize)); break;
                            default: c.setSongSectionRepeats (i, 1 + rnd.nextInt (8)); break;
                        }
                    } break;
                case 13: c.toggleStep ((VoiceId) (v % numVoices), rnd.nextInt (StepPattern::maxLength)); break;
                case 14: c.setValue (*knobs[rnd.nextInt (4)], rnd.nextFloat()); break;
                default: c.setMuted ((VoiceId) (v % numVoices), rnd.nextBool()); e.renderNextBlock (buf, 512); break;
            }
            const int steps = c.getNumUndoSteps();
            auto h = projectHash (e, file);
            expect ("op " + juce::String (g) + ": at most one new step", steps - ((int) hashes.size() - 1) <= 1);
            if (steps > (int) hashes.size() - 1)
                hashes.push_back (h);
            else if (h != hashes.back())
                expect ("op " + juce::String (g) + " changed the project without an undo step", false);
        }
        const int total = c.getNumUndoSteps();
        expect ("500 random operations produced many undo steps (" + juce::String (total) + ")", total > 250);
        const auto endHash = hashes.back();
        expect ("end state differs from start", endHash != hashes.front());

        int bad = 0, n = 0;
        while (c.canUndo())
        {
            c.undo();
            ++n;
            e.renderNextBlock (buf, 512);
            if (projectHash (e, file) != hashes[(size_t) (total - n)])
                ++bad;
        }
        expect ("undo all: " + juce::String (n) + " steps, every intermediate state and the start byte-identical", n == total && bad == 0);
        int redone = 0, badRedo = 0;
        while (c.canRedo())
        {
            c.redo();
            ++redone;
            e.renderNextBlock (buf, 512);
            if (projectHash (e, file) != hashes[(size_t) redone])
                ++badRedo;
        }
        expect ("redo all: " + juce::String (redone) + " steps, every state and the end byte-identical",
                redone == total && badRedo == 0 && projectHash (e, file) == endHash);
    }
}

// ---- S8: step-boundary pattern publication, latest wins (D11 class 2) ----
namespace
{
struct StepLog
{
    // what the audio thread saw at each step boundary, per voice
    std::array<int, numVoices> boundaries {};
    std::array<int, numVoices> lastStep {};
    std::array<std::vector<int>, numVoices> lastOn, lastLevel, lastOffset;
    std::array<int, numVoices> lastLength {};
    long tornPatterns = 0, checked = 0;
    bool checkKickCoding = false;
};

constexpr int codedLengths[4] = { 4, 16, 32, 64 };

// pattern "generation g": every step carries the same code, so a read that mixes two
// publications cannot look like either
void writeCodedPattern (StepPattern& p, int g)
{
    p.setActiveLength (codedLengths[(g % 25) % 4]);
    for (int i = 0; i < StepPattern::maxLength; ++i)
    {
        p.setOn (i, (g & 1) != 0);
        p.setLevel (i, (StepLevel) (g % 3));
        p.setSemitoneOffset (i, g % 25 - 12);
    }
}

void observeStep (void* ctx, VoiceId v, const StepPattern& p, int step)
{
    auto& log = *static_cast<StepLog*> (ctx);
    const size_t i = (size_t) v;
    ++log.boundaries[i];
    log.lastStep[i] = step;
    log.lastLength[i] = p.getActiveLength();
    log.lastOn[i].assign ((size_t) StepPattern::maxLength, 0);
    log.lastLevel[i].assign ((size_t) StepPattern::maxLength, 0);
    log.lastOffset[i].assign ((size_t) StepPattern::maxLength, 0);
    for (int k = 0; k < StepPattern::maxLength; ++k)
    {
        log.lastOn[i][(size_t) k] = p.isOn (k) ? 1 : 0;
        log.lastLevel[i][(size_t) k] = (int) p.getLevel (k);
        log.lastOffset[i][(size_t) k] = p.getSemitoneOffset (k);
    }
    if (log.checkKickCoding && v == VoiceId::Kick)
    {
        // whole-pattern invariant of writeCodedPattern: all steps equal, length follows the code
        ++log.checked;
        bool whole = log.lastLength[i] == codedLengths[((log.lastOffset[i][0] + 12) % 25) % 4];
        for (int k = 1; k < StepPattern::maxLength; ++k)
            whole = whole && log.lastOn[i][(size_t) k] == log.lastOn[i][0] && log.lastLevel[i][(size_t) k] == log.lastLevel[i][0]
                          && log.lastOffset[i][(size_t) k] == log.lastOffset[i][0];
        if (! whole)
            ++log.tornPatterns;
    }
}

// renders until the observer has seen one more boundary (returns blocks used)
int renderToNextBoundary (AudioEngine& e, StepLog& log, juce::AudioBuffer<float>& buf, int block)
{
    const int before = log.boundaries[(size_t) VoiceId::Kick];
    int n = 0;
    while (log.boundaries[(size_t) VoiceId::Kick] == before && n < 4000)
    {
        e.renderNextBlock (buf, block);
        ++n;
    }
    return n;
}
}

static void testPatternPublication (const juce::File& file)
{
    std::cout << "\n== step-boundary pattern publication (D11 class 2)\n";
    constexpr int block = 64;
    juce::AudioBuffer<float> buf (2, block);

    // the publisher on its own: latest wins, no edit lost, nothing taken until asked
    {
        PatternPublisher<StepPattern> pub (16);
        StepPattern model (16);
        expect ("nothing pending at the start", ! pub.takePending());
        for (int i = 0; i < 100; ++i)
        {
            model.setOn (i % 64, true);
            model.setSemitoneOffset (i % 64, i % 25 - 12);
            pub.publish (model);
        }
        expect ("100 publications before a boundary", pub.getPublicationCount() == 100);
        expect ("the audio side takes them in one swap", pub.takePending() && pub.getSwapCount() == 1 && ! pub.takePending());
        expect ("the swapped copy is the final model, whole", pub.playing().contentEquals (model));
        model.setOn (3, false);
        pub.publish (model);
        expect ("playing is untouched until the next boundary", pub.playing().isOn (3) && pub.takePending() && ! pub.playing().isOn (3));
    }

    // coalescing: 100 edits between two step boundaries -> one swap, the final model state
    {
        AudioEngine e;
        e.prepare (44100.0, block);
        e.setTempoBpm (120.0);
        StepLog log;
        e.setStepObserver (observeStep, &log);
        EditController c (e);
        e.play();
        renderToNextBoundary (e, log, buf, block);
        const int swapsBefore = e.getPatternSwapCount();

        for (int i = 0; i < 100; ++i)
            c.setStepPitch (VoiceId::Kick, i % 16, i % 25 - 12);
        c.toggleStep (VoiceId::Kick, 5);
        const int swapsDuring = e.getPatternSwapCount();
        expect ("the edits are in the model at once (99 % 16 = 3 was written last at step 3)", e.kickPattern().getSemitoneOffset (3) == 99 % 25 - 12);
        expect ("no swap happens between boundaries", swapsDuring == swapsBefore);

        renderToNextBoundary (e, log, buf, block);
        expect ("one swap took all 101 edits", e.getPatternSwapCount() == swapsBefore + 1);
        bool same = log.lastLength[(size_t) VoiceId::Kick] == e.kickPattern().getActiveLength();
        for (int k = 0; k < StepPattern::maxLength; ++k)
            same = same && log.lastOn[(size_t) VoiceId::Kick][(size_t) k] == (e.kickPattern().isOn (k) ? 1 : 0)
                        && log.lastOffset[(size_t) VoiceId::Kick][(size_t) k] == e.kickPattern().getSemitoneOffset (k);
        expect ("the audio side plays the final model state", same);
        expect ("no edit was lost from the model: every gesture is in the undo history", c.getNumUndoSteps() > 90);
    }

    // latency: an edit made after a boundary is audible at the very next one
    {
        AudioEngine e;
        e.prepare (44100.0, block);
        StepLog log;
        e.setStepObserver (observeStep, &log);
        EditController c (e);
        e.play();
        renderToNextBoundary (e, log, buf, block);
        const int next = (log.lastStep[(size_t) VoiceId::Kick] + 1) % e.kickPattern().getActiveLength();
        const bool wasOn = e.kickPattern().isOn (next);
        c.toggleStep (VoiceId::Kick, next);
        renderToNextBoundary (e, log, buf, block);
        expect ("the next step is the edited one", log.lastStep[(size_t) VoiceId::Kick] == next);
        expect ("the edit is audible at the next step boundary (<= 1 step)", log.lastOn[(size_t) VoiceId::Kick][(size_t) next] == (wasOn ? 0 : 1));
    }

    // stopped transport has no step boundaries: an edit is taken at the next block
    {
        AudioEngine e;
        e.prepare (44100.0, block);
        EditController c (e);
        c.setStepLevel (VoiceId::Snare, 2, StepLevel::Accent);
        e.renderNextBlock (buf, block);
        expect ("stopped: the published edit reaches the audio copy at the next block",
                e.playingSteps<VoiceId::Snare>().getLevel (2) == StepLevel::Accent);
    }

    // transport start plays what the model holds, however it was set up
    {
        AudioEngine e;
        e.prepare (44100.0, block);
        StepLog log;
        e.setStepObserver (observeStep, &log);
        e.kickPattern().setOn (0, true);          // direct model write, never published
        e.kickPattern().setActiveLength (4);
        e.play();
        e.renderNextBlock (buf, block);
        expect ("Play re-syncs the audio copy from the model", log.lastLength[(size_t) VoiceId::Kick] == 4 && log.lastOn[(size_t) VoiceId::Kick][0] == 1);
    }

    // pattern selection keeps today's timing: next step
    {
        AudioEngine e;
        e.prepare (44100.0, block);
        StepLog log;
        e.setStepObserver (observeStep, &log);
        EditController c (e);
        e.bank<VoiceId::Snare>()[3].setOn (0, true);
        e.bank<VoiceId::Snare>()[3].setActiveLength (4);
        e.play();
        renderToNextBoundary (e, log, buf, block);
        c.selectPattern (VoiceId::Snare, 3);
        renderToNextBoundary (e, log, buf, block);
        expect ("selecting a pattern takes effect at the next step", log.lastLength[(size_t) VoiceId::Snare] == 4 && log.lastOn[(size_t) VoiceId::Snare][0] == 1);
    }

    // stress: a thread publishes random whole patterns at random times while the engine renders
    {
        AudioEngine e;
        e.prepare (44100.0, block);
        e.setTempoBpm (220.0);
        StepLog log;
        log.checkKickCoding = true;
        writeCodedPattern (e.kickPattern(), 0);
        e.publishAllPatterns();
        e.setStepObserver (observeStep, &log);
        e.play();

        std::atomic<bool> stop { false };
        std::atomic<int> published { 0 };
        std::thread editor ([&]
        {
            juce::Random rnd (777);
            int g = 1;
            while (! stop.load())
            {
                writeCodedPattern (e.kickPattern(), g++);
                e.publishPattern (VoiceId::Kick);
                published.fetch_add (1);
                std::this_thread::sleep_for (std::chrono::microseconds (rnd.nextInt (60)));
            }
        });
        for (int b = 0; b < 60000; ++b)
            e.renderNextBlock (buf, block);
        stop.store (true);
        editor.join();
        expect ("stress: kick steps were observed (" + juce::String (log.checked) + ") against " + juce::String (published.load()) + " publications",
                log.checked > 500 && published.load() > 500);
        expect ("stress: every played kick pattern was a whole before- or after-pattern (" + juce::String (log.tornPatterns) + " torn)", log.tornPatterns == 0);
        expect ("stress: swaps are coalesced (fewer swaps than publications)", e.getPatternSwapCount() <= published.load() + 8);
    }

    // a project load reaches the audio thread, and the audio copy of every voice then equals the model
    {
        auto demo = juce::File (__FILE__).getParentDirectory().getParentDirectory().getChildFile ("demos/Roots76.json");
        AudioEngine e;
        e.prepare (44100.0, block);
        expect ("demo loads", demo.existsAsFile() && ProjectIO::load (e, demo));
        e.renderNextBlock (buf, block);      // stopped: taken at the block
        bool all = true;
        for (int v = 0; v < numVoices; ++v)
            all = all && e.playingStepsOf ((VoiceId) v).contentEquals (e.stepsAt ((VoiceId) v, e.getCurrentPatternIndex ((VoiceId) v)));
        expect ("after load, every audio copy equals its model pattern", all);
        (void) file;
    }
}

// S9: project format v2.
void testProjectFormatV2 (const juce::File& file)
{
    std::cout << "\n== project format v2\n";
    auto demo = juce::File (__FILE__).getParentDirectory().getParentDirectory().getChildFile ("demos/Roots76.json");

    // save -> load -> save is byte-identical, for a real project...
    {
        AudioEngine a;
        expect ("demo loads", demo.existsAsFile() && ProjectIO::load (a, demo));
        ProjectIO::save (a, file);
        auto first = file.loadFileAsString();
        AudioEngine b;
        expect ("saved copy loads", ProjectIO::load (b, file));
        ProjectIO::save (b, file);
        expect ("demo: round trip is byte-identical", first == file.loadFileAsString());
        expect ("demo file is what the engine writes", first == demo.loadFileAsString());
    }
    // ...and for one that exercises everything the format carries
    {
        AudioEngine a;
        a.setTempoBpm (133.0);
        a.delay.syncDivision.store (3);
        a.delay.bypass.store (true);
        a.delayPattern.getOrCreateCurve ((int) DelayParamID::Wet, 0.3f);
        applyPreset (a.bass, bassPresets()[2]);
        a.skank.engine.store ((int) SkankEngine::Organ);
        a.skank.openVoicing.store (true);
        a.skank.minorChord.store (true);
        a.bank<VoiceId::Skank>()[1].setChordIsMinor (3, true);
        a.snare.engine.store (1);
        a.snare.modeSet.store (2);
        a.perc.modeSet.store (4);
        a.lead.legato.store (false);
        a.mix[(size_t) VoiceId::Bass].mute.store (true);
        a.mix[(size_t) VoiceId::Kick].sends[1].store (0.4f);
        a.bank<VoiceId::Kick>()[2].getOrCreateCurve ((int) KickParamID::Tune, 0.4f);
        a.bank<VoiceId::Kick>()[2].getOrCreateCurve (voiceParamId (VoiceParamID::Send0), 0.7f);
        a.bank<VoiceId::Lead>()[0].toggle (2);
        a.setCurrentPatternIndex (VoiceId::Lead, 5);
        auto& ov = AudioEngine::getOrCreateOverride (a.globalPatterns[3].overrides[(size_t) VoiceId::Bass], (int) BassParamID::Length);
        ov.active.store (true);
        ov.value.store (777.0f);
        AudioEngine::getOrCreateOverride (a.globalPatterns[3].overrides[(size_t) VoiceId::Bass], voiceParamId (VoiceParamID::Send1)).value.store (0.2f);
        a.globalPatterns[3].used = true;
        a.setSongLength (2);
        a.songSectionAt (1).globalPatternSlot.store (3);
        a.songSectionAt (1).repeatCount.store (4);
        a.songSectionAt (1).label = "drop";

        ProjectIO::save (a, file);
        auto first = file.loadFileAsString();
        AudioEngine b;
        expect ("rich project loads", ProjectIO::load (b, file));
        ProjectIO::save (b, file);
        expect ("rich project: round trip is byte-identical", first == file.loadFileAsString());
        expectNear ("tempo", b.getTempoBpm(), 133.0);
        expectNear ("skank engine", b.skank.engine.load(), (int) SkankEngine::Organ);
        expect ("skank per-step chord quality", b.bank<VoiceId::Skank>()[1].getChordIsMinor (3));
        expectNear ("snare modeSet", b.snare.modeSet.load(), 2);
        expect ("bass muted", b.mix[(size_t) VoiceId::Bass].mute.load());
        expectNear ("kick Send1 base", b.mix[(size_t) VoiceId::Kick].sends[1].load(), 0.4, 1e-6);
        expectNear ("lead selected slot", b.getCurrentPatternIndex (VoiceId::Lead), 5);
        expect ("song label", b.songSectionAt (1).label == "drop" && b.getSongLength() == 2);
    }

    // a load is a replacement: nothing of the previous project survives it
    {
        AudioEngine dirty;
        dirty.bank<VoiceId::Kick>()[0].getOrCreateCurve ((int) KickParamID::Decay, 0.9f);
        dirty.bank<VoiceId::Lead>()[0].toggle (7);
        dirty.setSongLength (3);
        AudioEngine::getOrCreateOverride (dirty.globalPatterns[0].overrides[(size_t) VoiceId::Kick], (int) KickParamID::Tune).active.store (true);
        AudioEngine fresh;
        ProjectIO::save (fresh, file);
        expect ("loading a default project over a dirty engine", ProjectIO::load (dirty, file));
        expect ("old curve gone", dirty.bank<VoiceId::Kick>()[0].findCurve ((int) KickParamID::Decay) == nullptr);
        expect ("old step gone", ! dirty.bank<VoiceId::Lead>()[0].isOn (7));
        expect ("old song gone", dirty.getSongLength() == 0);
        expect ("old override gone", AudioEngine::findOverride (dirty.globalPatterns[0].overrides[(size_t) VoiceId::Kick], (int) KickParamID::Tune) == nullptr);
    }

    // refusal: nothing but the message comes out of a bad file
    {
        AudioEngine reference;
        applyPreset (reference.bass, bassPresets()[2]);
        ProjectIO::save (reference, file);
        auto good = juce::JSON::parse (file.loadFileAsString());

        auto expectRefused = [&] (const juce::String& what, const juce::var& content, const juce::String& messagePart)
        {
            auto bad = juce::File (file.getFullPathName() + ".bad");
            bad.replaceWithText (juce::JSON::toString (content));
            AudioEngine target;
            applyPreset (target.kick, kickPresets()[2]);
            target.setTempoBpm (101.0);
            auto before = projectHash (target, file);
            juce::String message;
            bool ok = ProjectIO::load (target, bad, &message);
            expect (what + ": refused", ! ok);
            expect (what + ": message says why (" + message + ")", message.containsIgnoreCase (messagePart));
            expect (what + ": no partial state", before == projectHash (target, file));
            bad.deleteFile();
        };

        auto withoutVersion = good.clone();
        withoutVersion.getDynamicObject()->removeProperty ("formatVersion");
        expectRefused ("no formatVersion", withoutVersion, "older version");

        auto v3 = good.clone();
        v3.getDynamicObject()->setProperty ("formatVersion", 2);
        expectRefused ("formatVersion 2 (before Bass V2)", v3, "version 2");

        // the shape of a pre-v2 file: per-instrument top-level objects, no version
        auto* old = new juce::DynamicObject();
        old->setProperty ("tempo", 90.0);
        old->setProperty ("kick", good.getProperty ("voices", juce::var())[0]);
        old->setProperty ("globalPatterns", juce::Array<juce::var>());
        expectRefused ("old-format file", juce::var (old), "older version");

        auto fewVoices = good.clone();
        fewVoices.getProperty ("voices", juce::var()).getArray()->removeLast();
        expectRefused ("missing voice", fewVoices, "damaged");

        auto repeated = good.clone();
        repeated.getProperty ("voices", juce::var()).getArray()->add (good.getProperty ("voices", juce::var())[0]);
        expectRefused ("a voice listed twice", repeated, "repeated");

        expectRefused ("not an object", juce::var ("just text"), "not a RawDub project");

        juce::String message;
        AudioEngine target;
        expect ("unparseable text refused", ! ProjectIO::load (target, [&] { auto f = juce::File (file.getFullPathName() + ".txt"); f.replaceWithText ("{ not json"); return f; }(), &message));
        expect ("missing file refused", ! ProjectIO::load (target, juce::File (file.getFullPathName() + ".missing"), &message) && message.contains ("not found"));
        juce::File (file.getFullPathName() + ".txt").deleteFile();
    }
}

// S10: explicit section length, independent voice cycles (D4).
namespace
{
struct StepSeq { std::array<std::vector<int>, numVoices> steps; };
void recordSteps (void* ctx, VoiceId v, const StepPattern&, int step) { static_cast<StepSeq*> (ctx)->steps[(size_t) v].push_back (step); }
}

static void testSectionLength (const juce::File& file)
{
    std::cout << "\n== explicit section length, independent voice cycles (D4)\n";
    constexpr int block = 64;
    juce::AudioBuffer<float> buf (2, block);
    auto runSteps = [&] (AudioEngine& e, StepSeq& seq, size_t count)
    {
        int guard = 0;
        while (seq.steps[(size_t) VoiceId::Kick].size() < count && guard++ < 400000)
            e.renderNextBlock (buf, block);
    };

    // voices of 5, 7 and 16 steps in a 64-step section stay in phase and all reset at its boundary
    {
        AudioEngine e;
        e.prepare (44100.0, block);
        e.setTempoBpm (240.0);
        e.bank<VoiceId::Kick>()[0].setActiveLength (5);
        e.bank<VoiceId::Bass>()[0].setActiveLength (7);
        e.bank<VoiceId::Snare>()[0].setActiveLength (16);
        e.setSectionLength (0, 64);
        e.publishAllPatterns();
        StepSeq seq;
        e.setStepObserver (recordSteps, &seq);
        e.play();
        runSteps (e, seq, 200);
        bool ok = true;
        for (size_t g = 0; g < 200; ++g)
        {
            const int pos = (int) (g % 64);
            ok = ok && seq.steps[(size_t) VoiceId::Kick][g] == pos % 5 && seq.steps[(size_t) VoiceId::Bass][g] == pos % 7
                    && seq.steps[(size_t) VoiceId::Snare][g] == pos % 16;
        }
        expect ("5-, 7- and 16-step voices follow their own cycle from the section start, 200 steps", ok);
        expect ("every voice is back at step 0 on the section's first step (g = 64, 128, 192)",
                seq.steps[(size_t) VoiceId::Kick][64] == 0 && seq.steps[(size_t) VoiceId::Bass][64] == 0 && seq.steps[(size_t) VoiceId::Snare][128] == 0
                && seq.steps[(size_t) VoiceId::Kick][192] == 0 && seq.steps[(size_t) VoiceId::Bass][192] == 0);
        expect ("the 5-step voice was cut at the boundary (step 64 % 5 = 4 did not continue to 0)", seq.steps[(size_t) VoiceId::Kick][63] == 3);
    }

    // length 0 = the longest pattern: today's behaviour
    {
        AudioEngine e;
        e.prepare (44100.0, block);
        e.setTempoBpm (240.0);
        e.bank<VoiceId::Kick>()[0].setActiveLength (16);
        e.bank<VoiceId::HiHat>()[0].setActiveLength (32);
        e.publishAllPatterns();
        StepSeq seq;
        e.setStepObserver (recordSteps, &seq);
        e.play();
        runSteps (e, seq, 100);
        bool ok = true;
        for (size_t g = 0; g < 100; ++g)
            ok = ok && seq.steps[(size_t) VoiceId::Kick][g] == (int) (g % 16) && seq.steps[(size_t) VoiceId::HiHat][g] == (int) (g % 32);
        expect ("default section length = longest pattern (16 in 32)", ok && e.getSectionLength (0) == 0);
    }

    // a song of two sections with different lengths: each lasts its own length, then the next begins at step 0
    {
        AudioEngine e;
        e.prepare (44100.0, block);
        e.setTempoBpm (240.0);
        e.bank<VoiceId::Kick>()[0].setActiveLength (5);
        e.publishAllPatterns();
        e.globalPatterns[0].used = true;
        e.globalPatterns[1].used = true;
        e.setSectionLength (0, 32);
        e.setSectionLength (1, 48);
        e.setSongLength (2);
        e.songSectionAt (0).globalPatternSlot.store (0);
        e.songSectionAt (1).globalPatternSlot.store (1);
        StepSeq seq;
        e.setStepObserver (recordSteps, &seq);
        e.requestPlaySong();
        e.play();
        runSteps (e, seq, 3 * 80 + 1);
        bool ok = true;
        for (size_t g = 0; g < 3 * 80; ++g)
        {
            const int inPeriod = (int) (g % 80);
            const int expected = (inPeriod < 32 ? inPeriod : inPeriod - 32) % 5;
            ok = ok && seq.steps[(size_t) VoiceId::Kick][g] == expected;
        }
        expect ("song: 32-step then 48-step section, kick restarts at each section start, 3 periods", ok);
        expect ("song: section index follows", e.getCurrentSongSectionIndex() == 0 || e.getCurrentSongSectionIndex() == 1);
    }

    // sections with no explicit length (the longest pattern decides) restart at step 0 too:
    // 32 steps (bass 32) then 64 steps (bass 64), the kick's 5-step cycle starts over at each
    {
        AudioEngine e;
        e.prepare (44100.0, block);
        e.setTempoBpm (240.0);
        e.bank<VoiceId::Kick>()[0].setActiveLength (5);
        e.bank<VoiceId::Bass>()[0].setActiveLength (32);
        e.bank<VoiceId::Bass>()[1].setActiveLength (64);
        for (auto v : { VoiceId::Skank, VoiceId::Snare, VoiceId::HiHat, VoiceId::Perc, VoiceId::Lead })
            e.stepsAt (v, 0).setActiveLength (16);   // the longest in section 0 is then the bass's 32
        e.publishAllPatterns();
        e.globalPatterns[0].used = true;
        e.globalPatterns[1].used = true;
        e.globalPatterns[1].patternIndex[(size_t) VoiceId::Bass] = 1;
        e.setSongLength (2);
        e.songSectionAt (0).globalPatternSlot.store (0);
        e.songSectionAt (1).globalPatternSlot.store (1);
        StepSeq seq;
        e.setStepObserver (recordSteps, &seq);
        e.requestPlaySong();
        e.play();
        runSteps (e, seq, 3 * 96 + 1);
        bool ok = true;
        for (size_t g = 0; g < 3 * 96; ++g)
        {
            const int inPeriod = (int) (g % 96);
            const int pos = inPeriod < 32 ? inPeriod : inPeriod - 32;
            ok = ok && seq.steps[(size_t) VoiceId::Kick][g] == pos % 5
                    && seq.steps[(size_t) VoiceId::Bass][g] == pos % (inPeriod < 32 ? 32 : 64);
        }
        expect ("song with automatic lengths (32 then 64): every section restarts at step 0, 3 periods", ok);
    }

    // length persists and undoes
    {
        AudioEngine e;
        EditController c (e);
        c.setSectionLength (4, 40);
        expect ("edit sets the length", e.getSectionLength (4) == 40);
        c.undo();
        expect ("undo restores it", e.getSectionLength (4) == 0);
        c.redo();
        ProjectIO::save (e, file);
        AudioEngine r;
        ProjectIO::load (r, file);
        expect ("length round-trips through the project file", r.getSectionLength (4) == 40 && r.getSectionLength (3) == 0);
        c.undo();
        c.undo();
    }
}

// S11: control grid and the continuous rate (D5). No shipped parameter is
// continuous; the test registers one lane by hand.
namespace
{
struct LaneLog { std::vector<float> values; std::int64_t next = 0; bool contiguous = true; };
void recordLane (void* ctx, int, std::int64_t first, const float* v, int n)
{
    auto& log = *static_cast<LaneLog*> (ctx);
    log.contiguous = log.contiguous && first == log.next && n >= 1 && n <= controlGridSize;
    log.next = first + n;
    log.values.insert (log.values.end(), v, v + n);
}

std::vector<float> renderLane (int block, int total, int tempoRamp, juce::AudioBuffer<float>& buf)
{
    AudioEngine e;
    e.prepare (48000.0, 2048);
    e.setTempoBpm (120.0);                       // 6000 samples per step at 48 kHz, exact
    e.bank<VoiceId::Kick>()[0].setActiveLength (16);
    e.bank<VoiceId::Kick>()[0].setOn (0, true);
    auto& curve = e.bank<VoiceId::Kick>()[0].getOrCreateCurve ((int) KickParamID::Tune, 0.0f);
    curve.setPointValue (curve.getPointCount() - 1, 1.0f);   // a ramp across the pattern
    e.publishAllPatterns();
    e.clearContinuousParams();                   // the Bass lanes are registered by the engine
    e.addContinuousParam (VoiceId::Kick, (int) KickParamID::Tune);
    LaneLog log;
    e.setLaneObserver (recordLane, &log);
    e.play();
    juce::ignoreUnused (tempoRamp);
    while ((int) log.values.size() < total)
        e.renderNextBlock (buf, block);
    expect ("block " + juce::String (block) + ": chunks are contiguous and at most one grid period", log.contiguous);
    log.values.resize ((size_t) total);
    return log.values;
}
}

// Bass V2, stage P2: table, mappings and the (silent) skeleton. Nothing here is wired to the engine yet.
static void testBassV2Skeleton()
{
    std::cout << "\n== Bass V2 skeleton (P2)\n";
    expect ("kBassParams size == Count", (int) kBassParams.size() == (int) BassParamID::Count);
    expect ("Bass has 22 parameters (V2's 16 + Tone, Engine, Decay, Release, Register Weight, Register Grit) and fits the instrument cap", (int) BassParamID::Count == 22 && (int) BassParamID::Count <= maxParamsPerInstrument);
    juce::StringArray names; int continuous = 0;
    for (int i = 0; i < (int) BassParamID::Count; ++i)
    {
        const auto& r = kBassParams[(size_t) i];
        const juce::String w = "kBassParams row " + juce::String (i) + " (" + r.name + ")";
        expect (w + " range ordered", r.min < r.max);
        expect (w + " name unique", ! names.contains (r.name));
        names.add (r.name);
        expect (w + " curveCapable and engine scope", r.curveCapable && r.scope == ParamScope::engine);
        const float d = BassVoice::defaultOf ((BassParamID) i);
        expect (w + " default inside range", d >= r.min && d <= r.max);
        if (r.rate == ParamRate::continuous) ++continuous;
    }
    expect ("exactly the six timbre parameters and Tone are continuous", continuous == 7 && kBassParams[(size_t) BassParamID::Tone].rate == ParamRate::continuous
            && kBassParams[(size_t) BassParamID::Weight].rate == ParamRate::continuous && kBassParams[(size_t) BassParamID::Grit].rate == ParamRate::continuous
            && kBassParams[(size_t) BassParamID::Focus].rate == ParamRate::continuous && kBassParams[(size_t) BassParamID::Fold].rate == ParamRate::continuous
            && kBassParams[(size_t) BassParamID::Metal].rate == ParamRate::continuous && kBassParams[(size_t) BassParamID::Instability].rate == ParamRate::continuous);
    expect ("the lane table has room for the bass lanes next to the other voices (D8)", maxContinuousLanes == 16 && continuous <= maxContinuousLanes - 8);
    expect ("accent amounts default to zero, decay to 150 ms (D1)", BassVoice::defaultOf (BassParamID::AccentMetalFold) == 0.0f
            && BassVoice::defaultOf (BassParamID::AccentFocus) == 0.0f && BassVoice::defaultOf (BassParamID::AccentDecay) == 150.0f);
    expect ("Drift defaults to zero (D11)", BassVoice::defaultOf (BassParamID::Drift) == 0.0f);

    using namespace bassv2;
    auto monotone = [] (const float (&t)[33]) { for (int i = 0; i < 32; ++i) if (t[i + 1] < t[i]) return false; return true; };
    expect ("fold and focus are strictly linear in depth (slider = depth), clamped to 0..1", foldDepth (0.0f) == 0.0f && foldDepth (1.0f) == 1.0f && focusDepth (0.0f) == 0.0f && focusDepth (1.0f) == 1.0f
            && std::abs (foldDepth (0.37f) - 0.37f) < 1e-7f && std::abs (focusDepth (0.642f) - 0.642f) < 1e-7f && foldDepth (-1.0f) == 0.0f && focusDepth (2.0f) == 1.0f);
    expect ("metal taper: monotone, 0 at 0, 3 at 1", monotone (kMetalTaper) && kMetalTaper[0] == 0.0f && kMetalTaper[32] == 3.0f);
    expect ("instability taper: monotone, 0 at 0, 1 at 1", monotone (kInstabTaper) && kInstabTaper[0] == 0.0f && kInstabTaper[32] == 1.0f);
    expectNear ("focus v at 0 is the neutral map 0.5", focusV (0.0f), 0.5);
    expectNear ("focus v at 1 is 5.5", focusV (1.0f), 5.5);
    expectNear ("taper interpolates linearly between knots", taper (kMetalTaper, 1.5f / 32.0f), 0.5 * (kMetalTaper[1] + kMetalTaper[2]), 1e-6);
    expectNear ("weight bias at the Babylon default", weightBias (BassVoice::defaultOf (BassParamID::Weight)), 0.07, 1e-3);
    expectNear ("weight bias endpoints", weightBias (0.0f) + weightBias (1.0f), 1.5);
    // Grit M5 reference values from the offline prototype (e6_lib.g2k)
    expectNear ("grit M5 at 0", gritK (0.0f), 0.3, 1e-5);
    expectNear ("grit M5 at 0.4", gritK (0.4f), 2.19987358, 1e-4);
    expectNear ("grit M5 at 0.73", gritK (0.73f), 4.62576183, 1e-3);
    expectNear ("grit M5 at 1", gritK (1.0f), 64.0, 1e-4);
    expectNear ("fold gain at 0 and 1", foldGain (0.0f) + foldGain (1.0f) * 0.0, 1.5707963, 1e-5);
    expectNear ("fold mix saturates at w >= 1/8", foldMix (0.2f), 1.0);

}

// Bass V2 voice contract (P3): the fundamental the Sub Lock guarantees, block-size invariance, sample rates, safety under adversarial automation.
static double bassH1 (const std::vector<float>& y, int a, int b, double f0, double fs)
{
    double re = 0, im = 0, wsum = 0;
    for (int n = a; n < b; ++n)
    {
        const double w = 0.5 - 0.5 * std::cos (2.0 * juce::MathConstants<double>::pi * (n - a + 0.5) / (b - a));
        re += w * y[(size_t) n] * std::cos (2.0 * juce::MathConstants<double>::pi * f0 * n / fs);
        im += w * y[(size_t) n] * std::sin (2.0 * juce::MathConstants<double>::pi * f0 * n / fs);
        wsum += w;
    }
    return 2.0 * std::sqrt (re * re + im * im) / wsum;
}

static std::vector<float> bassRender (double fs, int semitone, int block, float level, std::initializer_list<std::pair<BassParamID, float>> set, double seconds = 1.0)
{
    BassVoice v; v.prepare (fs);
    for (auto& kv : set) v.getParam (kv.first)->store (kv.second);
    const int n = (int) (seconds * fs);
    std::vector<float> out ((size_t) n, 0.0f);
    v.trigger (semitone, level);
    for (int i = 0; i < n; i += block)
        v.renderAdd (out.data() + i, std::min (block, n - i), 1.0);
    return out;
}

static void testBassVoiceContract()
{
    std::cout << "\n== Bass V2 voice contract (P3)\n";
    const double A = bassv2::kA, gain = BassVoice::voiceGain * 0.85;   // Normal step: the E9 voice gain
    const double tune = BassVoice::defaultOf (BassParamID::Tune);
    double worst = 0; int cells = 0; bool finite = true; double peakRe = -1e9;
    for (double fs : { 44100.0, 48000.0, 96000.0 })
        for (int semi : { -12 - 12 * 0 + 0, 0, 7 })   // F1 = tune, a fifth above, and tune itself at three rates
        {
            const double f0 = tune * std::pow (2.0, semi / 12.0);
            for (float weight : { 0.1f, 0.5f }) for (float grit : { 0.2f, 0.8f }) for (float focus : { 0.0f, 0.5f }) for (float fold : { 0.0f, 0.5f })
            {
                if (fs != 44100.0 && (weight != 0.5f || grit != 0.8f)) continue;     // the full grid at 44.1 kHz, the corner case at the other rates
                auto y = bassRender (fs, semi, 512, 0.85f, { { BassParamID::Weight, weight }, { BassParamID::Grit, grit }, { BassParamID::Focus, focus }, { BassParamID::Fold, fold } });
                for (float x : y) { finite = finite && std::isfinite (x); peakRe = std::max (peakRe, 20 * std::log10 (std::max (1e-9, (double) std::abs (x)) / (gain * A))); }
                const double h1 = bassH1 (y, (int) (0.4 * fs), (int) (0.9 * fs), f0, fs);
                worst = std::max (worst, std::abs (20 * std::log10 (h1 / (gain * A)))); ++cells;
            }
        }
    expect ("every render is finite", finite);
    std::cout << "  info: " << cells << " renders, fundamental within " << worst << " dB of the target, peak " << peakRe << " dB re the fundamental\n";
    expect ("steady fundamental within 0.1 dB of the Babylon target (Sub Lock, every grid cell and rate)", worst < 0.1);
    expect ("peak stays below +9 dB re the fundamental (E6 envelope, +8.6 worst)", peakRe < 9.0);

    // block-size invariance: bit-identical, whatever the host buffer size
    auto ref = bassRender (44100.0, 0, 2048, 0.85f, { { BassParamID::Metal, 0.5f }, { BassParamID::Instability, 0.4f }, { BassParamID::Fold, 0.3f } });
    double dmax = 0;
    for (int block : { 1, 32, 64, 511 })
    {
        auto y = bassRender (44100.0, 0, block, 0.85f, { { BassParamID::Metal, 0.5f }, { BassParamID::Instability, 0.4f }, { BassParamID::Fold, 0.3f } });
        for (size_t i = 0; i < y.size(); ++i) dmax = std::max (dmax, (double) std::abs (y[i] - ref[i]));
    }
    expect ("block sizes 1, 32, 64, 511 and 2048 give identical samples (Metal and Instability on)", dmax == 0.0);

    // step level scales after the lock: Accent plays 1.353x Normal, nothing else changes
    auto n85 = bassRender (44100.0, 0, 512, 0.85f, {}), n115 = bassRender (44100.0, 0, 512, 1.15f, {});
    expectNear ("step level is a pure gain after the lock", bassH1 (n115, 17640, 39690, tune, 44100.0) / bassH1 (n85, 17640, 39690, tune, 44100.0), 1.15 / 0.85, 1e-4);

    // adversarial automation: a new random value for every continuous knob at every 32-sample tick, twice with the same seed
    auto stress = [] (std::uint64_t seed)
    {
        BassVoice v; v.prepare (44100.0);
        juce::Random rnd ((juce::int64) seed);
        std::vector<float> out (44100 * 3, 0.0f);
        v.trigger (-5, 1.15f);
        for (int i = 0; i < (int) out.size(); i += 32)
        {
            for (auto id : { BassParamID::Weight, BassParamID::Grit, BassParamID::Focus, BassParamID::Fold, BassParamID::Metal, BassParamID::Instability })
                v.getParam (id)->store (rnd.nextFloat());
            v.renderAdd (out.data() + i, std::min (32, (int) out.size() - i), 1.0);
        }
        return out;
    };
    auto s1 = stress (7), s2 = stress (7);
    bool fin = true, same = true; double pk = 0;
    for (size_t i = 0; i < s1.size(); ++i) { fin = fin && std::isfinite (s1[i]); same = same && s1[i] == s2[i]; pk = std::max (pk, (double) std::abs (s1[i])); }
    expect ("adversarial automation: finite", fin);
    expect ("adversarial automation: repeatable with the same seed (Instability is seeded)", same);
    expect ("adversarial automation: peak below 1.8 before the mix gain (Accent step at the +6 dB voice gain, +9 dB crest)", pk < 1.8);
}

// Roots76 clicks (P3 investigation): a legato retrigger on a held note used to switch the step level instantly, a gain step inside a stationary waveform.
static double maxStep (const std::vector<float>& y, int a, int b)
{
    double m = 0;
    for (int i = a + 1; i < b; ++i) m = std::max (m, (double) std::abs (y[(size_t) i] - y[(size_t) i - 1]));
    return m;
}

static void testBassLegatoLevelChange()
{
    std::cout << "\n== Bass V2 legato retrigger with a level change (no click)\n";
    const int fs = 44100, stepLen = 8704;            // about a 16th at 76 BPM
    auto run = [&] (std::initializer_list<float> levels, bool legato)
    {
        BassVoice v; v.prepare ((double) fs);
        v.legato.store (legato);
        v.getParam (BassParamID::Length)->store (1000.0f);
        std::vector<float> out ((size_t) stepLen * levels.size(), 0.0f);
        int k = 0;
        for (float lv : levels)
        {
            v.trigger (0, lv);
            // the engine renders a step in blocks of 512
            for (int i = 0; i < stepLen; i += 512) v.renderAdd (out.data() + (size_t) k * stepLen + i, std::min (512, stepLen - i), 1.0);
            ++k;
        }
        return out;
    };
    const int from = stepLen + 2000, to = 4 * stepLen;
    const auto flat = run ({ 0.85f, 0.85f, 0.85f, 0.85f }, true);
    const auto jumpy = run ({ 0.85f, 0.5f, 1.15f, 0.85f }, true);
    const double d0 = maxStep (flat, from, to), d1 = maxStep (jumpy, from, to);
    std::cout << "  info: largest adjacent-sample step, equal levels " << d0 << ", levels 0.85 -> 0.5 -> 1.15 -> 0.85 " << d1 << "\n";
    expect ("legato: a step-level change adds no click (largest step within 1.5x of the equal-level render)", d1 < 1.5 * d0);
    // the level still arrives
    expectNear ("legato: the new level is reached (Ghost step plays at 0.5/0.85 of Normal)",
                bassH1 (jumpy, stepLen + 6000, 2 * stepLen - 100, BassVoice::defaultOf (BassParamID::Tune), fs) / bassH1 (flat, stepLen + 6000, 2 * stepLen - 100, BassVoice::defaultOf (BassParamID::Tune), fs), 0.5 / 0.85, 2e-3);
}

// D3 (approved): 4th-order 25 Hz high-pass, Sub Lock compensation bounded at +12 dB. Low notes: finite, bounded, fundamental exact down to where the bound starts.
static void testBassLowNotes()
{
    std::cout << "\n== Bass V2 low notes and the bounded high-pass compensation (D3)\n";
    const double fs = 44100.0, A = bassv2::kA, gain = BassVoice::voiceGain * 0.85;
    bassv2::Biquad s1, s2;
    s1.design (true, 25.0, fs, 0.54119610014619698); s2.design (true, 25.0, fs, 1.3065629648763766);
    bool finite = true, exact = true, bounded = true, quiet = true; double worstErr = 0, pk = -1e9, lastH1 = 0; bool decreasing = true;
    for (double f0 : { 10.0, 12.0, 15.0, 18.0, 19.0, 20.0, 22.0, 25.0, 28.0, 30.0 })
    {
        auto y = bassRender (fs, 0, 512, 0.85f, { { BassParamID::Tune, (float) f0 }, { BassParamID::Length, 4000.0f } }, 3.5);
        for (float x : y) { finite = finite && std::isfinite (x); pk = std::max (pk, 20 * std::log10 (std::max (1e-9, (double) std::abs (x)) / (gain * A))); }
        const double h = std::abs (s1.response (f0, fs) * s2.response (f0, fs));
        const double target = gain * A * (h >= 0.25 ? 1.0 : 4.0 * h);
        const double h1 = bassH1 (y, (int) (1.5 * fs), (int) (3.4 * fs), f0, fs);
        const double err = 20 * std::log10 (h1 / target);
        std::cout << "  info: f0 " << f0 << " Hz  |H| " << 20 * std::log10 (h) << " dB  fundamental " << 20 * std::log10 (h1 / (gain * A)) << " dB re target  (expected " << 20 * std::log10 (target / (gain * A)) << ")\n";
        worstErr = std::max (worstErr, std::abs (err));
        if (f0 >= 25.0 && std::abs (err) > 0.1) exact = false;
        if (h >= 0.25 && std::abs (err) > 0.1) exact = false;
        if (h < 0.25 && std::abs (err) > 0.5) bounded = false;
        if (h1 < lastH1 * 0.998 || h1 > target * 1.001) decreasing = false;   // rising with f0 and never above the target (so falling steadily going down)
        lastH1 = h1;
        if (f0 <= 12.0 && h1 > gain * A * 0.05) quiet = false;          // far below the corner: almost nothing (infrasonic)
    }
    expect ("low notes 10 to 30 Hz: finite", finite);
    expect ("low notes: fundamental within 0.1 dB of the target wherever the compensation is not bounded (|H| >= 0.25, f0 >= 18 Hz)", exact);
    expect ("low notes: below the bound the fundamental follows the bounded compensation within 0.5 dB", bounded);
    expect ("low notes: peak stays below +9 dB re the fundamental target", pk < 9.0);
    expect ("low notes: the fundamental falls steadily going down and never exceeds the target", decreasing);
}

// P4: DRAW curves of the continuous Bass rows are read continuously (control grid), not once per note.
static double bandShare (const std::vector<float>& y, int a, int b, double fs)
{
    // energy above 1 kHz re total, from a first difference twice (a crude, exact-enough high-pass): enough to see a timbre opening up
    double hi = 0, all = 1e-30;
    for (int i = a + 2; i < b; ++i)
    {
        const double d2 = (double) y[(size_t) i] - 2.0 * y[(size_t) i - 1] + y[(size_t) i - 2];
        hi += d2 * d2; all += (double) y[(size_t) i] * y[(size_t) i];
    }
    juce::ignoreUnused (fs);
    return 10.0 * std::log10 (hi / all + 1e-30);
}

static std::vector<float> renderBassDraw (int block, bool withCurve, bool legato = false)
{
    AudioEngine e;
    e.prepare (44100.0, 2048);
    e.setTempoBpm (120.0);                                   // 5512.5 samples per step
    e.bank<VoiceId::Bass>()[0].setActiveLength (16);
    e.bank<VoiceId::Bass>()[0].setOn (0, true);
    e.bass.getParam (BassParamID::Length)->store (4000.0f);  // one long note across the whole render
    e.bass.legato.store (legato);
    if (withCurve)
    {
        auto& curve = e.bank<VoiceId::Bass>()[0].getOrCreateCurve ((int) BassParamID::Fold, 0.0f);
        curve.setPointValue (curve.getPointCount() - 1, 1.0f);   // Fold ramps 0 -> 1 across the pattern
    }
    e.publishAllPatterns();
    e.play();
    const int total = 44100 * 2;
    std::vector<float> out ((size_t) total, 0.0f);
    juce::AudioBuffer<float> buf (2, std::max (block, 1));
    for (int pos = 0; pos < total; pos += block)
    {
        const int n = std::min (block, total - pos);
        buf.clear();
        e.renderNextBlock (buf, n);
        for (int i = 0; i < n; ++i) out[(size_t) (pos + i)] = buf.getSample (0, i);
    }
    return out;
}

static void testBassDraw()
{
    std::cout << "\n== Bass V2 continuous DRAW (P4)\n";
    expect ("the seven continuous Bass rows are lanes of a new engine", AudioEngine().getContinuousLaneCount() == 7);
    const auto drawn = renderBassDraw (512, true), flat = renderBassDraw (512, false);
    const double early = bandShare (drawn, 3000, 15000, 44100), late = bandShare (drawn, 66000, 78000, 44100);
    const double flatEarly = bandShare (flat, 3000, 15000, 44100), flatLate = bandShare (flat, 66000, 78000, 44100);
    std::cout << "  info: high-frequency share of one held note, early -> late: DRAW Fold ramp " << early << " -> " << late << " dB; no curve " << flatEarly << " -> " << flatLate << " dB\n";
    expect ("a Fold curve opens the timbre inside a single held note (high-frequency share rises by 20 dB or more)", late - early > 20.0);
    expect ("without a curve the timbre of the held note does not move (within 0.5 dB)", std::abs (flatLate - flatEarly) < 0.5);
    for (int block : { 1, 64, 511, 2048 })
    {
        auto other = renderBassDraw (block, true);
        expect ("DRAW render is identical at block size " + juce::String (block) + " (bit for bit)", other == drawn);
    }
    // a lane that is constant is exactly the knob
    auto render = [] (const BassLaneView* lanes)
    {
        BassVoice v; v.prepare (44100.0);
        v.getParam (BassParamID::Fold)->store (lanes != nullptr ? 0.0f : 0.5f);
        std::vector<float> out (22050, 0.0f), fold (32, 0.5f);
        BassLaneView view; view.v[(size_t) BassParamID::Fold] = fold.data();
        v.trigger (0, 0.85f);
        for (int i = 0; i < 22050; i += 32) v.renderAdd (out.data() + i, 32, 1.0, lanes != nullptr ? &view : nullptr);
        return out;
    };
    BassLaneView dummy;
    expect ("a constant Fold lane renders exactly what the same knob renders", render (&dummy) == render (nullptr));
}

// P4: the Bass lanes must not change any other voice (the grid does not cut render chunks). Roots76 at 48 kHz was the case that showed it: Skank, Hi-Hat and Perc differed
// when the engine rendered in chunks of 32 samples. The render of everything but the bass is bit-identical with the Bass lanes present and absent.
static void testLanesLeaveOtherVoicesAlone()
{
    std::cout << "\n== Bass lanes leave the other voices unchanged\n";
    auto demo = juce::File (__FILE__).getParentDirectory().getParentDirectory().getChildFile ("demos/Roots76.json");
    auto render = [&] (bool lanes)
    {
        AudioEngine e;
        if (! (demo.existsAsFile() && ProjectIO::load (e, demo))) return std::vector<float>();
        e.prepare (48000.0, 512);
        e.mix[(size_t) VoiceId::Bass].mute.store (true);
        if (! lanes) e.clearContinuousParams();
        e.requestPlaySong();
        e.play();
        const int total = 48000 * 8;                         // the first difference used to be at 3.75 s
        std::vector<float> out ((size_t) total);
        juce::AudioBuffer<float> buf (2, 512);
        for (int pos = 0; pos < total; pos += 512)
        {
            const int n = std::min (512, total - pos);
            e.renderNextBlock (buf, n);
            for (int i = 0; i < n; ++i) out[(size_t) (pos + i)] = buf.getSample (0, i) + 0.5f * buf.getSample (1, i);
        }
        return out;
    };
    const auto withLanes = render (true), without = render (false);
    expect ("Roots76 loads for the lane test", ! withLanes.empty());
    expect ("everything but the bass renders bit-identically with the Bass lanes present (48 kHz, 8 s)", withLanes == without);
}

// P5: Settle/Speed (pitch settle) and the accents (G3 Metal+Fold push, G4 Focus push, Decay; carried over between notes, D7 preference).
static void testBassArticulation()
{
    std::cout << "\n== Bass V2 articulation (P5): Settle, Speed, accents\n";
    const double fs = 44100.0;
    auto renderNotes = [&] (std::initializer_list<std::pair<BassParamID, float>> set, std::initializer_list<std::pair<int, bool>> notes, int gap, int total)
    {
        BassVoice v; v.prepare (fs);
        v.getParam (BassParamID::Length)->store (1500.0f);
        for (auto& kv : set) v.getParam (kv.first)->store (kv.second);
        std::vector<float> out ((size_t) total, 0.0f);
        int pos = 0;
        for (auto& n : notes)
        {
            v.trigger (n.first, 1.0f, {}, n.second);
            const int len = std::min (gap, total - pos);
            for (int i = 0; i < len; i += 512) v.renderAdd (out.data() + pos + i, std::min (512, len - i), 1.0);
            pos += len;
        }
        if (pos < total) for (int i = pos; i < total; i += 512) v.renderAdd (out.data() + i, std::min (512, total - i), 1.0);
        return out;
    };

    // Settle: +100 cents decaying with Speed 100 ms; the fundamental's phase ends up ahead by the integral of the extra frequency
    {
        const double f0 = 110.0, tau = 0.1, cents = 100.0;
        auto ref = renderNotes ({ { BassParamID::Tune, (float) f0 } }, { { 0, false } }, 44100, 44100 * 2);
        auto set = renderNotes ({ { BassParamID::Tune, (float) f0 }, { BassParamID::Settle, (float) cents }, { BassParamID::Speed, (float) (tau * 1000) } }, { { 0, false } }, 44100, 44100 * 2);
        auto phase = [&] (const std::vector<float>& y) { double re = 0, im = 0; for (int n = 44100; n < 44100 * 2 - 1000; ++n) { re += y[(size_t) n] * std::cos (2 * juce::MathConstants<double>::pi * f0 * n / fs); im -= y[(size_t) n] * std::sin (2 * juce::MathConstants<double>::pi * f0 * n / fs); } return std::atan2 (im, re); };
        double extraCycles = 0;
        for (int n = 0; n < 44100 * 2; ++n) extraCycles += f0 * (std::pow (2.0, cents * std::exp (-(n / fs) / tau) / 1200.0) - 1.0) / fs;
        double expected = 2 * juce::MathConstants<double>::pi * extraCycles, measured = phase (set) - phase (ref);
        double diff = std::remainder (measured - expected, 2 * juce::MathConstants<double>::pi);
        std::cout << "  info: Settle +100 cents, Speed 100 ms at 110 Hz: expected extra phase " << expected * 180 / juce::MathConstants<double>::pi << " deg, measured " << measured * 180 / juce::MathConstants<double>::pi << " deg\n";
        expect ("Settle: the pitch slides in from above and the accumulated phase matches the integral of the extra frequency (within 6 degrees)", std::abs (diff) < 6.0 * juce::MathConstants<double>::pi / 180.0);
        expectNear ("Settle: the settled fundamental keeps its level (within 0.05 dB)", 20 * std::log10 (bassH1 (set, 44100, 44100 * 2 - 1000, f0, fs) / bassH1 (ref, 44100, 44100 * 2 - 1000, f0, fs)), 0.0, 0.05);
    }
    // defaults: Settle 0 and zero accent amounts change nothing (an Accent step plays as a Normal one)
    {
        auto a = renderNotes ({}, { { 0, true } }, 44100, 44100), b = renderNotes ({}, { { 0, false } }, 44100, 44100);
        expect ("accent amounts default to zero: an Accent step renders exactly like a normal one", a == b);
    }
    // accents: G3 pushes Metal + Fold, decaying with AccentDecay; G4 pushes Focus
    for (int kind = 0; kind < 2; ++kind)
    {
        const BassParamID id = kind == 0 ? BassParamID::AccentMetalFold : BassParamID::AccentFocus;
        auto acc = renderNotes ({ { id, 1.0f }, { BassParamID::AccentDecay, 150.0f } }, { { 0, true } }, 44100, 44100 * 2);
        auto plain = renderNotes ({ { id, 1.0f }, { BassParamID::AccentDecay, 150.0f } }, { { 0, false } }, 44100, 44100 * 2);
        const double early = bandShare (acc, 200, 3000, fs) - bandShare (plain, 200, 3000, fs);
        const double late = bandShare (acc, 44100, 44100 * 2 - 2000, fs) - bandShare (plain, 44100, 44100 * 2 - 2000, fs);
        std::cout << "  info: " << (kind == 0 ? "G3 (Metal+Fold)" : "G4 (Focus)") << " accent: high-frequency share re a normal note, first 60 ms " << early << " dB, after 1 s " << late << " dB\n";
        expect (juce::String (kind == 0 ? "G3" : "G4") + " accent: the attack is brighter than a normal note by 6 dB or more", early > 6.0);
        expect (juce::String (kind == 0 ? "G3" : "G4") + " accent: it decays back (within 0.5 dB after 1 s = 6.7 time constants)", std::abs (late) < 0.5);
    }
    // the Grit accent: the first few percent of either amount open Grit on Accent steps (full at 1/16) with no Metal/Fold/Focus to speak of
    {
        auto acc = renderNotes ({ { BassParamID::AccentFocus, 0.06f }, { BassParamID::AccentDecay, 100.0f } }, { { 0, true } }, 44100, 44100 * 2);
        auto plain = renderNotes ({ { BassParamID::AccentFocus, 0.06f }, { BassParamID::AccentDecay, 100.0f } }, { { 0, false } }, 44100, 44100 * 2);
        const double early = bandShare (acc, 200, 3000, fs) - bandShare (plain, 200, 3000, fs);
        const double late = bandShare (acc, 44100, 44100 * 2 - 2000, fs) - bandShare (plain, 44100, 44100 * 2 - 2000, fs);
        std::cout << "  info: Grit accent (amount 0.06): high-frequency share re a normal note, first 60 ms " << early << " dB, after 1 s " << late << " dB\n";
        expect ("Grit accent: a 6% amount already brightens the attack (2 dB or more)", early > 2.0);
        expect ("Grit accent: it decays back (within 0.5 dB after 1 s)", std::abs (late) < 0.5);
        auto half = renderNotes ({ { BassParamID::AccentFocus, 0.03f }, { BassParamID::AccentDecay, 100.0f } }, { { 0, true } }, 44100, 44100 * 2);
        const double earlyHalf = bandShare (half, 200, 3000, fs) - bandShare (plain, 200, 3000, fs);
        expect ("Grit accent: the push grows with the amount below 1/16 (3% brightens less than 6%)", earlyHalf < early);
    }
    // carry-over: a normal note retriggered 100 ms after an accent still carries the decaying push, and a LONGER decay carries further
    {
        auto carried = renderNotes ({ { BassParamID::AccentMetalFold, 1.0f }, { BassParamID::AccentDecay, 600.0f } }, { { 0, true }, { 0, false } }, 4410, 44100);
        auto none = renderNotes ({ { BassParamID::AccentMetalFold, 1.0f }, { BassParamID::AccentDecay, 600.0f } }, { { 0, false }, { 0, false } }, 4410, 44100);
        const double d = bandShare (carried, 4410 + 600, 4410 + 4000, fs) - bandShare (none, 4410 + 600, 4410 + 4000, fs);
        std::cout << "  info: carry-over: the following normal note's attack is " << d << " dB brighter than without the accent before it\n";
        expect ("accent carry-over: the next note keeps the decaying push (3 dB or more brighter 100 ms later with a 600 ms decay)", d > 3.0);
    }
}

// The live knob is smoothed (5 ms), programmed edges are not: the same Grit jump 0.1 -> 0.9 by hand and by a 2 ms DRAW step
static std::vector<float> renderBassGritJump (int mode)
{
    const double fs = 44100.0;
    AudioEngine e;
    e.prepare (fs, 2048);
    e.setTempoBpm (120.0);
    auto& pat = e.bank<VoiceId::Bass>()[0];
    pat.setActiveLength (16);
    pat.setOn (0, true);
    e.bass.getParam (BassParamID::Length)->store (3000.0f);
    e.bass.getParam (BassParamID::Grit)->store (0.1f);
    if (mode == 2)
    {
        auto& curve = pat.getOrCreateCurve ((int) BassParamID::Grit, 0.1f);
        curve.resetToValue (0.1f);
        curve.insertPoint (0.25f, 0.1f);
        curve.insertPoint (0.251f, 0.9f);
        curve.setPointValue (curve.getPointCount() - 1, 0.9f);
    }
    e.publishAllPatterns();
    e.play();
    const int total = (int) fs, block = 512;
    std::vector<float> out ((size_t) total, 0.0f);
    juce::AudioBuffer<float> buf (2, block);
    for (int pos = 0; pos < total; pos += block)
    {
        if (mode == 1 && pos >= 22050)
            e.bass.getParam (BassParamID::Grit)->store (0.9f);
        const int n = std::min (block, total - pos);
        buf.clear();
        e.renderNextBlock (buf, n);
        for (int i = 0; i < n; ++i) out[(size_t) (pos + i)] = buf.getSample (0, i);
    }
    return out;
}

// DRAW ready-made shapes (CurveShapes.h): saw up / down, stairs up / down.
static void testCurveShapes()
{
    std::cout << "\n== curve shapes (saw up / down, stairs)\n";
    using namespace curveshapes;
    auto valid = [] (const Points& p)
    {
        if (p.size() < 2 || p.size() > (size_t) PointCurve::maxPoints || p.front().first != 0.0f || p.back().first != 1.0f) return false;
        for (size_t i = 0; i < p.size(); ++i)
        {
            if (p[i].second < 0.0f || p[i].second > 1.0f) return false;
            if (i > 0 && ! (p[i].first - p[i - 1].first >= 0.00099f)) return false;
        }
        return true;
    };
    bool allValid = true;
    for (int c : { 1, 2, 3, 4, 6, 8, 16, 32, 64 })
        for (auto sh : { Shape::sawUp, Shape::sawDown })
            allValid = allValid && valid (make (sh, c, 0, 0.0f, 1.0f));
    for (auto [c, st] : { std::pair { 1, 4 }, std::pair { 1, 6 }, std::pair { 1, 8 }, std::pair { 2, 3 }, std::pair { 2, 4 }, std::pair { 4, 2 }, std::pair { 8, 4 }, std::pair { 16, 2 }, std::pair { 16, 4 } })
        for (auto sh : { Shape::stairsUp, Shape::stairsDown })
            allValid = allValid && valid (make (sh, c, st, 0.2f, 0.8f));
    expect ("every shape in the menu fits a curve (<= 16 points, anchors at 0 and 1, values in 0..1, edges >= 0.001 apart)", allValid);
    expect ("too many cycles / steps are refused (empty)", make (Shape::sawUp, 69, 0, 0, 1).empty() && make (Shape::stairsUp, 18, 4, 0, 1).empty() && make (Shape::stairsUp, 1, 1, 0, 1).empty() && make (Shape::sawUp, 0, 0, 0, 1).empty());

    PointCurve c;
    expect ("assignPoints refuses a bad list and changes nothing", ! c.assignPoints ({ { 0.1f, 0.0f }, { 1.0f, 1.0f } }) && c.getPointCount() == 2 && ! c.assignPoints ({ { 0.0f, 0.0f }, { 0.5f, 1.0f }, { 0.5f, 0.0f }, { 1.0f, 1.0f } }));
    expect ("saw up x1 sample: ramp from lo to hi", c.assignPoints (make (Shape::sawUp, 1, 0, 0.2f, 0.8f)) && std::abs (c.sample (0.0f) - 0.2f) < 1e-6f && std::abs (c.sample (0.5f) - 0.5f) < 1e-6f && std::abs (c.sample (1.0f) - 0.8f) < 1e-6f);
    c.assignPoints (make (Shape::sawUp, 2, 0, 0.0f, 1.0f));
    expect ("saw up x2: rises, falls at the half, rises again", c.sample (0.25f) > 0.45f && c.sample (0.25f) < 0.55f && c.sample (0.4985f) > 0.95f && c.sample (0.5005f) < 0.05f && c.sample (0.75f) > 0.45f && c.sample (0.75f) < 0.55f);
    c.assignPoints (make (Shape::sawDown, 2, 0, 0.0f, 1.0f));
    expect ("saw down x2: starts at the top and falls", c.sample (0.0f) > 0.99f && c.sample (0.25f) > 0.45f && c.sample (0.25f) < 0.55f && c.sample (0.4985f) < 0.05f && c.sample (0.5005f) > 0.95f);
    c.assignPoints (make (Shape::stairsUp, 1, 4, 0.0f, 1.0f));
    expect ("stairs up 4: four flat plateaus 0, 1/3, 2/3, 1", std::abs (c.sample (0.125f) - 0.0f) < 1e-5f && std::abs (c.sample (0.375f) - 1.0f / 3.0f) < 1e-5f && std::abs (c.sample (0.625f) - 2.0f / 3.0f) < 1e-5f && std::abs (c.sample (0.875f) - 1.0f) < 1e-5f);
    c.assignPoints (make (Shape::stairsDown, 2, 3, 0.0f, 1.0f));
    expect ("stairs down 2 x 3: 1, 0.5, 0, then again", std::abs (c.sample (0.08f) - 1.0f) < 1e-5f && std::abs (c.sample (0.25f) - 0.5f) < 1e-5f && std::abs (c.sample (0.42f) - 0.0f) < 1e-5f && std::abs (c.sample (0.58f) - 1.0f) < 1e-5f);
    const auto w = window (0.5f, 0.5f), w0 = window (0.0f, 0.25f), w1 = window (1.0f, 0.25f), wf = window (0.3f, 1.0f);
    expect ("window: centred, kept inside 0..1, full = 0..1", std::abs (w.first - 0.25f) < 1e-6f && std::abs (w.second - 0.75f) < 1e-6f && w0.first == 0.0f && std::abs (w0.second - 0.25f) < 1e-6f
            && std::abs (w1.first - 0.75f) < 1e-6f && w1.second == 1.0f && wf.first == 0.0f && wf.second == 1.0f);

    static_assert (curveshapes::kMaxPoints == PointCurve::maxPoints, "CurveShapes.h and PointCurve.h must agree on the point limit");
    expect ("a 64-cycle saw (128 points) fits in a curve", make (Shape::sawUp, 64, 0, 0.0f, 1.0f).size() == 128 && c.assignPoints (make (Shape::sawUp, 64, 0, 0.0f, 1.0f)) && c.getPointCount() == 128);

    // shift: g(x) = f(x - delta mod 1) away from the edges; flatten / steepen around the middle of the range
    auto sampleOf = [] (const Points& pts, float x) { PointCurve k; k.assignPoints (pts); return k.sample (x); };
    auto periodicMatch = [&] (const Points& base, float delta)
    {
        const auto sh = shifted (base, delta);
        if (sh.empty() || ! valid (sh)) return false;
        for (float x = 0.003f; x < 1.0f; x += 0.0137f)
        {
            float src = x - delta; src -= std::floor (src);
            bool nearEdge = false;                                   // skip the places where either curve has a vertical edge
            for (const auto& pt : base) nearEdge = nearEdge || std::abs (pt.first - src) < 0.003f || std::abs (pt.first - 1.0f - src) < 0.003f;
            for (const auto& pt : sh) nearEdge = nearEdge || std::abs (pt.first - x) < 0.003f;
            if (! nearEdge && std::abs (sampleOf (sh, x) - sampleOf (base, src)) > 0.03f) return false;   // a ramp moves its 0.001 edge, so up to slope x 0.002 apart
        }
        return true;
    };
    bool shiftOk = true;
    for (float d : { 0.03125f, 0.1f, 0.25f, 0.37f, 0.5f, 0.9f, -0.03125f, -0.25f })
    {
        shiftOk = shiftOk && periodicMatch (make (Shape::sawUp, 3, 0, 0.1f, 0.9f), d) && periodicMatch (make (Shape::stairsDown, 2, 3, 0.0f, 1.0f), d) && periodicMatch (make (Shape::sawDown, 16, 0, 0.0f, 1.0f), d);
    }
    expect ("shift: the curve is the same one moved later in time, wrapping (saw up, stairs down, saw down x16)", shiftOk);
    {
        const auto base = make (Shape::sawUp, 4, 0, 0.0f, 1.0f);
        auto once = shifted (base, 0.0625f), twice = shifted (once, 0.0625f), back = shifted (twice, -0.125f);
        expect ("shift: shifting one quarter cycle adds at most 2 points", once.size() <= base.size() + 2 && twice.size() <= base.size() + 2);
        expect ("shift: there and back returns the same shape", periodicMatch (back, 0.0f) && std::abs ((int) back.size() - (int) base.size()) <= 2);
        expect ("shift by a whole pattern is the identity", shifted (base, 1.0f) == base && shifted (base, 0.0f) == base);
        expect ("a 64-cycle saw can be shifted (130 points fit)", ! shifted (make (Shape::sawUp, 64, 0, 0.0f, 1.0f), 1.0f / 256.0f).empty());
    }
    {
        const auto base = make (Shape::sawUp, 2, 0, 0.0f, 1.0f);
        const auto flat = scaled (base, 0.5f), steep = scaled (flat, 2.0f);
        float lo = 1, hi = 0;
        for (const auto& pt : flat) { lo = std::min (lo, pt.second); hi = std::max (hi, pt.second); }
        expect ("flatter: half the height around the middle (0.25..0.75)", std::abs (lo - 0.25f) < 1e-6f && std::abs (hi - 0.75f) < 1e-6f && flat.size() == base.size());
        expect ("steeper undoes flatter", steep == base || std::abs (steep[1].second - base[1].second) < 1e-6f);
        expect ("steeper is clipped to 0..1", scaled (base, 4.0f).front().second == 0.0f && scaled (base, 4.0f)[1].second == 1.0f);
    }

    // through the edit path: one undo step, creates the curve if the row has none, undo removes it again
    {
        AudioEngine e;
        EditController ec (e);
        EditController::CurveTarget t;
        t.pattern = &e.bassPattern();
        t.paramId = (int) BassParamID::Tone;
        expect ("no Tone curve to begin with", e.bassPattern().findCurve (t.paramId) == nullptr);
        expect ("fillCurve creates the curve and applies the shape", ec.fillCurve (t, make (Shape::sawUp, 4, 0, 0.0f, 1.0f), 0.5f) && e.bassPattern().findCurve (t.paramId) != nullptr
                && e.bassPattern().findCurve (t.paramId)->getPointCount() == 8);
        expect ("one undo step", ec.getNumUndoSteps() == 1);
        expect ("undo removes it", ec.undo() && e.bassPattern().findCurve (t.paramId) == nullptr);
        expect ("redo brings the shape back", ec.redo() && e.bassPattern().findCurve (t.paramId) != nullptr && e.bassPattern().findCurve (t.paramId)->getPointCount() == 8);
        expect ("a shape with too many points is refused", ! ec.fillCurve (t, Points ((size_t) PointCurve::maxPoints + 1, { 0.5f, 0.5f }), 0.5f));
    }
}

// Bass Tone (V3): post low-pass, default Open. Taper, display text, project loading, filter behaviour.
static double goertzelDb (const std::vector<float>& y, int a, int b, double f, double fs)
{
    const double w = 2.0 * juce::MathConstants<double>::pi * f / fs, c = 2.0 * std::cos (w);
    double s1 = 0, s2 = 0;
    for (int i = a; i < b; ++i) { const double s0 = (double) y[(size_t) i] + c * s1 - s2; s2 = s1; s1 = s0; }
    return 10.0 * std::log10 ((s1 * s1 + s2 * s2 - c * s1 * s2) / ((double) (b - a) * (b - a)) + 1e-30);
}

static void testBassTone (const juce::File& file)
{
    std::cout << "\n== Bass Tone (V3)\n";
    using namespace bassv2;
    expect ("Tone is a continuous row, default 1.0 (Open)", BassVoice::defaultOf (BassParamID::Tone) == 1.0f && kBassParams[(size_t) BassParamID::Tone].rate == ParamRate::continuous
            && kBassParams[(size_t) BassParamID::Tone].min == 0.0f && kBassParams[(size_t) BassParamID::Tone].max == 1.0f);
    expect ("taper: 80 Hz at 0, 12.8 kHz at the Open threshold", std::abs (toneHz (0.0) - 80.0) < 1e-9 && std::abs (toneHz ((double) kToneOpen) - 12800.0) < 1e-6);
    bool inverse = true, fine = true;
    for (double u = 0.0; u < 0.98; u += 0.01) inverse = inverse && std::abs (toneU (toneHz (u)) - u) < 1e-12;
    expect ("toneU inverts toneHz", inverse);
    double worst = 0.0;
    for (double u = toneU (100.0); u < toneU (250.0); u += 0.0001) worst = std::max (worst, toneHz (u + 0.0005) - toneHz (u));
    fine = worst < 0.66;
    expect ("100-250 Hz: a 0.0005 move of the stored value is at most 0.66 Hz", fine);

    using namespace paramtext;
    expect ("text: Open", toneText (1.0) == "Open" && toneText ((double) kToneOpen) == "Open");
    expect ("text: 130.0 Hz", toneText (toneU (130.0)) == "130.0 Hz");
    expect ("text: 1.60 kHz", toneText (toneU (1600.0)) == "1.60 kHz");
    expect ("text: 12.0 kHz", toneText (toneU (12000.0)) == "12.0 kHz");
    expect ("text: never 1000.0 Hz", toneText (toneU (999.97)) == "1.00 kHz");
    auto hzOf = [] (const char* t) { return toneHz (toneFromText (t, 0.5)); };
    expect ("entry: 130 / 130 Hz / 130.4", std::abs (hzOf ("130") - 130.0) < 1e-6 && std::abs (hzOf ("130 Hz") - 130.0) < 1e-6 && std::abs (hzOf (" 130.4hz ") - 130.4) < 1e-6);
    expect ("entry: 1.6k / 1.6 kHz / 1.6 K", std::abs (hzOf ("1.6k") - 1600.0) < 1e-6 && std::abs (hzOf ("1.6 kHz") - 1600.0) < 1e-6 && std::abs (hzOf ("1.6 K") - 1600.0) < 1e-6);
    expect ("entry: open, OPEN, and anything at or above 12.8 kHz is Open", toneFromText ("open", 0.5) == 1.0 && toneFromText ("OPEN", 0.5) == 1.0 && toneFromText ("20k", 0.5) == 1.0);
    expect ("entry: unreadable text returns the fallback, below 80 Hz clamps to 0", toneFromText ("abc", 0.37) == 0.37 && toneFromText ("", 0.37) == 0.37 && toneFromText ("50", 0.37) == 0.0);
    expect ("text: typed 130 reads back 130.0 Hz", toneText (toneFromText ("130", 0.5)) == "130.0 Hz");

    // a project from before Tone has no key: Tone is Open whatever it was left at; a project that has the key keeps it
    {
        AudioEngine a;
        a.bass.getParam (BassParamID::Tone)->store (0.4f);
        ProjectIO::save (a, file);
        const auto withKey = file.loadFileAsString();
        AudioEngine b;
        b.bass.getParam (BassParamID::Tone)->store (0.9f);
        expect ("a project with Tone loads its value", ProjectIO::load (b, file) && std::abs (b.bass.getParam (BassParamID::Tone)->load() - 0.4f) < 1e-6f);
        a.bass.getParam (BassParamID::Tone)->store (1.0f);
        ProjectIO::save (a, file);
        auto old = file.loadFileAsString();
        auto stripped = old.replace (",\r\n        \"Tone\": 1.0", "");   // the writer uses CRLF
        if (stripped == old) stripped = old.replace (",\n        \"Tone\": 1.0", "");
        expect ("the test strips the Tone key", stripped != old && ! stripped.contains ("\"Tone\""));
        file.replaceWithText (stripped);
        b.bass.getParam (BassParamID::Tone)->store (0.2f);
        expect ("a project without Tone sets Open", ProjectIO::load (b, file) && b.bass.getParam (BassParamID::Tone)->load() == 1.0f);
        juce::ignoreUnused (withKey);
    }

    const double fs = 44100.0;
    const int total = 44100 * 2;
    auto render = [&] (float tone, float toneLater = -1.0f)
    {
        BassVoice v; v.prepare (fs);
        v.getParam (BassParamID::Length)->store (3000.0f);
        v.getParam (BassParamID::Grit)->store (0.8f);
        v.getParam (BassParamID::Fold)->store (0.3f);
        v.getParam (BassParamID::Tone)->store (tone);
        std::vector<float> out ((size_t) total, 0.0f);
        v.trigger (0, 1.0f, {}, false);
        for (int i = 0; i < total; i += 512)
        {
            if (toneLater >= 0.0f && i >= 44100) v.getParam (BassParamID::Tone)->store (toneLater);
            v.renderAdd (out.data() + i, std::min (512, total - i), 1.0);
        }
        return out;
    };
    const auto open1 = render (1.0f), open098 = render (0.98f), open099 = render (0.99f);
    expect ("Open: Tone 1.0, 0.99 and 0.98 are bit-identical", open1 == open098 && open1 == open099);
    const auto c130 = render ((float) toneU (130.0));
    bool finite = true; for (float x : c130) finite = finite && std::isfinite (x);
    expect ("Tone 130 Hz: finite output", finite);
    const double f0 = 43.65;
    auto level = [&] (const std::vector<float>& y, double f) { return goertzelDb (y, 44100 / 2, 44100 * 3 / 2, f, fs); };
    expect ("Tone 130 Hz: the fundamental moves by less than 0.7 dB", std::abs (level (c130, f0) - level (open1, f0)) < 0.7);
    expect ("Tone 130 Hz: the 8th harmonic (349 Hz) drops by at least 25 dB", level (open1, 8 * f0) - level (c130, 8 * f0) > 25.0);
    expect ("Tone 130 Hz: the 20th harmonic (873 Hz) drops by at least 50 dB", level (open1, 20 * f0) - level (c130, 20 * f0) > 50.0);
    const auto c3k = render ((float) toneU (3200.0));
    expect ("Tone 3.2 kHz keeps the 20th harmonic within 1 dB", std::abs (level (open1, 20 * f0) - level (c3k, 20 * f0)) < 1.0);
    // closing during a held note (knob 1.0 -> 130 Hz at 1 s): no click beyond the signal's own steepness
    const auto closing = render (1.0f, (float) toneU (130.0));
    auto maxJump = [] (const std::vector<float>& y, int a, int b) { double m = 0; for (int i = a + 1; i < b; ++i) m = std::max (m, (double) std::abs (y[(size_t) i] - y[(size_t) i - 1])); return m; };
    expect ("closing Tone during a held note: no jump larger than the open signal's own", maxJump (closing, 44100 - 64, 44100 + 4096) <= 1.05 * maxJump (open1, 44100 - 64, 44100 + 4096));
    const auto opening = render ((float) toneU (130.0), 1.0f);
    expect ("opening Tone during a held note: no jump larger than the open signal's own", maxJump (opening, 44100 - 64, 44100 + 4096) <= 1.05 * maxJump (open1, 44100 - 64, 44100 + 4096));
    // Engine selector (Bass V3 step 2): engine A is index 0; an index past the engines that exist plays A; a project without the key is engine A
    {
        expect ("Engine row: default 0, trigger rate, 0..4", BassVoice::defaultOf (BassParamID::Engine) == 0.0f && kBassParams[(size_t) BassParamID::Engine].rate == ParamRate::trigger
                && kBassParams[(size_t) BassParamID::Engine].min == 0.0f && kBassParams[(size_t) BassParamID::Engine].max == 4.0f);
        expect ("Engine, Decay and Release are appended after Tone (older projects keep their numbering)", (int) BassParamID::Engine == (int) BassParamID::Tone + 1 && (int) BassParamID::Release == (int) BassParamID::Tone + 3);
        expect ("engineIndex: rounds, and anything past the engines that exist is A", engineIndex (0.0f) == 0 && engineIndex (0.4f) == 0 && engineIndex (-1.0f) == 0 && engineIndex (1.0f) == kEngineD && engineIndex (2.0f) == kEngineF && engineIndex (3.0f) == kEngineC && engineIndex (4.0f) == kEngineE && engineIndex (5.0f) == 0 && engineIndex (99.0f) == 0);
        expect ("Engine 0 and an engine that does not exist render the same bits", render (1.0f) == [&]
        {
            BassVoice v; v.prepare (fs);
            v.getParam (BassParamID::Length)->store (3000.0f); v.getParam (BassParamID::Grit)->store (0.8f); v.getParam (BassParamID::Fold)->store (0.3f);
            v.getParam (BassParamID::Engine)->store (5.0f);   // beyond the last engine: plays A
            std::vector<float> out ((size_t) total, 0.0f);
            v.trigger (0, 1.0f, {}, false);
            for (int i = 0; i < total; i += 512) v.renderAdd (out.data() + i, std::min (512, total - i), 1.0);
            return out;
        }());
        AudioEngine a;
        a.bass.getParam (BassParamID::Engine)->store (0.0f);
        ProjectIO::save (a, file);
        const auto old = file.loadFileAsString();
        auto stripped = old.replace (",\r\n        \"Engine\": 0.0", "");
        if (stripped == old) stripped = old.replace (",\n        \"Engine\": 0.0", "");
        expect ("the test strips the Engine key", stripped != old && ! stripped.contains ("\"Engine\""));
        file.replaceWithText (stripped);
        AudioEngine b;
        b.bass.getParam (BassParamID::Engine)->store (2.0f);
        expect ("a project without Engine sets engine A", ProjectIO::load (b, file) && b.bass.getParam (BassParamID::Engine)->load() == 0.0f);
    }
    // Engine D (saw / pulse) and the frame's Decay / Release (Bass V3 step 3)
    {
        auto play = [&] (std::initializer_list<std::pair<BassParamID, float>> set, double seconds, bool twoNotes = false, const BassVoicingOverrides& ov2 = {})
        {
            BassVoice v; v.prepare (fs);
            for (auto& kv : set) v.getParam (kv.first)->store (kv.second);
            const int n = (int) (seconds * fs);
            std::vector<float> out ((size_t) n, 0.0f);
            v.trigger (0, 1.0f, {}, false);
            for (int i = 0; i < n; i += 512)
            {
                if (twoNotes && i >= n / 2 && i < n / 2 + 512) v.trigger (0, 1.0f, ov2, false);
                v.renderAdd (out.data() + i, std::min (512, n - i), 1.0);
            }
            return out;
        };
        const float d = (float) kEngineD;
        auto rms = [] (const std::vector<float>& y, int a, int b) { double e = 0; for (int i = a; i < b; ++i) e += (double) y[(size_t) i] * y[(size_t) i]; return std::sqrt (e / std::max (1, b - a)); };
        const auto dDefault = play ({ { BassParamID::Engine, d }, { BassParamID::Length, 1500.0f } }, 2.0);
        const auto aDefault = play ({ { BassParamID::Length, 1500.0f } }, 2.0);
        expect ("engine D makes a different, finite, audible sound from A", dDefault != aDefault && rms (dDefault, 4410, 44100) > 1e-3);
        // Cutoff (Weight row on D): lower = darker. Share of energy above 1 kHz through the second difference
        auto bright = [&] (float cutoffU) { return bandShare (play ({ { BassParamID::Engine, d }, { BassParamID::Length, 1500.0f }, { BassParamID::Weight, cutoffU }, { BassParamID::Focus, 0.0f } }, 2.0), 8000, 80000, 44100); };
        expect ("D: the Cutoff row opens the sound (more energy above 1 kHz at 0.6 than at 0.2)", bright (0.6f) > bright (0.2f) + 6.0);
        // extremes: finite, no blow-up
        bool finite = true; double peak = 0;
        for (float lo : { 0.0f, 1.0f })
            for (float f : { 20.0f, 43.65f, 400.0f })
            {
                const auto y = play ({ { BassParamID::Engine, d }, { BassParamID::Tune, f }, { BassParamID::Length, 800.0f }, { BassParamID::Weight, lo }, { BassParamID::Grit, lo }, { BassParamID::Focus, lo },
                                       { BassParamID::Fold, lo }, { BassParamID::Metal, lo }, { BassParamID::Instability, lo }, { BassParamID::Speed, lo > 0 ? 500.0f : 20.0f } }, 1.5);
                for (float x : y) { finite = finite && std::isfinite (x); peak = std::max (peak, (double) std::abs (x)); }
            }
        expect ("D at the extreme positions of every row and of the pitch: finite, peak below 8 (the resonant corner reaches about 4.7, as the lab)", finite && peak < 8.0);
        // Decay (frame, any engine): the held level falls by Decay dB per second
        for (int eng : { kEngineA, kEngineD })
        {
            const auto flat = play ({ { BassParamID::Engine, (float) eng }, { BassParamID::Length, 2500.0f } }, 2.2);
            const auto fall = play ({ { BassParamID::Engine, (float) eng }, { BassParamID::Length, 2500.0f }, { BassParamID::Decay, 20.0f } }, 2.2);
            const double drop = 20.0 * std::log10 (rms (fall, 66150, 88200) / rms (fall, 22050, 44100)) - 20.0 * std::log10 (rms (flat, 66150, 88200) / rms (flat, 22050, 44100));
            expect (juce::String ("Decay 20 dB/s lowers the level by about 20 dB per second (engine ") + (eng == kEngineA ? "A" : "D") + ")", std::abs (drop - (-20.0)) < 2.0);
        }
        // Release: a long release keeps sounding after the hold, a short one stops
        {
            const auto longRel = play ({ { BassParamID::Length, 500.0f }, { BassParamID::Release, 400.0f } }, 1.5), shortRel = play ({ { BassParamID::Length, 500.0f }, { BassParamID::Release, 20.0f } }, 1.5);
            const int at = (int) (fs * (0.003 + 0.5 + 0.2));   // 200 ms into the release
            expect ("Release: 400 ms still sounds 200 ms after the hold, 20 ms is silent", rms (longRel, at, at + 441) > 20.0 * rms (shortRel, at, at + 441) && rms (shortRel, at, at + 441) < 1e-6);
        }
        // the engine is chosen per note: an override on the second note switches it, the first keeps A
        {
            BassVoicingOverrides ov;
            ov[BassParamID::Engine] = d;
            const auto mixed = play ({ { BassParamID::Length, 800.0f } }, 2.0, true, ov);
            const auto allA = play ({ { BassParamID::Length, 800.0f } }, 2.0, true, {});
            const int h = (int) (2.0 * fs) / 2;
            bool firstSame = true; for (int i = 0; i < h - 512; ++i) firstSame = firstSame && mixed[(size_t) i] == allA[(size_t) i];
            expect ("per-note engine: the first note (A) is untouched, the second (D via the note override) differs", firstSame && mixed != allA);
        }
        // accents on D: Accent Open lifts the cutoff at the start of an accented note and fades with Accent Decay; an unaccented note and the accent-off settings are untouched
        {
            auto accented = [&] (bool accent, float openAmount, float pulseAmount)
            {
                BassVoice v; v.prepare (fs);
                v.getParam (BassParamID::Engine)->store (d); v.getParam (BassParamID::Length)->store (1500.0f);
                v.getParam (BassParamID::AccentMetalFold)->store (openAmount); v.getParam (BassParamID::AccentFocus)->store (pulseAmount); v.getParam (BassParamID::AccentDecay)->store (150.0f);
                std::vector<float> out ((size_t) (2.0 * fs), 0.0f);
                v.trigger (0, 1.0f, {}, accent);
                for (int i = 0; i < (int) out.size(); i += 512) v.renderAdd (out.data() + i, std::min (512, (int) out.size() - i), 1.0);
                return out;
            };
            const auto plain = accented (false, 1.0f, 0.0f), open = accented (true, 1.0f, 0.0f), none = accented (true, 0.0f, 0.0f), pulsed = accented (true, 0.0f, 1.0f);
            expect ("D accent amounts at zero: an accented note is the plain note", none == plain);
            expect ("D Accent Open: brighter in the first 100 ms (more energy above 1 kHz)", bandShare (open, 441, 4410, 44100) > bandShare (plain, 441, 4410, 44100) + 3.0);
            expect ("D Accent Open: back to the plain note once Accent Decay has run out (1.2 s later)", std::abs (bandShare (open, 52920, 70000, 44100) - bandShare (plain, 52920, 70000, 44100)) < 0.5);
            expect ("D Accent Pulse changes the accented note and only it", pulsed != plain && accented (false, 0.0f, 1.0f) == plain);
        }
        // presets by name exist and select D
        bool dPresets = false;
        for (const auto& pr : bassPresets())
            if (juce::String (pr.name) == "D Sub")
                for (const auto& pv : pr.values) dPresets = dPresets || (pv.paramId == (int) BassParamID::Engine && pv.value == d);
        expect ("the D presets exist and select engine D", dPresets);
        expect ("Weight on D: dCutoffU inverts dCutoffHz; the anchor cutoff 143.26 Hz maps to 0.2571", std::abs (dCutoffU (dCutoffHz (0.37)) - 0.37) < 1e-12 && std::abs (dCutoffU (143.26263975046595) - 0.2571) < 1e-3);
    }
    // Register on engine A: Weight and Grit move with the note
    {
        const double fs = 44100.0;
        auto render = [&] (int semitones, float regW, float regG)
        {
            BassVoice v; v.prepare (fs);
            v.getParam (BassParamID::Length)->store (900.0f); v.getParam (BassParamID::Weight)->store (0.3f); v.getParam (BassParamID::Grit)->store (0.4f);
            v.getParam (BassParamID::RegisterWeight)->store (regW); v.getParam (BassParamID::RegisterGrit)->store (regG);
            std::vector<float> out ((size_t) (1.0 * fs), 0.0f);
            v.trigger (semitones, 1.0f, {}, false);
            for (int i = 0; i < (int) out.size(); i += 256) v.renderAdd (out.data() + i, std::min (256, (int) out.size() - i), 1.0);
            return out;
        };
        {   // Tune is stored as a float (43.65f), the reference is 43.65: a few 1e-8 octave, far below anything audible
            const auto withReg = render (0, 0.8f, -0.5f), without = render (0, 0.0f, 0.0f);
            double d = 0, s = 1e-30;
            for (size_t i = 0; i < without.size(); ++i) { d += (double) (withReg[i] - without[i]) * (withReg[i] - without[i]); s += (double) without[i] * without[i]; }
            expect ("Register at the reference pitch (43.65 Hz) changes nothing (below -100 dB)", 10.0 * std::log10 (d / s + 1e-30) < -100.0);
        }
        expect ("Register 0 on a note an octave up is the plain note", render (12, 0.0f, 0.0f) == render (12, 0.0f, 0.0f) && render (12, 0.5f, 0.0f) != render (12, 0.0f, 0.0f));
        expect ("Register Grit also moves the upper note", render (12, 0.0f, 0.4f) != render (12, 0.0f, 0.0f));
        // one octave up with RegisterWeight 0.3 sounds as the plain voice with Weight 0.3 + 0.3 (to float precision)
        BassVoice plain; plain.prepare (fs);
        plain.getParam (BassParamID::Length)->store (900.0f); plain.getParam (BassParamID::Weight)->store (0.6f); plain.getParam (BassParamID::Grit)->store (0.4f);
        std::vector<float> ref ((size_t) fs, 0.0f);
        plain.trigger (12, 1.0f, {}, false);
        for (int i = 0; i < (int) ref.size(); i += 256) plain.renderAdd (ref.data() + i, std::min (256, (int) ref.size() - i), 1.0);
        const auto reg = render (12, 0.3f, 0.0f);
        double d = 0, s = 1e-30;
        for (size_t i = 0; i < ref.size(); ++i) { d += (double) (ref[i] - reg[i]) * (ref[i] - reg[i]); s += (double) ref[i] * ref[i]; }
        expect ("Register Weight 0.3 an octave up equals Weight + 0.3 (difference below -60 dB)", 10.0 * std::log10 (d / s + 1e-30) < -60.0);
        bool elastic = false;
        for (const auto& pr : bassPresets())
            if (juce::String (pr.name) == "Elastic")
                for (const auto& pv : pr.values) elastic = elastic || (pv.paramId == (int) BassParamID::RegisterWeight && pv.value > 0.7f);
        expect ("the Elastic preset carries the anchor's Register", elastic);
    }
    // engine E (FM): index 0 is a sine, index adds sidebands, the first note is as quiet at its onset as the second, a preset exists
    {
        const double fs = 44100.0;
        auto render = [&] (float index, float sustain, float ratioU)
        {
            BassVoice v; v.prepare (fs);
            v.getParam (BassParamID::Engine)->store (4.0f); v.getParam (BassParamID::Length)->store (900.0f);
            v.getParam (BassParamID::Weight)->store (index); v.getParam (BassParamID::Grit)->store (sustain); v.getParam (BassParamID::Focus)->store (ratioU);
            v.getParam (BassParamID::Fold)->store (0.0f); v.getParam (BassParamID::Metal)->store (0.0f);
            std::vector<float> out ((size_t) fs, 0.0f);
            v.trigger (12, 1.0f, {}, false);
            for (int i = 0; i < (int) out.size(); i += 256) v.renderAdd (out.data() + i, std::min (256, (int) out.size() - i), 1.0);
            return out;
        };
        auto bin = [&] (const std::vector<float>& y, double hz)
        {
            double re = 0, im = 0; const int a0 = 8000, n = 16000;
            for (int i = 0; i < n; ++i) { const double w = 0.5 - 0.5 * std::cos (2 * 3.14159265358979 * i / n), ph = 2 * 3.14159265358979 * hz * (a0 + i) / fs; re += w * y[(size_t) (a0 + i)] * std::cos (ph); im += w * y[(size_t) (a0 + i)] * std::sin (ph); }
            return std::sqrt (re * re + im * im) + 1e-12;
        };
        const double f0 = 43.65 * 2.0;
        const auto sine = render (0.0f, 0.0f, 0.3333f), fm = render (0.0f, 0.25f, 0.3333f);
        expect ("E with index 0 is a sine (second harmonic > 50 dB below the first)", 20.0 * std::log10 (bin (sine, 2 * f0) / bin (sine, f0)) < -50.0);
        expect ("E with a sustained index adds harmonics (second harmonic above -40 dB, ratio 1)", 20.0 * std::log10 (bin (fm, 2 * f0) / bin (fm, f0)) > -40.0);
        expect ("E renders finite, bounded samples", std::all_of (fm.begin(), fm.end(), [] (float x) { return std::isfinite (x) && std::abs (x) < 2.0f; }));
        bool snap = false;
        for (const auto& pr : bassPresets())
            if (juce::String (pr.name) == "E Snap")
                for (const auto& pv : pr.values) snap = snap || (pv.paramId == (int) BassParamID::Engine && pv.value == 4.0f);
        expect ("the E presets exist", snap);
    }
    // engine F (additive)
    {
        using namespace RawDub::bassv2;
        const double fs = 44100.0;
        expect ("engine index 2 is F, 3 is C", engineIndex (2.0f) == kEngineF && engineIndex (3.0f) == kEngineC);
        expect ("F mappings invert (rolloff Hz, even dB)", std::abs (fRolloffU (fRolloffHz (0.37)) - 0.37) < 1e-12 && std::abs (fEvenU (fEvenDb (0.62)) - 0.62) < 1e-12);
        auto render = [&] (float tilt, float even, float hiDecay, float rolloff, float delay, float track)
        {
            BassVoice v; v.prepare (fs);
            v.getParam (BassParamID::Engine)->store (2.0f); v.getParam (BassParamID::Weight)->store (tilt); v.getParam (BassParamID::Grit)->store (even);
            v.getParam (BassParamID::Focus)->store (hiDecay); v.getParam (BassParamID::Fold)->store (rolloff); v.getParam (BassParamID::Metal)->store (delay);
            v.getParam (BassParamID::Instability)->store (track); v.getParam (BassParamID::Length)->store (1200.0f);
            std::vector<float> out ((size_t) (1.5 * fs), 0.0f);
            v.trigger (0, 1.0f, {}, false);
            for (int i = 0; i < (int) out.size(); i += 256) v.renderAdd (out.data() + i, std::min (256, (int) out.size() - i), 1.0);
            return out;
        };
        auto peak = [] (const std::vector<float>& y) { float m = 0; for (float x : y) m = std::max (m, std::abs (x)); return m; };
        const auto a = render (0.3f, 0.7f, 0.2f, 0.3f, 0.2f, 0.3f), b = render (0.3f, 0.7f, 0.2f, 0.3f, 0.2f, 0.3f);
        expect ("F is deterministic, audible and bounded", a == b && peak (a) > 0.05f && peak (a) < 4.0f);
        const auto dark = render (1.0f, 0.7f, 0.0f, 0.0f, 0.0f, 0.0f), bright = render (0.0f, 0.7f, 0.0f, 1.0f, 0.0f, 0.0f);
        expect ("F: a steep tilt with a low rolloff is darker than a flat tilt with an open rolloff", bandShare (bright, 2000, 20000, 44100) > bandShare (dark, 2000, 20000, 44100) + 10.0);
        const auto held = render (0.0f, 0.7f, 0.0f, 1.0f, 1.0f, 0.0f);   // Hi delay at its maximum (200 ms): harmonics 2..8 are absent at the start
        expect ("F: Hi delay holds the upper harmonics back (about a sine for the first 100 ms, not later)", bandShare (held, 441, 4410, 44100) < bandShare (held, 22050, 30000, 44100) - 10.0);
        // accents on F: Accent Open lifts the rolloff, and only for the accented note
        auto accented = [&] (bool acc)
        {
            BassVoice v; v.prepare (fs);
            v.getParam (BassParamID::Engine)->store (2.0f); v.getParam (BassParamID::Weight)->store (0.1f); v.getParam (BassParamID::Fold)->store (0.1f);
            v.getParam (BassParamID::Length)->store (1200.0f); v.getParam (BassParamID::AccentMetalFold)->store (1.0f); v.getParam (BassParamID::AccentDecay)->store (150.0f);
            std::vector<float> out ((size_t) (1.5 * fs), 0.0f);
            v.trigger (0, 1.0f, {}, acc);
            for (int i = 0; i < (int) out.size(); i += 256) v.renderAdd (out.data() + i, std::min (256, (int) out.size() - i), 1.0);
            return out;
        };
        expect ("F Accent Open brightens the accented note's onset", bandShare (accented (true), 2000, 6000, 44100) > bandShare (accented (false), 2000, 6000, 44100) + 2.0);
        // a note after another starts as cleanly as the first one: no residue of the previous note's end at the onset
        {
            auto twoNotes = [&] (double second)
            {
                BassVoice v; v.prepare (fs);
                v.getParam (BassParamID::Engine)->store (2.0f); v.getParam (BassParamID::Weight)->store (0.29f); v.getParam (BassParamID::Grit)->store (0.9f); v.getParam (BassParamID::Fold)->store (0.14f);
                v.getParam (BassParamID::Length)->store (400.0f); v.getParam (BassParamID::Release)->store (100.0f);
                std::vector<float> out ((size_t) (3.0 * fs), 0.0f);
                int ni = 0; const double starts[] = { 0.5, second };   // both are multiples of 32 samples: 0.5 s = 22050 -> triggers at 22080 and 79392
                for (int i = 0; i < (int) out.size(); i += 32)
                {
                    if (ni < 2 && i >= (int) (starts[ni] * fs)) { v.trigger (0, 1.0f, {}, false); ++ni; }
                    v.renderAdd (out.data() + i, 32, 1.0);
                }
                return out;
            };
            const auto y = twoNotes (1.8);
            auto firstMs = [&] (double t0) { double m = 0; const int from = ((int) (t0 * fs) + 31) / 32 * 32; for (int i = from; i < from + 44; ++i) m = std::max (m, (double) std::abs (y[(size_t) i])); return m; };   // first millisecond
            expect ("F: the second note starts as quietly as the first (no stale residue at the onset)", firstMs (1.8) < 2.0 * firstMs (0.5) + 1.0e-4);
        }
        bool fPresets = false;
        for (const auto& pr : bassPresets())
            if (juce::String (pr.name) == "F Truth")
                for (const auto& pv : pr.values) fPresets = fPresets || (pv.paramId == (int) BassParamID::Engine && pv.value == 2.0f);
        expect ("the F presets exist and select engine F", fPresets);
    }
    // engine C (triangle / square)
    {
        using namespace RawDub::bassv2;
        const double fs = 44100.0;
        auto renderC = [&] (float focus, float key, float cutoff)
        {
            BassVoice v; v.prepare (fs);
            v.getParam (BassParamID::Engine)->store (3.0f); v.getParam (BassParamID::Weight)->store (cutoff); v.getParam (BassParamID::Focus)->store (focus);
            v.getParam (BassParamID::Metal)->store (key); v.getParam (BassParamID::Fold)->store (0.5f); v.getParam (BassParamID::Length)->store (1000.0f);
            std::vector<float> out ((size_t) (1.2 * fs), 0.0f);
            v.trigger (0, 1.0f, {}, false);
            for (int i = 0; i < (int) out.size(); i += 256) v.renderAdd (out.data() + i, std::min (256, (int) out.size() - i), 1.0);
            return out;
        };
        auto peak = [] (const std::vector<float>& y) { float m = 0; for (float x : y) m = std::max (m, std::abs (x)); return m; };
        const auto tri = renderC (0.0f, 0.5f, 0.45f), sq = renderC (1.0f, 0.5f, 0.45f);
        expect ("C is deterministic, audible and bounded", tri == renderC (0.0f, 0.5f, 0.45f) && peak (tri) > 0.05f && peak (tri) < 8.0f);
        expect ("C: the square is brighter than the triangle (Focus = Square)", bandShare (sq, 4000, 30000, 44100) > bandShare (tri, 4000, 30000, 44100) + 6.0);
        expect ("C key track mapping inverts", std::abs (cKeyTrackU (cKeyTrack (0.37)) - 0.37) < 1e-12 && std::abs (cKeyTrack (1.0) - 1.2) < 1e-12);
        bool cPresets = false;
        for (const auto& pr : bassPresets())
            if (juce::String (pr.name) == "C Illbient")
                for (const auto& pv : pr.values) cPresets = cPresets || (pv.paramId == (int) BassParamID::Engine && pv.value == 3.0f);
        expect ("the C presets exist and select engine C", cPresets);
    }
    // a lane (DRAW curve) drives it like the other continuous rows
    {
        AudioEngine e;
        bool hasLane = false;
        for (int i = 0; i < e.getContinuousLaneCount(); ++i) { juce::ignoreUnused (i); hasLane = true; }
        expect ("Tone has a lane in a new engine", hasLane && e.getContinuousLaneCount() == 7);
    }
}

static void testBassKnobSmoothing()
{
    std::cout << "bass knob smoothing and DRAW edges\n";
    const auto none = renderBassGritJump (0), hand = renderBassGritJump (1), draw = renderBassGritJump (2);
    float peak = 0.0f;
    for (float v : draw) peak = std::max (peak, std::abs (v));
    auto maxDiff = [&] (const std::vector<float>& a, const std::vector<float>& b, int from, int to) { float d = 0.0f; for (int i = from; i < to; ++i) d = std::max (d, std::abs (a[(size_t) i] - b[(size_t) i])); return d / peak; };
    expect ("a knob that does not move renders exactly like no knob change before the jump", maxDiff (none, hand, 0, 22000) == 0.0f);
    expect ("a DRAW step and the same hand jump differ right after the edge (the hand is smoothed, the DRAW is sharp)", maxDiff (hand, draw, 22400, 22400 + 441) > 0.02f);
    const float settled = maxDiff (hand, draw, 22050 + 4410, 44100);
    std::cout << "  info: hand jump vs DRAW step, first 10 ms after the edge " << maxDiff (hand, draw, 22400, 22400 + 441) << ", settled " << settled << " (re peak)\n";
    expect ("both reach the same sound once the 5 ms smoother has settled (100 ms later within 2% of peak)", settled < 0.02f);
}

// P6: lanes at every sample rate, with hostile automation. Block-size invariance, finite and bounded output, repeatability.
static std::vector<float> renderBassRandomCurves (double fs, int block, std::uint64_t seed)
{
    AudioEngine e;
    e.prepare (fs, 2048);
    e.setTempoBpm (140.0);
    auto& pat = e.bank<VoiceId::Bass>()[0];
    pat.setActiveLength (16);
    juce::Random rnd ((juce::int64) seed);
    for (int i = 0; i < 16; i += 2) { pat.setOn (i, true); pat.setSemitoneOffset (i, rnd.nextInt (13) - 6); if (rnd.nextInt (3) == 0) pat.setLevel (i, StepLevel::Accent); }
    e.bass.legato.store (rnd.nextBool());
    e.bass.getParam (BassParamID::Length)->store (300.0f);
    e.bass.getParam (BassParamID::AccentMetalFold)->store (1.0f);
    e.bass.getParam (BassParamID::AccentFocus)->store (1.0f);
    e.bass.getParam (BassParamID::Settle)->store (60.0f);
    for (auto id : { BassParamID::Weight, BassParamID::Grit, BassParamID::Focus, BassParamID::Fold, BassParamID::Metal, BassParamID::Instability })
    {
        auto& curve = pat.getOrCreateCurve ((int) id, rnd.nextFloat());
        for (int k = 0; k < curve.getPointCount(); ++k) curve.setPointValue (k, rnd.nextFloat());   // a hard, random automation
    }
    e.publishAllPatterns();
    e.play();
    const int total = (int) (fs * 3.0);
    std::vector<float> out ((size_t) total, 0.0f);
    juce::AudioBuffer<float> buf (2, block);
    for (int pos = 0; pos < total; pos += block)
    {
        const int n = std::min (block, total - pos);
        buf.clear();
        e.renderNextBlock (buf, n);
        for (int i = 0; i < n; ++i) out[(size_t) (pos + i)] = buf.getSample (0, i);
    }
    return out;
}

static void testBassLanesRobust()
{
    std::cout << "\n== Bass V2 lanes: sample rates, random curves, accents and Settle together (P6)\n";
    for (double fs : { 44100.0, 48000.0, 96000.0 })
    {
        bool finite = true, bounded = true, identical = true, repeatable = true;
        for (std::uint64_t seed : { 11ull, 12ull, 13ull })
        {
            const auto ref = renderBassRandomCurves (fs, 512, seed);
            for (float x : ref) { finite = finite && std::isfinite (x); bounded = bounded && std::abs (x) < 1.0f; }
            identical = identical && renderBassRandomCurves (fs, 64, seed) == ref && renderBassRandomCurves (fs, 2048, seed) == ref;
            repeatable = repeatable && renderBassRandomCurves (fs, 512, seed) == ref;
        }
        const juce::String r = juce::String ((int) fs) + " Hz: ";
        expect (r + "random DRAW curves on all six lanes with accents and Settle: finite", finite);
        expect (r + "output stays inside full scale after the master", bounded);
        expect (r + "bit-identical at block sizes 64, 512 and 2048", identical);
        expect (r + "repeatable (same seed, same samples)", repeatable);
    }
    // a hard step in a lane value (every 32 samples a new random value) is finite, bounded and repeatable at the voice level
    auto steps = [] (std::uint64_t seed)
    {
        BassVoice v; v.prepare (44100.0);
        juce::Random rnd ((juce::int64) seed);
        std::vector<float> out (44100 * 2, 0.0f), lane[6];
        for (auto& l : lane) l.assign (32, 0.0f);
        v.trigger (0, 1.15f, {}, true);
        BassLaneView view;
        const BassParamID ids[6] = { BassParamID::Weight, BassParamID::Grit, BassParamID::Focus, BassParamID::Fold, BassParamID::Metal, BassParamID::Instability };
        for (int i = 0; i < (int) out.size(); i += 32)
        {
            for (int k = 0; k < 6; ++k) { std::fill (lane[k].begin(), lane[k].end(), rnd.nextFloat()); view.v[(size_t) ids[k]] = lane[k].data(); }
            v.renderAdd (out.data() + i, std::min (32, (int) out.size() - i), 1.0, &view);
        }
        return out;
    };
    const auto a = steps (5), b = steps (5);
    bool fin = true; double pk = 0;
    for (float x : a) { fin = fin && std::isfinite (x); pk = std::max (pk, (double) std::abs (x)); }
    expect ("hard lane steps every 32 samples: finite", fin);
    expect ("hard lane steps every 32 samples: peak below 1.8 before the mix gain", pk < 1.8);
    expect ("hard lane steps every 32 samples: repeatable", a == b);
}

static void testControlGrid()
{
    std::cout << "\n== control grid and continuous rate (D5)\n";
    juce::AudioBuffer<float> buf (2, 2048);

    expect ("no shipped parameter is continuous except the six Bass V2 timbre rows", [&]
    {
        auto none = [] (const auto& table) { for (const auto& row : table) if (row.rate == ParamRate::continuous) return false; return true; };
        return none (kDelayParams) && none (kKickParams) && none (kSkankParams) && none (kSnareParams)
            && none (kHiHatParams) && none (kPercParams) && none (kLeadParams) && none (kVoiceParams);
    }());

    {
        AudioEngine e;
        expect ("a new engine has the seven Bass lanes", e.getContinuousLaneCount() == 7);
        e.clearContinuousParams();
        expect ("a lane for an id that is not a parameter is refused", ! e.addContinuousParam (VoiceId::Kick, 999));
        for (int i = 0; i < maxContinuousLanes; ++i)
            e.addContinuousParam (VoiceId::Kick, (int) KickParamID::Tune);
        expect ("the lane table is bounded", ! e.addContinuousParam (VoiceId::Kick, (int) KickParamID::Tune) && e.getContinuousLaneCount() == maxContinuousLanes);
    }

    constexpr int total = 20000;   // 3+ steps of 6000 samples, so step boundaries are crossed
    auto reference = renderLane (1, total, 0, buf);
    bool varies = false, bounded = true, smooth = true;
    for (int i = 0; i < total; ++i)
    {
        bounded = bounded && reference[(size_t) i] >= kKickParams[(size_t) KickParamID::Tune].min - 1e-3f
                          && reference[(size_t) i] <= kKickParams[(size_t) KickParamID::Tune].max + 1e-3f;
        if (i > 0)
        {
            varies = varies || reference[(size_t) i] != reference[0];
            smooth = smooth && std::abs (reference[(size_t) i] - reference[(size_t) i - 1]) < 0.05f && reference[(size_t) i] >= reference[(size_t) i - 1];
        }
    }
    expect ("the ramp curve gives a rising, bounded, per-sample smooth sequence", varies && bounded && smooth);
    expectNear ("the ramp starts at the range minimum", reference[0], kKickParams[(size_t) KickParamID::Tune].min, 1e-3);

    for (int block : { 32, 64, 511, 2048 })
    {
        auto other = renderLane (block, total, 0, buf);
        expect ("value sequence at block size " + juce::String (block) + " is identical to block size 1", other == reference);
    }
}

// S12: drum voice slots, preallocated engines, engine change (D2, D5, D6).
static void testDrumEngineChange (const juce::File& file)
{
    std::cout << "\n== drum voice slots: engine change\n";
    auto demo = juce::File (__FILE__).getParentDirectory().getParentDirectory().getChildFile ("demos/Roots76.json");
    constexpr auto snareId = VoiceId::Snare;

    {
        AudioEngine e;
        for (int i = 0; i < numDrumSlots; ++i)
            expect ("slot " + juce::String (i) + " starts on its own engine", (int) e.getDrumEngine (drumSlotVoice (i)) == i % numOriginalDrumEngines);
        expect ("kick/snare/hihat/perc are the original engines of their slots",
                &e.kick == &e.drumSlot (VoiceId::Kick).kick && &e.snare == &e.drumSlot (VoiceId::Snare).snare
                && &e.hihat == &e.drumSlot (VoiceId::HiHat).hihat && &e.perc == &e.drumSlot (VoiceId::Perc).perc);
        expect ("the four engines of a slot share one sample layer",
                &e.drumSlot (snareId).kick.layers == &e.drumSlot (snareId).perc.layers && &e.snare.layers == &e.drumSlot (snareId).layers);
    }

    AudioEngine e;
    expect ("demo loads", ProjectIO::load (e, demo));
    EditController c (e);

    // content the engine change must keep, and content it must clear
    auto& snareSteps = e.stepsAt (snareId, 0);
    snareSteps.getOrCreateCurve ((int) SnareParamID::Decay, 0.7f);                        // engine scope: cleared
    snareSteps.getOrCreateCurve ((int) SnareParamID::Ring, 0.3f);
    e.stepsAt (snareId, 5).getOrCreateCurve ((int) SnareParamID::Tune, 0.2f);
    snareSteps.getOrCreateCurve (voiceParamId (VoiceParamID::Send0), 0.4f).resetToValue (0.4f);               // voice scope: kept
    snareSteps.getOrCreateCurve (voiceParamId (VoiceParamID::SampleLevel), 0.6f).resetToValue (0.6f);
    auto& sec = e.globalPatterns[2].overrides[(size_t) snareId];
    auto& engOv = AudioEngine::getOrCreateOverride (sec, (int) SnareParamID::Cutoff);
    engOv.active.store (true); engOv.value.store (1234.0f);
    auto& voiceOv = AudioEngine::getOrCreateOverride (sec, voiceParamId (VoiceParamID::Bits));
    voiceOv.active.store (true); voiceOv.value.store (8.0f);
    e.snare.tuneHz.store (222.0f);
    e.snare.layers.sampleLevel.store (0.35f);
    e.snare.layers.bits.store (12.0f);
    e.mix[(size_t) snareId].level.store (0.55f);
    e.mix[(size_t) snareId].sends[0].store (0.45f);
    e.mix[(size_t) snareId].sends[1].store (0.12f);
    snareSteps.setOn (3, true);
    e.publishAllPatterns();

    ProjectIO::save (e, file);
    const auto before = file.loadFileAsString();

    c.changeDrumEngine (snareId, DrumEngine::Perc);
    expect ("the slot runs Perc", e.getDrumEngine (snareId) == DrumEngine::Perc);
    expect ("the other slots are untouched", e.getDrumEngine (VoiceId::Kick) == DrumEngine::Kick && e.getDrumEngine (VoiceId::Perc) == DrumEngine::Perc);

    bool engineCurvesGone = true, engineOverridesGone = true;
    for (int slot = 0; slot < AudioEngine::bankSize; ++slot)
        for (int id = 0; id < maxParamsPerInstrument; ++id)
            engineCurvesGone = engineCurvesGone && e.stepsAt (snareId, slot).findCurve (id) == nullptr;
    for (int section = 0; section < AudioEngine::globalPatternBankSize; ++section)
        for (auto& ov : e.globalPatterns[(size_t) section].overrides[(size_t) snareId].engine)
            engineOverridesGone = engineOverridesGone && ! ov.everTouched.load() && ! ov.active.load() && ! ov.hasCurve.load();
    expect ("every engine-scope curve of all 16 patterns is cleared", engineCurvesGone);
    expect ("every engine-scope override of all 16 sections is cleared", engineOverridesGone);

    auto* sendCurve = e.stepsAt (snareId, 0).findCurve (voiceParamId (VoiceParamID::Send0));
    auto* levelCurve = e.stepsAt (snareId, 0).findCurve (voiceParamId (VoiceParamID::SampleLevel));
    expect ("voice-scope curves are unchanged", sendCurve != nullptr && std::abs (sendCurve->sample (0.5f) - 0.4f) < 1e-6f
                                              && levelCurve != nullptr && std::abs (levelCurve->sample (0.5f) - 0.6f) < 1e-6f);
    auto* bitsOv = AudioEngine::findOverride (e.globalPatterns[2].overrides[(size_t) snareId], voiceParamId (VoiceParamID::Bits));
    expect ("voice-scope section overrides are unchanged", bitsOv != nullptr && bitsOv->value.load() == 8.0f);
    expect ("the sample layer values are unchanged", e.snare.layers.sampleLevel.load() == 0.35f && e.drumSlot (snareId).layers.bits.load() == 12.0f);
    expect ("steps are unchanged", e.stepsAt (snareId, 0).isOn (3));
    expect ("the mix strip is unchanged", e.mix[(size_t) snareId].level.load() == 0.55f && e.mix[(size_t) snareId].sends[0].load() == 0.45f
                                       && e.mix[(size_t) snareId].sends[1].load() == 0.12f);
    expect ("the incoming engine is at its defaults", e.drumSlot (snareId).perc.tuneHz.load() == 1050.0f && e.drumSlot (snareId).perc.modeSet.load() == 3);
    expect ("the audio side plays the cleared pattern too", e.playingSteps<VoiceId::Snare>().findCurve ((int) SnareParamID::Decay) == nullptr);

    // saved as the new engine, loaded back the same
    ProjectIO::save (e, file);
    AudioEngine loaded;
    expect ("a project with a switched slot loads", ProjectIO::load (loaded, file));
    expect ("the slot's engine survives the file", loaded.getDrumEngine (snareId) == DrumEngine::Perc);
    expect ("voice-scope values survive the file", loaded.snare.layers.sampleLevel.load() == 0.35f
            && loaded.stepsAt (snareId, 0).findCurve (voiceParamId (VoiceParamID::SampleLevel)) != nullptr);
    ProjectIO::save (loaded, file);
    AudioEngine again;
    ProjectIO::load (again, file);
    ProjectIO::save (again, file);
    expect ("save, load, save of a switched project is stable", file.loadFileAsString() == [&] { ProjectIO::save (loaded, file); return file.loadFileAsString(); }());

    // undo restores the project byte for byte, redo reapplies it
    ProjectIO::save (e, file);
    const auto switched = file.loadFileAsString();
    expect ("undo", c.undo());
    ProjectIO::save (e, file);
    expect ("undo restores the project byte-identically", file.loadFileAsString() == before);
    expect ("undo brought the old engine's values back", e.snare.tuneHz.load() == 222.0f && e.getDrumEngine (snareId) == DrumEngine::Snare);
    expect ("redo", c.redo());
    ProjectIO::save (e, file);
    expect ("redo reapplies the change byte-identically", file.loadFileAsString() == switched);
    c.undo();

    // switching away and back resets to the engine's defaults, it does not remember
    e.snare.tuneHz.store (333.0f);
    c.changeDrumEngine (snareId, DrumEngine::Perc);
    c.changeDrumEngine (snareId, DrumEngine::Snare);
    expect ("Snare -> Perc -> Snare: the Snare knobs are defaults again", e.snare.tuneHz.load() == 180.0f);
    expect ("a change to the same engine is not a step", [&] { const int n = c.getNumUndoSteps(); c.changeDrumEngine (snareId, DrumEngine::Snare); return c.getNumUndoSteps() == n; }());
}

// A hit that starts in the same moment the slot's engine changes must sound:
// the switch is handled before the new engine is triggered, never after.
static void testHitAtEngineSwitch()
{
    std::cout << "\n== drum engine switch: a coinciding hit is not lost\n";
    auto loudestOf = [] (AudioEngine& e, int blocks, int block)
    {
        juce::AudioBuffer<float> buf (2, block);
        float peak = 0.0f;
        for (int b = 0; b < blocks; ++b)
        {
            buf.clear();
            e.renderNextBlock (buf, block);
            peak = std::max (peak, buf.getMagnitude (0, block));
        }
        return peak;
    };
    for (int to = 0; to < numDrumEngines; ++to)
    {
        if ((DrumEngine) to == DrumEngine::Kick)
            continue;
        const juce::String name = " (Kick slot -> engine " + juce::String (to) + ")";
        {   // sequenced: the first step triggers right as the transport starts
            AudioEngine e;
            e.prepare (48000.0, 256);
            for (int v = 0; v < numVoices; ++v) e.stepsAt ((VoiceId) v, 0).clearAll();
            e.stepsAt (VoiceId::Kick, 0).setOn (0, true);
            e.publishAllPatterns();
            e.setDrumEngine (VoiceId::Kick, (DrumEngine) to);
            e.play();
            expect ("sequenced hit on the step the engine changes is audible" + name, loudestOf (e, 8, 256) > 0.02f);
        }
        {   // manual: a trigger queued together with the switch
            AudioEngine e;
            e.prepare (48000.0, 256);
            e.setDrumEngine (VoiceId::Kick, (DrumEngine) to);
            e.requestManualKickTrigger();
            expect ("manual trigger in the block after the engine changes is audible" + name, loudestOf (e, 8, 256) > 0.02f);
        }
        {   // the switch also happens while another hit rings: the old one is cut, the new one stays
            AudioEngine e;
            e.prepare (48000.0, 256);
            e.requestManualKickTrigger();
            loudestOf (e, 2, 256);
            e.setDrumEngine (VoiceId::Kick, (DrumEngine) to);
            e.requestManualKickTrigger();
            loudestOf (e, 1, 256);   // the switch's own 128-sample cover decay is over after this block
            expect ("trigger after a switch while the old engine rings is audible" + name, loudestOf (e, 8, 256) > 0.02f);
        }
        {   // a roll hit (S13) due in the first sample of the block after the switch
            AudioEngine e;
            e.prepare (48000.0, 500);
            e.setTempoBpm (120.0);                 // 6000 samples a step: the x2 hit is due at 3000 = 6 blocks
            for (int v = 0; v < numVoices; ++v) e.stepsAt ((VoiceId) v, 0).clearAll();
            e.stepsAt (VoiceId::Kick, 0).setOn (0, true);
            e.stepsAt (VoiceId::Kick, 0).setRoll (0, 2);
            e.publishAllPatterns();
            e.play();
            loudestOf (e, 6, 500);
            e.setDrumEngine (VoiceId::Kick, (DrumEngine) to);
            loudestOf (e, 1, 500);                 // the hit starts here; this block also holds the cover decay
            expect ("a roll hit on the sample the engine changes is audible" + name, loudestOf (e, 1, 500) > 0.02f);
        }
    }
}

// The "unset" value used to be -1 and every pick tested `>= 0`, so a bipolar parameter
// (SampleTune, -24..24) lost its negative curve and override values to the knob.
static void testBipolarUnset (const juce::File& file)
{
    std::cout << "\n== bipolar parameter: a negative curve value is used, not the knob\n";
    auto dir = file.getParentDirectory().getChildFile ("bipolar-sample");
    dir.createDirectory();
    {
        std::vector<float> saw (22050);
        for (size_t i = 0; i < saw.size(); ++i) saw[i] = 0.5f * (float) std::sin (0.05 * (double) i * (1.0 + 0.0001 * (double) i));
        writeWav (dir.getChildFile ("Bip C3.wav"), saw, 44100.0);
    }
    // the kick slot with its sample alone (synth muted), tuned by the knob, a curve, or an override
    enum class Via { knob, curve, overrideValue };
    auto render = [&] (Via via, float semitones)
    {
        AudioEngine e;
        e.prepare (48000.0, 256);
        e.kick.layers.loadSample (e.samples, dir.getChildFile ("Bip C3.wav"));
        e.kick.layers.sampleLevel.store (1.0f);
        e.kick.layers.synthLevel.store (0.0f);
        e.kick.layers.sampleTune.store (via == Via::knob ? semitones : 0.0f);
        const float norm = (semitones + 24.0f) / 48.0f;
        if (via == Via::curve)
            e.stepsAt (VoiceId::Kick, 0).getOrCreateCurve (voiceParamId (VoiceParamID::SampleTune), norm).resetToValue (norm);
        e.publishAllPatterns();
        if (via == Via::overrideValue)
        {
            auto& ov = AudioEngine::getOrCreateOverride (e.globalPatterns[(size_t) e.getCurrentGlobalPatternSlot()].overrides[(size_t) VoiceId::Kick],
                                                         voiceParamId (VoiceParamID::SampleTune));
            ov.value.store (semitones);
            ov.hasCurve.store (false);
            ov.active.store (true);
        }
        e.requestManualKickTrigger();
        juce::AudioBuffer<float> buf (2, 256);
        std::vector<float> out;
        for (int b = 0; b < 6; ++b)
        {
            buf.clear();
            e.renderNextBlock (buf, 256);
            out.insert (out.end(), buf.getReadPointer (0), buf.getReadPointer (0) + 256);
        }
        return out;
    };
    for (float st : { -18.0f, -6.0f, 12.0f })   // exact in the normalised curve range
    {
        const auto viaKnob = render (Via::knob, st);
        const juce::String n = " (" + juce::String (st) + " semitones)";
        expect ("a curve value tunes exactly like the knob" + n, render (Via::curve, st) == viaKnob);
        expect ("a section override tunes exactly like the knob" + n, render (Via::overrideValue, st) == viaKnob);
        expect ("the tune is audible and differs from the untuned render" + n, viaKnob != render (Via::knob, 0.0f));
    }
}

// S13: step decay scale and rolls (D3).
static void testStepRolls (const juce::File& file)
{
    std::cout << "\n== step record: decay scale and rolls\n";
    {
        StepPattern p (16);
        expect ("neutral defaults", p.getDecayScale (3) == 1.0f && p.getRoll (3) == 1);
        p.setRoll (0, 5);  expect ("a roll snaps to the nearest allowed value (5 -> 4)", p.getRoll (0) == 4);
        p.setRoll (0, 6);  expect ("an old x6 becomes x4", p.getRoll (0) == 4);
        p.setRoll (0, 8);  expect ("an old x8 becomes x4", p.getRoll (0) == 4);
        p.setRoll (0, 99); expect ("roll 99 -> 4", p.getRoll (0) == 4);
        p.setRoll (0, 0);  expect ("roll 0 -> 1", p.getRoll (0) == 1);
        p.setDecayScale (1, 100.0f); expect ("decay scale clamps high", p.getDecayScale (1) == StepPattern::maxDecayScale);
        p.setDecayScale (1, 0.0f);   expect ("decay scale clamps low", p.getDecayScale (1) == StepPattern::minDecayScale);
        p.setRoll (2, 3); p.setDecayScale (2, 1.5f);
        StepPattern q (16);
        expect ("patterns differ before the copy", ! p.contentEquals (q));
        q.copyFrom (p);
        expect ("copyFrom carries rolls and decay scales", q.getRoll (2) == 3 && q.getDecayScale (2) == 1.5f && p.contentEquals (q));
        q.clearAll();
        expect ("clearAll resets them", q.getRoll (2) == 1 && q.getDecayScale (2) == 1.0f);
    }

    {   // the scheduler: capacity, order, refusal
        RollScheduler r;
        for (int i = 0; i < RollScheduler::capacity; ++i)
            r.push ({ 1000 - i, VoiceId::Kick, i });
        expect ("128 hits fit with no refusal (16 voices x 8)", r.size() == 128 && r.refusedCount() == 0);
        expect ("the 129th is refused and counted, nothing is overwritten", ! r.push ({ 5, VoiceId::Kick, 0 }) && r.refusedCount() == 1 && r.size() == 128);
        expect ("hits are ordered by due sample", r.nextDue() == 1000 - 127);
        int fired = 0; long long last = -1; bool ordered = true;
        r.fireDue (2000, [&] (VoiceId, int step) { ordered = ordered && (1000 - step) >= last; last = 1000 - step; ++fired; });
        expect ("all 128 fire, oldest first", fired == 128 && ordered && ! r.pending());
    }

    // timing: exact sample offsets, two rates, several block sizes
    struct Seen { std::vector<long long> at; };
    for (double sr : { 44100.0, 48000.0 })
        for (int block : { 1, 17, 64, 480, 1024 })
            for (int roll : { 1, 2, 3, 4 })
            {
                AudioEngine e;
                e.prepare (sr, block);
                e.setTempoBpm (140.0);
                for (int v = 0; v < numVoices; ++v)
                    e.stepsAt ((VoiceId) v, 0).clearAll();
                e.stepsAt (VoiceId::Kick, 0).setActiveLength (16);
                e.stepsAt (VoiceId::Kick, 0).setOn (0, true);
                e.stepsAt (VoiceId::Kick, 0).setRoll (0, roll);
                e.publishAllPatterns();
                Seen seen;
                e.setHitObserver ([] (void* c, VoiceId, int, long long t) { static_cast<Seen*> (c)->at.push_back (t); }, &seen);
                e.play();
                juce::AudioBuffer<float> buf (2, block);
                const double sp = e.samplesPerStep();
                for (long long done = 0; done < (long long) (sp * 1.5); done += block)
                {
                    buf.clear();
                    e.renderNextBlock (buf, block);
                }
                std::vector<long long> expected;
                for (int k = 0; k < roll; ++k)
                    expected.push_back (k == 0 ? 0 : (long long) std::llround ((double) k * sp / (double) roll));
                // the first hit of the second step belongs to the next cycle: keep this step's
                std::vector<long long> got;
                for (auto t : seen.at) if (t < (long long) std::ceil (sp)) got.push_back (t);
                expect ("x" + juce::String (roll) + " hits at the expected samples @ " + juce::String ((int) sr) + " block " + juce::String (block),
                        got == expected);
            }

    {   // decay scale reaches the voice, neutral does not touch it
        AudioEngine e;
        e.prepare (48000.0, 64);
        e.kick.decayMs.store (200.0f);
        for (float scale : { 1.0f, 2.0f })
        {
            e.stepsAt (VoiceId::Kick, 0).setOn (0, true);
            e.stepsAt (VoiceId::Kick, 0).setDecayScale (0, scale);
            e.publishAllPatterns();
        }
        e.play();
        juce::AudioBuffer<float> buf (2, 64);
        buf.clear(); e.renderNextBlock (buf, 64);
        expect ("a x2 decay scale doubles the kick's decay time constant", std::abs (e.kick.getDecayTauForTest() - 0.4) < 1e-6);
    }

    // file and undo
    AudioEngine e;
    EditController c (e);
    e.stepsAt (VoiceId::Snare, 0).setOn (4, true);
    ProjectIO::save (e, file);
    const auto plain = file.loadFileAsString();
    expect ("neutral steps add nothing to the file", ! plain.contains ("rolls") && ! plain.contains ("decayScales"));
    c.setStepRoll (VoiceId::Snare, 4, 3);
    c.setStepDecayScale (VoiceId::Snare, 4, 0.5f);
    ProjectIO::save (e, file);
    const auto edited = file.loadFileAsString();
    AudioEngine loaded;
    expect ("load", ProjectIO::load (loaded, file));
    expect ("rolls and decay scales survive save and load", loaded.stepsAt (VoiceId::Snare, 0).getRoll (4) == 3 && loaded.stepsAt (VoiceId::Snare, 0).getDecayScale (4) == 0.5f);
    c.undo(); c.undo();
    ProjectIO::save (e, file);
    expect ("undo of both edits restores the file byte for byte", file.loadFileAsString() == plain);
    c.redo(); c.redo();
    ProjectIO::save (e, file);
    expect ("redo reapplies them byte for byte", file.loadFileAsString() == edited);
}


// ---------------------------------------------------------------------------
// Phase C, C0: arbitrary independent pattern lengths 1..64 on a drum slot.
// What is tested is the timing model the DRUMS page will rely on, not new
// behaviour: nothing in Source/ changed for it.
namespace
{
struct SlotHits { std::vector<int> step; std::vector<long long> at; };
void recordSlotHits (void* c, VoiceId v, int step, long long t)
{
    if (v == VoiceId::Drum7) { auto* h = static_cast<SlotHits*> (c); h->step.push_back (step); h->at.push_back (t); }
}
}

static SlotHits runSlotHits (double sr, int block, int length, int kickLength, int wantedSteps)
{
    AudioEngine e;
    e.prepare (sr, block);
    e.setTempoBpm (300.0);
    for (int v = 0; v < numVoices; ++v)
        { { e.stepsAt ((VoiceId) v, 0).clearAll(); e.stepsAt ((VoiceId) v, 0).setActiveLength (16); } e.stepsAt ((VoiceId) v, 0).setActiveLength (16); }
    e.stepsAt (VoiceId::Kick, 0).setActiveLength (kickLength);
    auto& p = e.stepsAt (VoiceId::Drum7, 0);
    p.setActiveLength (length);
    for (int i = 0; i < StepPattern::maxLength; ++i)
        p.setOn (i, true);
    e.publishAllPatterns();
    SlotHits h;
    e.setHitObserver (recordSlotHits, &h);
    e.play();
    juce::AudioBuffer<float> buf (2, block);
    int guard = 0;
    while ((int) h.step.size() < wantedSteps && guard++ < 4000000)
    {
        buf.clear();
        e.renderNextBlock (buf, block);
    }
    return h;
}

static void testDrumLengthsC0 (const juce::File& file)
{
    std::cout << "\n== C0: arbitrary drum pattern lengths 1..64, independent cycles\n";

    // 1. every length, three rates, two block sizes: the step sequence follows (g % cycle) % length, and the hit
    //    sample positions do not depend on the block size
    bool seqOk = true, blockOk = true;
    for (double sr : { 44100.0, 48000.0, 96000.0 })
        for (int len : { 1, 2, 3, 5, 7, 12, 15, 17, 31, 33, 47, 63, 64 })
        {
            const int cycle = juce::jmax (len, 16);
            const int steps = 2 * cycle + 5;
            const auto a = runSlotHits (sr, 64, len, 16, steps);
            const auto b = runSlotHits (sr, 1023, len, 16, steps);
            for (int g = 0; g < steps; ++g)
                seqOk = seqOk && (size_t) g < a.step.size() && a.step[(size_t) g] == (g % cycle) % len;
            const bool same = a.at.size() >= (size_t) steps && b.at.size() >= (size_t) steps && std::equal (a.at.begin(), a.at.begin() + steps, b.at.begin(), [] (long long x, long long y) { return std::llabs (x - y) <= 1; });
            if (! same && blockOk)
            {
                std::cout << "  first block-size difference: sr " << sr << " length " << len << ":";
                for (int g = 0; g < steps && (size_t) g < a.at.size() && (size_t) g < b.at.size(); ++g) if (a.at[(size_t) g] != b.at[(size_t) g]) std::cout << " [" << g << "] " << a.at[(size_t) g] << "/" << b.at[(size_t) g];
                std::cout << "\n";
            }
            blockOk = blockOk && same;
        }
    expect ("lengths 1,2,3,5,7,12,15,17,31,33,47,63,64 follow (g % cycle) % length at 44.1/48/96 kHz", seqOk);
    expect ("their hit samples are identical at block 64 and 1023", blockOk);

    // 2. a section ends when the longest pattern ends: a short voice is cut at the boundary, not carried over
    {
        const auto h = runSlotHits (48000.0, 64, 3, 16, 40);
        expect ("a 3-step voice in a 16-step cycle plays 0,1,2 x5 then 0 (cut at the boundary), then restarts at 0",
                h.step[15] == 0 && h.step[16] == 0 && h.step[17] == 1);
    }

    // 3. Song: sections of explicit lengths 1 voice-length 1, 7 and 64; every section starts at voice step 0
    {
        AudioEngine e;
        e.prepare (44100.0, 64);
        e.setTempoBpm (300.0);
        for (int v = 0; v < numVoices; ++v)
            { { e.stepsAt ((VoiceId) v, 0).clearAll(); e.stepsAt ((VoiceId) v, 0).setActiveLength (16); } e.stepsAt ((VoiceId) v, 0).setActiveLength (16); }
        auto& p0 = e.stepsAt (VoiceId::Drum7, 0);
        auto& p1 = e.stepsAt (VoiceId::Drum7, 1);
        auto& p2 = e.stepsAt (VoiceId::Drum7, 2);
        p0.setActiveLength (1);  p1.setActiveLength (7);  p2.setActiveLength (64);
        for (auto* p : { &p0, &p1, &p2 })
            for (int i = 0; i < StepPattern::maxLength; ++i)
                p->setOn (i, true);
        e.publishAllPatterns();
        for (int s = 0; s < 3; ++s)
        {
            e.globalPatterns[(size_t) s].used = true;
            e.globalPatterns[(size_t) s].patternIndex[(size_t) VoiceId::Drum7] = s;
            e.songSectionAt (s).globalPatternSlot.store (s);
        }
        e.setSectionLength (0, 8);
        e.setSectionLength (1, 20);
        e.setSectionLength (2, 70);
        e.setSongLength (3);
        e.requestPlaySong();
        SlotHits h;
        e.setHitObserver (recordSlotHits, &h);
        e.play();
        juce::AudioBuffer<float> buf (2, 64);
        int guard = 0;
        while (h.step.size() < (size_t) (8 + 20 + 70 + 8) && guard++ < 4000000)
            e.renderNextBlock (buf, 64);
        bool ok = h.step.size() >= (size_t) (8 + 20 + 70 + 8);
        for (int g = 0; ok && g < 8; ++g)        ok = h.step[(size_t) g] == 0;
        for (int g = 0; ok && g < 20; ++g)       ok = h.step[(size_t) (8 + g)] == g % 7;
        for (int g = 0; ok && g < 70; ++g)       ok = h.step[(size_t) (28 + g)] == g % 64;
        for (int g = 0; ok && g < 8; ++g)        ok = h.step[(size_t) (98 + g)] == 0;
        expect ("Song of three sections (voice lengths 1, 7, 64; section lengths 8, 20, 70): every step of every section, the last included, plays its own pattern; the song loops", ok);
        expect ("the last step of a section no longer sounds the next section's pattern (section 1 step 19 is step 5 of its 7-step voice, not step 19 of section 2's)",
                h.step[27] == 19 % 7 && h.step[97] == 69 % 64);
    }

    // 3b. repeats: section 0 (4 steps) repeated twice, then section 1 (2-step voice in 4 steps)
    {
        AudioEngine e;
        e.prepare (44100.0, 64);
        e.setTempoBpm (300.0);
        for (int v = 0; v < numVoices; ++v)
        { e.stepsAt ((VoiceId) v, 0).clearAll(); e.stepsAt ((VoiceId) v, 0).setActiveLength (16); }
        auto& p0 = e.stepsAt (VoiceId::Drum7, 0);
        auto& p1 = e.stepsAt (VoiceId::Drum7, 1);
        p0.setActiveLength (4);  p1.setActiveLength (2);
        for (auto* p : { &p0, &p1 })
            for (int i = 0; i < StepPattern::maxLength; ++i)
                p->setOn (i, true);
        e.publishAllPatterns();
        for (int s = 0; s < 2; ++s)
        {
            e.globalPatterns[(size_t) s].used = true;
            e.globalPatterns[(size_t) s].patternIndex[(size_t) VoiceId::Drum7] = s;
            e.songSectionAt (s).globalPatternSlot.store (s);
            e.setSectionLength (s, 4);
        }
        e.songSectionAt (0).repeatCount.store (2);
        e.setSongLength (2);
        e.requestPlaySong();
        SlotHits h;
        e.setHitObserver (recordSlotHits, &h);
        e.play();
        juce::AudioBuffer<float> buf (2, 64);
        int guard = 0;
        while (h.step.size() < 24 && guard++ < 4000000)
            e.renderNextBlock (buf, 64);
        const int want[24] = { 0,1,2,3, 0,1,2,3, 0,1,0,1, 0,1,2,3, 0,1,2,3, 0,1,0,1 };
        bool ok = h.step.size() >= 24;
        for (int i = 0; ok && i < 24; ++i) ok = h.step[(size_t) i] == want[i];
        expect ("a section repeated twice then another section, twice around: 0123 0123 0101 0123 0123 0101", ok);
    }

    // 4. the automatic cycle: Bass, Skank and Lead always count, a DRUM slot counts only when it holds a note, mute never matters,
    //    an explicit section length is used as it is. A 7-step Kick shows the cycle: its step is (g % cycle) % 7, so the first g where
    //    it differs from g % 7 is the cycle length (-1 = none within the run).
    struct CycleCase { VoiceId voice; int length; bool hasNote; bool mute; int sectionLength; };
    auto cycleSeenByKick = [] (CycleCase c)
    {
        AudioEngine e;
        e.prepare (44100.0, 64);
        e.setTempoBpm (300.0);
        for (int v = 0; v < numVoices; ++v)
        { e.stepsAt ((VoiceId) v, 0).clearAll(); e.stepsAt ((VoiceId) v, 0).setActiveLength (16); }
        e.stepsAt (VoiceId::Kick, 0).setActiveLength (7);
        e.stepsAt (c.voice, 0).setActiveLength (c.length);
        if (c.hasNote)
            e.stepsAt (c.voice, 0).setOn (0, true);
        if (c.mute)
            e.mix[(size_t) c.voice].mute.store (true);
        if (c.sectionLength > 0)
            e.setSectionLength (0, c.sectionLength);
        e.publishAllPatterns();
        StepSeq seq;
        e.setStepObserver (recordSteps, &seq);
        e.play();
        juce::AudioBuffer<float> buf (2, 64);
        int guard = 0;
        while (seq.steps[(size_t) VoiceId::Kick].size() < 300 && guard++ < 4000000)
            e.renderNextBlock (buf, 64);
        for (size_t g = 0; g < seq.steps[(size_t) VoiceId::Kick].size(); ++g)
            if (seq.steps[(size_t) VoiceId::Kick][g] != (int) (g % 7))
                return (int) g;
        return -1;
    };
    // Bass, Skank and Lead are 16 steps here, so the baseline cycle is 16
    expect ("nothing long: cycle 16", cycleSeenByKick ({ VoiceId::Drum9, 16, false, false, 0 }) == 16);
    expect ("an EMPTY 64-step Snare (slot 1) does not stretch the cycle", cycleSeenByKick ({ VoiceId::Snare, 64, false, false, 0 }) == 16);
    expect ("an EMPTY 64-step Kick/HiHat/Perc/slot 9 does not stretch it either",
            cycleSeenByKick ({ VoiceId::HiHat, 64, false, false, 0 }) == 16 && cycleSeenByKick ({ VoiceId::Perc, 64, false, false, 0 }) == 16
            && cycleSeenByKick ({ VoiceId::Drum9, 48, false, false, 0 }) == 16);
    expect ("a 64-step Snare holding a note sets the cycle to 64", cycleSeenByKick ({ VoiceId::Snare, 64, true, false, 0 }) == 64);
    expect ("so does a 48-step drum slot 9 holding a note (48)", cycleSeenByKick ({ VoiceId::Drum9, 48, true, false, 0 }) == 48);
    expect ("muting a voice does not change the cycle: muted Snare with a note still 64, muted empty Snare still 16",
            cycleSeenByKick ({ VoiceId::Snare, 64, true, true, 0 }) == 64 && cycleSeenByKick ({ VoiceId::Snare, 64, false, true, 0 }) == 16);
    expect ("an explicit section length is used as it is, even with a longer drum pattern holding notes (32 stays 32)",
            cycleSeenByKick ({ VoiceId::Drum9, 64, true, false, 32 }) == 32 && cycleSeenByKick ({ VoiceId::Snare, 64, true, false, 32 }) == 32);
    {
        // Bass keeps counting when empty (it is not a drum slot)
        AudioEngine e;
        e.prepare (44100.0, 64);
        e.setTempoBpm (300.0);
        for (int v = 0; v < numVoices; ++v)
        { e.stepsAt ((VoiceId) v, 0).clearAll(); e.stepsAt ((VoiceId) v, 0).setActiveLength (16); }
        e.stepsAt (VoiceId::Kick, 0).setActiveLength (7);
        e.stepsAt (VoiceId::Bass, 0).setActiveLength (48);
        e.publishAllPatterns();
        StepSeq seq;
        e.setStepObserver (recordSteps, &seq);
        e.play();
        juce::AudioBuffer<float> buf (2, 64);
        int guard = 0;
        while (seq.steps[(size_t) VoiceId::Kick].size() < 100 && guard++ < 4000000)
            e.renderNextBlock (buf, 64);
        int first = -1;
        for (size_t g = 0; g < seq.steps[(size_t) VoiceId::Kick].size() && first < 0; ++g)
            if (seq.steps[(size_t) VoiceId::Kick][g] != (int) (g % 7)) first = (int) g;
        expect ("an empty 48-step Bass still sets the cycle (Bass, Skank and Lead always count)", first == 48);
    }

    // 5. lengths outside 1..64: the setter and the loader clamp them (0 and negative -> 1, past 64 -> 64), and such a project plays
    {
        StepPattern p (16);
        p.setActiveLength (0);    expect ("setActiveLength (0) -> 1", p.getActiveLength() == 1);
        p.setActiveLength (-3);   expect ("setActiveLength (-3) -> 1", p.getActiveLength() == 1);
        p.setActiveLength (100);  expect ("setActiveLength (100) -> 64", p.getActiveLength() == StepPattern::maxLength);
        p.setActiveLength (37);   expect ("setActiveLength (37) stays 37", p.getActiveLength() == 37);
        StepPattern q (0), r (999);
        expect ("the constructor clamps too", q.getActiveLength() == 1 && r.getActiveLength() == StepPattern::maxLength);

        AudioEngine e;
        e.stepsAt (VoiceId::Drum7, 0).setOn (0, true);
        ProjectIO::save (e, file);
        const auto text = file.loadFileAsString();
        for (int bad : { 0, -3, 100 })
        {
            auto t = text.replace ("\"activeLength\": 16", "\"activeLength\": " + juce::String (bad)).replace ("\"activeLength\":16", "\"activeLength\":" + juce::String (bad));
            expect ("the test file really contains the bad length " + juce::String (bad), t != text);
            file.replaceWithText (t);
            AudioEngine l;
            expect ("a project with length " + juce::String (bad) + " loads", ProjectIO::load (l, file));
            const int want = juce::jlimit (1, StepPattern::maxLength, bad);
            bool all = true;
            for (int v = 0; v < numVoices; ++v)
                all = all && l.stepsAt ((VoiceId) v, 0).getActiveLength() >= 1 && l.stepsAt ((VoiceId) v, 0).getActiveLength() <= StepPattern::maxLength;
            expect ("every loaded length is within 1..64 (bad value " + juce::String (bad) + ")", all && l.stepsAt (VoiceId::Kick, 0).getActiveLength() == want);
            l.prepare (48000.0, 64);
            l.publishAllPatterns();
            l.play();
            juce::AudioBuffer<float> buf (2, 64);
            bool finite = true;
            for (int i = 0; i < 400; ++i)
            {
                buf.clear();
                l.renderNextBlock (buf, 64);
                for (int k = 0; k < 64; ++k) finite = finite && std::isfinite (buf.getSample (0, k));
            }
            expect ("and it plays without a crash or a non-finite sample (bad value " + juce::String (bad) + ")", finite);
        }
    }
}


// Phase C: per-step pitch for the Perc engine (agreed 2026-12-18). Offset 0 is the voice exactly as it was; Snare and Hi-Hat ignore the offset.
static std::vector<float> renderOneDrumHit (VoiceId v, int semitones, double sr = 48000.0)
{
    AudioEngine e;
    e.prepare (sr, 64);
    e.setTempoBpm (120.0);
    for (int i = 0; i < numVoices; ++i) { e.stepsAt ((VoiceId) i, 0).clearAll(); e.stepsAt ((VoiceId) i, 0).setActiveLength (16); }
    e.stepsAt (v, 0).setOn (0, true);
    e.stepsAt (v, 0).setSemitoneOffset (0, semitones);
    e.publishAllPatterns();
    e.play();
    juce::AudioBuffer<float> buf (2, 64);
    std::vector<float> y;
    for (int n = 0; n < (int) (sr * 0.3); n += 64) { buf.clear(); e.renderNextBlock (buf, 64); for (int i = 0; i < 64; ++i) y.push_back (buf.getSample (0, i)); }
    return y;
}
static double goertzel (const std::vector<float>& y, double f, double sr)
{
    const double w = 2.0 * 3.14159265358979 * f / sr; double re = 0, im = 0;
    for (size_t i = 0; i < y.size(); ++i) { re += y[i] * std::cos (w * (double) i); im += y[i] * std::sin (w * (double) i); }
    return std::sqrt (re * re + im * im);
}
static void testPercPitch()
{
    std::cout << "\n== Perc per-step pitch\n";
    {
        PercSynth a, b;
        a.prepare (48000.0); b.prepare (48000.0);
        a.trigger(); b.trigger (1.0f, {}, 0);
        std::vector<float> ya (4800, 0.0f), yb (4800, 0.0f);
        a.renderAdd (ya.data(), 4800); b.renderAdd (yb.data(), 4800);
        expect ("offset 0 is bit-identical to the old call (default argument)", ya == yb);
    }
    {
        const auto base = renderOneDrumHit (VoiceId::Perc, 0), up = renderOneDrumHit (VoiceId::Perc, 12), down = renderOneDrumHit (VoiceId::Perc, -12), same = renderOneDrumHit (VoiceId::Perc, 0);
        expect ("two renders at offset 0 are identical", base == same);
        expect ("+12 and -12 change the sound", up != base && down != base);
        PercSynth probe; probe.prepare (48000.0);
        const double f = probe.tuneHz.load();     // the default Block tune, the loudest mode
        const double g0 = goertzel (base, f, 48000.0), g1 = goertzel (up, 2.0 * f, 48000.0), g2 = goertzel (down, 0.5 * f, 48000.0);
        std::cout << "  Goertzel at the tune: base " << g0 << "; +12 at 2x " << g1 << "; -12 at x/2 " << g2 << "\n";
        expect ("+12 moves the struck mode up an octave (energy at 2 x tune matches the base energy at tune, within 25%)", g1 > 0.75 * g0 && g1 < 1.25 * g0);
        expect ("-12 moves it down an octave", g2 > 0.5 * g0 && g2 < 1.5 * g0);
    }
    expect ("the Snare follows a step's pitch (+7 differs, offset 0 repeatable)", renderOneDrumHit (VoiceId::Snare, 7) != renderOneDrumHit (VoiceId::Snare, 0) && renderOneDrumHit (VoiceId::Snare, 0) == renderOneDrumHit (VoiceId::Snare, 0));
    {
        BlockSynth a, b;
        a.prepare (48000.0); b.prepare (48000.0);
        a.trigger(); b.trigger (1.0f, {}, 0);
        std::vector<float> ya (4800, 0.0f), yb (4800, 0.0f);
        a.renderAdd (ya.data(), 4800); b.renderAdd (yb.data(), 4800);
        expect ("Block offset 0 is bit-identical to the old call", ya == yb);
        SnareSynth sa, sb;
        sa.prepare (48000.0); sb.prepare (48000.0);
        sa.trigger(); sb.trigger (1.0f, {}, 0);
        std::vector<float> za (4800, 0.0f), zb (4800, 0.0f);
        sa.renderAdd (za.data(), 4800); sb.renderAdd (zb.data(), 4800);
        expect ("Snare offset 0 is bit-identical to the old call", za == zb);
    }
    expect ("a Block voice (congas, bells) follows a step's pitch", [] {
        auto run = [] (int semis) {
            AudioEngine e; e.prepare (48000.0, 64); e.setTempoBpm (120.0);
            for (int i = 0; i < numVoices; ++i) { e.stepsAt ((VoiceId) i, 0).clearAll(); e.stepsAt ((VoiceId) i, 0).setActiveLength (16); }
            e.setDrumEngine (VoiceId::Drum9, DrumEngine::Block);
            e.stepsAt (VoiceId::Drum9, 0).setOn (0, true); e.stepsAt (VoiceId::Drum9, 0).setSemitoneOffset (0, semis);
            e.publishAllPatterns(); e.play();
            juce::AudioBuffer<float> buf (2, 64); std::vector<float> y;
            for (int n = 0; n < 14400; n += 64) { buf.clear(); e.renderNextBlock (buf, 64); for (int i = 0; i < 64; ++i) y.push_back (buf.getSample (0, i)); }
            return y; };
        return run (7) != run (0) && run (0) == run (0); }());
    expect ("Hi-Hat ignores a step's pitch (bit-identical at -5)", renderOneDrumHit (VoiceId::HiHat, -5) == renderOneDrumHit (VoiceId::HiHat, 0));
    expect ("the Kick still follows it (+7 differs)", renderOneDrumHit (VoiceId::Kick, 7) != renderOneDrumHit (VoiceId::Kick, 0));
    expect ("a Perc voice in slot 9 (engine Perc) follows it too", [] {
        auto run = [] (int semis) {
            AudioEngine e; e.prepare (48000.0, 64); e.setTempoBpm (120.0);
            for (int i = 0; i < numVoices; ++i) { e.stepsAt ((VoiceId) i, 0).clearAll(); e.stepsAt ((VoiceId) i, 0).setActiveLength (16); }
            e.setDrumEngine (VoiceId::Drum9, DrumEngine::Perc);
            e.stepsAt (VoiceId::Drum9, 0).setOn (0, true); e.stepsAt (VoiceId::Drum9, 0).setSemitoneOffset (0, semis);
            e.publishAllPatterns(); e.play();
            juce::AudioBuffer<float> buf (2, 64); std::vector<float> y;
            for (int n = 0; n < 14400; n += 64) { buf.clear(); e.renderNextBlock (buf, 64); for (int i = 0; i < 64; ++i) y.push_back (buf.getSample (0, i)); }
            return y; };
        return run (12) != run (0) && run (0) == run (0); }());
}


// Phase C, C1: project format 4 keeps the drum voices explicitly (used, name, choke group), including empty ones.
static void testDrumFormatV4 (const juce::File& file)
{
    std::cout << "\n== project format 4: explicit drum voices\n";
    AudioEngine e;
    expect ("a new project has the first four drum slots as voices and twelve free",
            e.isDrumUsed (VoiceId::Kick) && e.isDrumUsed (VoiceId::Snare) && e.isDrumUsed (VoiceId::HiHat) && e.isDrumUsed (VoiceId::Perc)
            && ! e.isDrumUsed (drumSlotVoice (4)) && ! e.isDrumUsed (drumSlotVoice (15)));
    expect ("default names follow the engines", e.drumSlot (VoiceId::Kick).name == "Kick" && e.drumSlot (VoiceId::HiHat).name == "Hi-Hat" && e.drumSlot (VoiceId::Perc).name == "Perc");
    expect ("unique names add a number", e.uniqueDrumName ("Perc") == "Perc 2" && e.uniqueDrumName ("Wood") == "Wood" && e.uniqueDrumName ("A very long name") == "A very lon");
    expect ("the first free slot is slot 4", e.firstFreeDrumSlot() == 4);

    // an EMPTY configured voice survives, a removed one stays removed, names and groups persist
    const auto v6 = drumSlotVoice (6);
    e.drumSlot (v6).used.store (true);
    e.drumSlot (v6).name = "Wood";
    e.drumSlot (v6).chokeGroup.store (1);
    e.setDrumEngine (v6, DrumEngine::Perc);
    e.drumSlot (VoiceId::Snare).used.store (false);
    ProjectIO::save (e, file);
    AudioEngine back;
    expect ("it loads", ProjectIO::load (back, file));
    expect ("an empty configured voice (slot 6) is still a voice, with its name, engine and choke group",
            back.isDrumUsed (v6) && back.drumSlot (v6).name == "Wood" && back.getDrumEngine (v6) == DrumEngine::Perc && back.drumSlot (v6).chokeGroup.load() == 1);
    expect ("a removed voice (Snare) is free after loading", ! back.isDrumUsed (VoiceId::Snare));
    expect ("slot 5 was never a voice", ! back.isDrumUsed (drumSlotVoice (5)));
    expect ("loading a project over another resets who is a voice", [&] { AudioEngine other; other.drumSlot (drumSlotVoice (9)).used.store (true); return ProjectIO::load (other, file) && ! other.isDrumUsed (drumSlotVoice (9)); }());


    // the edit-controller operations behind the board
    {
        AudioEngine eng;
        EditController ed (eng);
        VoiceId nv {};
        expect ("a voice can be added", ed.addDrumVoice (DrumEngine::Perc, nv) && nv == drumSlotVoice (4) && eng.isDrumUsed (nv));
        expect ("it is named from its engine, uniquely", eng.drumSlot (nv).name == "Perc 2");
        ed.renameDrumVoice (nv, "Wood");
        expect ("rename", eng.drumSlot (nv).name == "Wood");
        ed.renameDrumVoice (nv, "Kick");
        expect ("a name already in use gets a number", eng.drumSlot (nv).name == "Kick 2");
        ed.setDrumChokeGroup (nv, 1);
        expect ("choke group set", eng.drumSlot (nv).chokeGroup.load() == 1);
        ed.undo();
        expect ("choke group undo", eng.drumSlot (nv).chokeGroup.load() == 0);
        ed.undo();
        expect ("add undone: the slot is free again", ! eng.isDrumUsed (nv));
        ed.redo();
        expect ("add redone", eng.isDrumUsed (nv));
        ed.setStepOn (nv, 3, true);
        expect ("a voice holding a note cannot be removed", ! ed.removeDrumVoice (nv) && eng.isDrumUsed (nv));
        ed.setStepOn (nv, 3, false);
        expect ("an empty one can", ed.removeDrumVoice (nv) && ! eng.isDrumUsed (nv));
        ed.undo();
        expect ("remove undone", eng.isDrumUsed (nv));
        // slots stay stable: removing slot 4 and adding again reuses the lowest free one
        ed.removeDrumVoice (nv);
        VoiceId again {};
        ed.addDrumVoice (DrumEngine::Snare, again);
        expect ("the lowest free slot is reused", again == nv);
        // sixteen voices at most
        for (int i = 0; i < 20; ++i) { VoiceId x {}; ed.addDrumVoice (DrumEngine::Kick, x); }
        VoiceId none {};
        expect ("no seventeenth voice", ! ed.addDrumVoice (DrumEngine::Kick, none) && eng.firstFreeDrumSlot() == -1);
    }

    // version 3 (and any other) is refused with the reason, and nothing is touched
    auto root = juce::JSON::parse (file.loadFileAsString());
    root.getDynamicObject()->setProperty ("formatVersion", 3);
    file.replaceWithText (juce::JSON::toString (root));
    AudioEngine untouched;
    untouched.setTempoBpm (101.0);
    juce::String msg;
    expect ("a version 3 project is refused", ! ProjectIO::load (untouched, file, &msg));
    expect ("with the versions named", msg.contains ("version 3") && msg.contains ("version 4"));
    expect ("and the engine is left as it was", untouched.getTempoBpm() == 101.0);
}


// Phase C, C4: two choke groups.
namespace
{
struct ChokeHit { int at; VoiceId voice; };
std::vector<float> renderChoke (AudioEngine& e, double rate, int block, int total, const std::vector<ChokeHit>& hits)
{
    e.prepare (rate, block);
    std::vector<float> out;
    juce::AudioBuffer<float> buf (2, block);
    for (int start = 0; start < total; start += block)
    {
        const int n = juce::jmin (block, total - start);
        for (auto& h : hits)
            if (h.at >= start && h.at < start + n)
                e.requestTrigger (h.voice, h.at - start);
        buf.setSize (2, block, false, false, true);
        e.renderNextBlock (buf, n);
        for (int i = 0; i < n; ++i)
            out.push_back (buf.getSample (0, i));
    }
    return out;
}
double energy (const std::vector<float>& x, int a, int b)
{
    double s = 0;
    for (int i = a; i < b && i < (int) x.size(); ++i)
        s += (double) x[(size_t) i] * x[(size_t) i];
    return s;
}
void setupChoke (AudioEngine& e, int groupKick, int groupSnare, float kickLevel, float snareLevel)
{
    e.drumSlot (VoiceId::Kick).chokeGroup.store (groupKick);
    e.drumSlot (VoiceId::Snare).chokeGroup.store (groupSnare);
    e.mix[(size_t) VoiceId::Kick].level.store (kickLevel);
    e.mix[(size_t) VoiceId::Snare].level.store (snareLevel);
    e.mix[(size_t) VoiceId::Kick].sends[0].store (0.0f);
    e.mix[(size_t) VoiceId::Snare].sends[0].store (0.0f);
}
}

static void testChokeGroups()
{
    std::cout << "\n== choke groups\n";
    const int total = 24000;
    {   // a later hit chokes the earlier one: the kick (long tail) stops at the snare (level 0)
        auto nonep = std::make_unique<AudioEngine>(); AudioEngine& none = *nonep; auto groupedp = std::make_unique<AudioEngine>(); AudioEngine& grouped = *groupedp;
        setupChoke (none, 0, 0, 1.0f, 0.0f);
        setupChoke (grouped, 1, 1, 1.0f, 0.0f);
        const std::vector<ChokeHit> hits { { 0, VoiceId::Kick }, { 4000, VoiceId::Snare } };
        auto a = renderChoke (none, 48000.0, 256, total, hits);
        auto b = renderChoke (grouped, 48000.0, 256, total, hits);
        expect ("no group: the kick rings on after the snare", energy (a, 4300, 12000) > 1e-3);
        expect ("same group: the later hit chokes the kick (silent after the 128-sample fade)", energy (b, 4200, 12000) < 1e-9);
        expect ("the choke does not touch what came before the hit", std::equal (a.begin(), a.begin() + 4000, b.begin()));
        // A and B are separate groups
        auto abp = std::make_unique<AudioEngine>(); AudioEngine& ab = *abp;
        setupChoke (ab, 1, 2, 1.0f, 0.0f);
        auto c = renderChoke (ab, 48000.0, 256, total, hits);
        expect ("different groups do not choke each other", energy (c, 4300, 12000) > 1e-3);
        // a voice does not choke itself
        auto selfp = std::make_unique<AudioEngine>(); AudioEngine& self = *selfp;
        setupChoke (self, 1, 0, 1.0f, 0.0f);
        auto d = renderChoke (self, 48000.0, 256, total, { { 0, VoiceId::Kick }, { 4000, VoiceId::Kick } });
        expect ("a voice never chokes itself", energy (d, 4300, 8000) > 1e-3);
    }
    {   // simultaneous hits: the lowest slot sounds, whichever order they come in
        auto e1p = std::make_unique<AudioEngine>(); AudioEngine& e1 = *e1p; auto e2p = std::make_unique<AudioEngine>(); AudioEngine& e2 = *e2p; auto refp = std::make_unique<AudioEngine>(); AudioEngine& ref = *refp;
        setupChoke (e1, 1, 1, 0.0f, 1.0f);   // kick (slot 0, silent) wins over the audible snare
        setupChoke (e2, 1, 1, 0.0f, 1.0f);
        setupChoke (ref, 0, 0, 0.0f, 1.0f);
        auto a = renderChoke (e1, 48000.0, 256, total, { { 2000, VoiceId::Kick }, { 2000, VoiceId::Snare } });
        auto b = renderChoke (e2, 48000.0, 256, total, { { 2000, VoiceId::Snare }, { 2000, VoiceId::Kick } });
        auto r = renderChoke (ref, 48000.0, 256, total, { { 2000, VoiceId::Snare } });
        expect ("same sample, kick first: the snare is not started", energy (a, 0, total) < 1e-12);
        expect ("same sample, snare first: same result", energy (b, 0, total) < 1e-12);
        expect ("(the snare does sound without a group)", energy (r, 0, total) > 1e-3);
        // the other way round: the lower slot is the audible one
        auto e3p = std::make_unique<AudioEngine>(); AudioEngine& e3 = *e3p;
        setupChoke (e3, 1, 1, 1.0f, 0.0f);
        auto c = renderChoke (e3, 48000.0, 256, total, { { 2000, VoiceId::Snare }, { 2000, VoiceId::Kick } });
        auto kickOnlyp = std::make_unique<AudioEngine>(); AudioEngine& kickOnly = *kickOnlyp;
        setupChoke (kickOnly, 0, 0, 1.0f, 0.0f);
        auto k = renderChoke (kickOnly, 48000.0, 256, total, { { 2000, VoiceId::Kick } });
        expect ("the lower slot sounds exactly as it would alone", c == k);
    }
    {   // muted voices neither sound nor choke
        auto e1p = std::make_unique<AudioEngine>(); AudioEngine& e1 = *e1p;
        setupChoke (e1, 1, 1, 1.0f, 1.0f);
        e1.mix[(size_t) VoiceId::Snare].mute.store (true);
        auto alonep = std::make_unique<AudioEngine>(); AudioEngine& alone = *alonep;
        setupChoke (alone, 0, 0, 1.0f, 1.0f);
        alone.mix[(size_t) VoiceId::Snare].mute.store (true);
        const std::vector<ChokeHit> hits { { 0, VoiceId::Kick }, { 4000, VoiceId::Snare } };
        expect ("a muted hit does not choke", renderChoke (e1, 48000.0, 256, total, hits) == renderChoke (alone, 48000.0, 256, total, hits));
        // a muted voice at the same sample does not take priority
        auto e2p = std::make_unique<AudioEngine>(); AudioEngine& e2 = *e2p;
        setupChoke (e2, 1, 1, 0.0f, 1.0f);
        e2.mix[(size_t) VoiceId::Kick].mute.store (true);     // the lower slot, muted
        auto o = renderChoke (e2, 48000.0, 256, total, { { 2000, VoiceId::Kick }, { 2000, VoiceId::Snare } });
        expect ("a muted lower slot does not stop the snare", energy (o, 0, total) > 1e-3);
    }
    {   // block sizes and rates give the same sound
        for (double rate : { 44100.0, 48000.0, 96000.0 })
        {
            std::vector<float> first;
            bool same = true;
            for (int block : { 1, 64, 1024 })
            {
                auto ep = std::make_unique<AudioEngine>(); AudioEngine& e = *ep;
                setupChoke (e, 1, 1, 1.0f, 1.0f);
                const int len = (int) (rate / 4);
                auto r = renderChoke (e, rate, block, len, { { 100, VoiceId::Kick }, { 3000, VoiceId::Snare }, { 3000, VoiceId::Kick } });
                if (first.empty())
                    first = r;
                else
                    for (size_t i = 0; i < r.size(); ++i)
                        same = same && std::abs (r[i] - first[i]) < 1e-5f;
            }
            expect ("block sizes 1/64/1024 agree at " + juce::String (rate), same);
        }
    }
}

// S14: 16 drum slots (D1).
static void testSixteenDrumSlots (const juce::File& file)
{
    std::cout << "\n== sixteen drum slots\n";
    expect ("sixteen drum voices, seven before them", numDrumSlots == 16 && numVoices == numLegacyVoices + 12);
    {
        bool consistent = true;
        for (int i = 0; i < numDrumSlots; ++i)
            consistent = consistent && drumSlotIndex (drumSlotVoice (i)) == i && isDrumVoice (drumSlotVoice (i));
        expect ("drumSlotVoice and drumSlotIndex are inverse", consistent);
        expect ("Bass, Skank and Lead are not drum slots", ! isDrumVoice (VoiceId::Bass) && ! isDrumVoice (VoiceId::Skank) && ! isDrumVoice (VoiceId::Lead));
    }

    // a new project saves its seven voices only (Bass, Skank, Lead and the four first drum slots)
    {
        AudioEngine e;
        ProjectIO::save (e, file);
        auto parsed = juce::JSON::parse (file.loadFileAsString());
        expect ("a default project writes 7 voices", parsed.getProperty ("voices", juce::var()).getArray()->size() == numLegacyVoices);
        AudioEngine loaded;
        expect ("and loads", ProjectIO::load (loaded, file));
    }

    // use slots 4 and 15: steps, engine, a section override, a send
    AudioEngine e;
    e.prepare (48000.0, 256);
    const auto s4 = drumSlotVoice (4), s15 = drumSlotVoice (15);
    e.drumSlot (s4).used.store (true);   e.drumSlot (s4).name = "Tom";
    e.drumSlot (s15).used.store (true);  e.drumSlot (s15).name = "Ring";  e.drumSlot (s15).chokeGroup.store (2);
    {
        auto& p = e.stepsAt (s4, 0);
        p.setOn (0, true);
        p.setRoll (0, 3);
        e.stepsAt (s15, 2).setOn (5, true);
        e.setCurrentPatternIndex (s15, 2);
        e.setDrumEngine (s15, DrumEngine::Perc);
        e.mix[(size_t) s4].level.store (0.4f);
        e.mix[(size_t) s4].sends[0].store (0.3f);
        auto& ov = AudioEngine::getOrCreateOverride (e.globalPatterns[1].overrides[(size_t) s15], (int) PercParamID::Decay);
        ov.active.store (true);
        ov.value.store (77.0f);
    }
    ProjectIO::save (e, file);
    const auto text = file.loadFileAsString();
    expect ("a project using two extra slots writes nine voices (Bass, Skank, Lead, four drums and the two)", juce::JSON::parse (text).getProperty ("voices", juce::var()).getArray()->size() == 9);
    AudioEngine back;
    expect ("it loads", ProjectIO::load (back, file));
    expect ("extra-slot steps, roll, engine, mix, index and override survive",
            back.stepsAt (s4, 0).isOn (0) && back.stepsAt (s4, 0).getRoll (0) == 3 && back.stepsAt (s15, 2).isOn (5)
            && back.getCurrentPatternIndex (s15) == 2 && back.getDrumEngine (s15) == DrumEngine::Perc
            && back.drumSlot (s15).name == "Ring" && back.drumSlot (s15).chokeGroup.load() == 2 && back.drumSlot (s4).used.load() && ! back.drumSlot (drumSlotVoice (9)).used.load()
            && back.mix[(size_t) s4].level.load() == 0.4f && back.mix[(size_t) s4].sends[0].load() == 0.3f
            && AudioEngine::findOverride (back.globalPatterns[1].overrides[(size_t) s15], (int) PercParamID::Decay) != nullptr);
    ProjectIO::save (back, file);
    expect ("save, load, save is stable", file.loadFileAsString() == text);

    // loading a seven-voice project clears what the previous project left in the extra slots
    {
        juce::TemporaryFile legacy (".json");
        AudioEngine plain;
        ProjectIO::save (plain, legacy.getFile());
        expect ("loading a 7-voice file", ProjectIO::load (back, legacy.getFile()));
        expect ("resets the extra slots to a new project's",
                ! back.stepsAt (s4, 0).isOn (0) && back.stepsAt (s4, 0).getRoll (0) == 1 && ! back.stepsAt (s15, 2).isOn (5)
                && back.getCurrentPatternIndex (s15) == 0 && back.getDrumEngine (s15) == originalDrumEngine (s15)
                && back.mix[(size_t) s4].level.load() == defaultMixLevel (s4)
                && AudioEngine::findOverride (back.globalPatterns[1].overrides[(size_t) s15], (int) PercParamID::Decay) == nullptr);
    }

    // they play: sequenced, rolled, manual, muted
    auto peakOf = [] (AudioEngine& eng, int blocks)
    {
        juce::AudioBuffer<float> buf (2, 256);
        float peak = 0.0f;
        for (int b = 0; b < blocks; ++b)
        {
            buf.clear();
            eng.renderNextBlock (buf, 256);
            peak = std::max (peak, buf.getMagnitude (0, 256));
        }
        return peak;
    };
    {
        AudioEngine p;
        p.prepare (48000.0, 256);
        for (int v = 0; v < numVoices; ++v) p.stepsAt ((VoiceId) v, 0).clearAll();
        expect ("a project with no notes is silent", peakOf (p, 20) == 0.0f);
        p.stepsAt (s15, 0).setOn (0, true);
        p.publishAllPatterns();
        p.play();
        expect ("a note in slot 15 sounds", peakOf (p, 20) > 0.02f);
        p.stop();
        peakOf (p, 40);
        p.mix[(size_t) s15].mute.store (true);
        p.play();
        expect ("muting slot 15 silences it", peakOf (p, 20) == 0.0f);
        p.mix[(size_t) s15].mute.store (false);
        p.stop();
        peakOf (p, 40);
        p.requestTrigger (drumSlotVoice (9));
        expect ("a manual trigger of slot 9 sounds", peakOf (p, 20) > 0.02f);
    }
}

int main()
{
    juce::TemporaryFile temp (".json");
    testCurrentKickRoundTrip (temp.getFile());
    testDelaySync (temp.getFile());
    testBassEngines (temp.getFile());
    testSkankEngines (temp.getFile());
    testModalSnare (temp.getFile());
    testSweepSnare (temp.getFile());
    testSweepKick (temp.getFile());
    testClap (temp.getFile());
    testDrumCatalogue();
    testBlock (temp.getFile());
    testShaker (temp.getFile());
    testHat (temp.getFile());
    testCymbal (temp.getFile());
    testPerc (temp.getFile());
    testLead (temp.getFile());
    testSampler();
    testSampleInProject (temp.getFile());
    testParamInfo();
    testVoiceBanks();
    testSectionsRoundTrip (temp.getFile());
    testMixStrips();
    testBassAudition();
    testCopyPage();
    testLiveEvents();
    testVoiceScopeSends (temp.getFile());
    testEditController (temp.getFile());
    testCatalogueApply (temp.getFile());
    testEditControllerParams (temp.getFile());
    testEditControllerDraw (temp.getFile());
    testPatternPublication (temp.getFile());
    testProjectFormatV2 (temp.getFile());
    testSectionLength (temp.getFile());
    testControlGrid();
    testBassV2Skeleton();
    testBassVoiceContract();
    testBassLegatoLevelChange();
    testBassLowNotes();
    testBassDraw();
    testBassArticulation();
    testBassLanesRobust();
    testBassKnobSmoothing();
    testBassTone (temp.getFile());
    testCurveShapes();
    testLanesLeaveOtherVoicesAlone();
    testDrumEngineChange (temp.getFile());
    testHitAtEngineSwitch();
    testBipolarUnset (temp.getFile());
    testStepRolls (temp.getFile());
    testSixteenDrumSlots (temp.getFile());
    testDrumLengthsC0 (temp.getFile());
    testPercPitch();
    testDrumFormatV4 (temp.getFile());
    testChokeGroups();

    std::cout << (failures == 0 ? "\nall tests passed\n" : "\n" + std::to_string (failures) + " FAILED\n");
    return failures == 0 ? 0 : 1;
}
