// RawDubBaseline - golden renders of the demo projects, and callback timing
// (docs/DESIGN_REVIEW.md, Phase 0).
//
//   RawDubBaseline render <demosDir> [out.txt]   render, print, optionally write a baseline
//   RawDubBaseline check  <demosDir> <baseline>  render again and compare
//   RawDubBaseline timing <demosDir> [lanes]           per-callback render time
//   RawDubBaseline worst-case <demosDir>               S14: 16 drum slots, heaviest engine, x8 rolls, delay on; memory
//   RawDubBaseline blocks <demosDir> [baseline]  block-size invariance (64/256/1024 vs 512): max and RMS
//                                                sample error; with a baseline, fails if an error grew
//   RawDubBaseline blocks-record <demosDir> <out> write the block-size error baseline
//
// render/check: every demos/*.json through the full AudioEngine (song mode,
// delay, master stage) at 44100, 48000 and 96000 Hz, 512-sample blocks,
// 60 s from the start of the song. Per render: SHA-256 of the interleaved
// float32 output, peak, RMS, and the number of non-finite samples.
//
// check: hashes must match exactly when the build fingerprint (JUCE
// revision, compiler, build type, flags, platform) matches the baseline's.
// Under a different build, hashes are reported but not required; peak and
// RMS must then agree within a relative 1e-3 (cross-platform tolerance).
// Non-finite samples always fail. So do: an empty or missing demos
// directory, a project that does not load or has no song, a silent render,
// a baseline with no entries, and any baseline entry with no matching
// project (or any project with no baseline entry).
//
// timing: Rockers96 at 48 kHz for 30 s at 64, 256 and 1024 frames; reports
// mean, 99th percentile and worst callback time against the block's
// real-time budget. Offline, single-threaded, release build: a CPU
// measurement on this machine, not a host deadline test.
//
// Engine voices are deterministic: every noise source is seeded at prepare
// or trigger, so identical builds give identical hashes.

#include <JuceHeader.h>
#include <malloc/malloc.h>
#include "../Source/AudioEngine.h"
#include "../Source/ProjectIO.h"

#include <algorithm>
#include <chrono>
#include <cmath>
#include <iostream>
#include <map>
#include <vector>

using namespace RawDub;

#ifndef RAWDUB_JUCE_REV
 #define RAWDUB_JUCE_REV "unknown"
#endif
#ifndef RAWDUB_BUILD_TYPE
 #define RAWDUB_BUILD_TYPE "unknown"
#endif
#ifndef RAWDUB_CXX_FLAGS
 #define RAWDUB_CXX_FLAGS ""
#endif

namespace
{
constexpr double rates[] { 44100.0, 48000.0, 96000.0 };
constexpr int blockSize = 512;
constexpr double renderSeconds = 60.0;

juce::String compilerName()
{
   #if defined(__clang__)
    return "clang " __clang_version__;
   #elif defined(__GNUC__)
    return "gcc " __VERSION__;
   #elif defined(_MSC_VER)
    return "msvc " + juce::String (_MSC_VER);
   #else
    return "unknown";
   #endif
}

juce::String fingerprint()
{
    return juce::String ("juce=") + RAWDUB_JUCE_REV + " (" + juce::SystemStats::getJUCEVersion() + ")"
         + "; compiler=" + compilerName()
         + "; build=" + RAWDUB_BUILD_TYPE
         + "; flags=" + juce::String (RAWDUB_CXX_FLAGS).trim()
         + "; platform=" + juce::SystemStats::getOperatingSystemName()
         + " " + (juce::SystemStats::isOperatingSystem64Bit() ? "64-bit" : "32-bit");
}

struct Result
{
    juce::String key;   // "<demo> <rate>"
    juce::String sha;
    double peak = 0.0, rms = 0.0;
    long nonFinite = 0;
};

bool loadDemo (AudioEngine& engine, const juce::File& file, double sr, int block)
{
    if (! file.existsAsFile() || ! ProjectIO::load (engine, file))
        return false;
    engine.prepare (sr, block);
    engine.requestPlaySong();   // same pair the app's Song button sends:
    engine.play();              // section 0 first, then the transport
    return engine.getSongLength() > 0;
}

Result renderDemo (const juce::File& file, double sr, int frames = blockSize, std::vector<float>* keep = nullptr)
{
    Result r;
    r.key = file.getFileNameWithoutExtension() + " " + juce::String ((int) sr);
    AudioEngine engine;
    if (! loadDemo (engine, file, sr, frames))
    {
        r.sha = "LOAD-FAILED";
        return r;
    }

    const int total = (int) std::llround (renderSeconds * sr);
    juce::AudioBuffer<float> buffer (2, frames);
    std::vector<float> samples;
    samples.reserve ((size_t) total * 2);
    double sumSq = 0.0;

    for (int pos = 0; pos < total; pos += frames)
    {
        int n = std::min (frames, total - pos);
        buffer.clear();
        engine.renderNextBlock (buffer, n);
        for (int i = 0; i < n; ++i)
            for (int ch = 0; ch < 2; ++ch)
            {
                float x = buffer.getSample (ch, i);
                samples.push_back (x);   // native float32, little-endian on all targets
                if (! std::isfinite (x)) { ++r.nonFinite; continue; }
                r.peak = std::max (r.peak, (double) std::abs (x));
                sumSq += (double) x * x;
            }
    }
    r.rms = std::sqrt (sumSq / (2.0 * total));
    r.sha = juce::SHA256 (samples.data(), samples.size() * sizeof (float)).toHexString();
    if (keep != nullptr)
        *keep = std::move (samples);
    return r;
}

juce::Array<juce::File> demoFiles (const juce::File& dir)
{
    juce::Array<juce::File> files;
    if (dir.isDirectory())
        files = dir.findChildFiles (juce::File::findFiles, false, "*.json");
    files.sort();
    return files;
}

// A render is usable only if the project loaded, has a song, and played sound.
bool usable (const Result& r) { return r.sha != "LOAD-FAILED" && r.nonFinite == 0 && r.rms > 0.0; }

std::vector<Result> renderAll (const juce::File& dir)
{
    std::vector<Result> results;
    for (auto& f : demoFiles (dir))
        for (double sr : rates)
        {
            auto r = renderDemo (f, sr);
            std::cout << r.key.paddedRight (' ', 18) << " peak " << juce::String (r.peak, 6)
                      << "  rms " << juce::String (r.rms, 6) << "  non-finite " << r.nonFinite
                      << "  sha256 " << r.sha << "\n";
            results.push_back (r);
        }
    return results;
}

juce::String baselineText (const std::vector<Result>& results)
{
    juce::String t;
    t << "# RawDubBaseline golden renders - written by `RawDubBaseline render`\n"
      << "# fingerprint: " << fingerprint() << "\n"
      << "# block " << blockSize << ", " << juce::String (renderSeconds, 0) << " s from song start, stereo float32 interleaved\n"
      << "# demo rate peak rms nonfinite sha256\n";
    for (auto& r : results)
        t << r.key << " " << juce::String (r.peak, 9) << " " << juce::String (r.rms, 9) << " "
          << r.nonFinite << " " << r.sha << "\n";
    return t;
}

int check (const juce::File& dir, const juce::File& baselineFile)
{
    auto lines = juce::StringArray::fromLines (baselineFile.loadFileAsString());
    juce::String storedPrint;
    std::map<juce::String, Result> stored;
    for (auto& line : lines)
    {
        if (line.startsWith ("# fingerprint: "))
            storedPrint = line.fromFirstOccurrenceOf ("# fingerprint: ", false, false).trim();
        if (line.startsWith ("#") || line.trim().isEmpty())
            continue;
        auto tok = juce::StringArray::fromTokens (line, " ", "");
        if (tok.size() < 6)
            continue;
        Result r;
        r.key = tok[0] + " " + tok[1];
        r.peak = tok[2].getDoubleValue();
        r.rms = tok[3].getDoubleValue();
        r.nonFinite = tok[4].getLargeIntValue();
        r.sha = tok[5];
        stored[r.key] = r;
    }

    const bool sameBuild = storedPrint == fingerprint();
    std::cout << (sameBuild ? "same build fingerprint: hashes must match\n"
                            : "different build fingerprint: comparing peak/RMS within 1e-3 relative\n  baseline: "
                                  + storedPrint + "\n  this run: " + fingerprint() + "\n");
    int failures = 0;
    auto rel = [] (double a, double b) { return std::abs (a - b) / std::max (1e-12, std::abs (b)); };

    if (stored.empty())
    {
        std::cout << "  FAIL baseline file has no entries: " << baselineFile.getFullPathName() << "\n";
        return 1;
    }

    std::map<juce::String, bool> seen;
    for (auto& r : renderAll (dir))
    {
        auto it = stored.find (r.key);
        seen[r.key] = true;
        bool ok = it != stored.end() && usable (r);
        juce::String why;
        if (it == stored.end())
            why = "not in baseline";
        else if (r.sha == "LOAD-FAILED")
            why = "project did not load (or has no song)";
        else if (r.nonFinite != 0)
            why = "non-finite output";
        else if (r.rms <= 0.0)
            why = "silent render";
        else if (sameBuild && r.sha != it->second.sha)
            ok = false, why = "hash differs";
        else if (! sameBuild && (rel (r.peak, it->second.peak) > 1e-3 || rel (r.rms, it->second.rms) > 1e-3))
            ok = false, why = "peak/RMS outside tolerance";
        if (! ok)
            ++failures;
        std::cout << (ok ? "  ok   " : "  FAIL ") << r.key << (ok ? "" : " - " + why) << "\n";
    }
    for (auto& [key, expected] : stored)
        if (! seen.count (key))
        {
            ++failures;
            std::cout << "  FAIL " << key << " - in baseline but not rendered (project missing from "
                      << dir.getFullPathName() << ")\n";
        }
    std::cout << (failures == 0 ? "baseline matches\n" : juce::String (failures) + " renders differ\n");
    return failures == 0 ? 0 : 1;
}

// Same demo, same rate, different callback sizes, against the 512-frame render.
// Error magnitude: max |difference| and RMS of the difference over all samples
// (both channels). 0 / 0 means bit-identical.
struct BlockErr
{
    juce::String key;   // "<demo> <frames>"
    double maxAbs = 0.0, rmsDiff = 0.0;
    double peak = 0.0, rms = 0.0, refPeak = 0.0, refRms = 0.0;
};

std::vector<BlockErr> measureBlocks (const juce::File& dir)
{
    std::vector<BlockErr> out;
    for (auto& f : demoFiles (dir))
    {
        std::vector<float> a;
        auto ref = renderDemo (f, 44100.0, blockSize, &a);
        for (int frames : { 64, 256, 1024 })
        {
            std::vector<float> b;
            auto r = renderDemo (f, 44100.0, frames, &b);
            BlockErr e;
            e.key = f.getFileNameWithoutExtension() + " " + juce::String (frames);
            e.peak = r.peak; e.rms = r.rms; e.refPeak = ref.peak; e.refRms = ref.rms;
            double sq = 0.0;
            const size_t n = std::min (a.size(), b.size());
            for (size_t i = 0; i < n; ++i)
            {
                double d = (double) b[i] - (double) a[i];
                e.maxAbs = std::max (e.maxAbs, std::abs (d));
                sq += d * d;
            }
            e.rmsDiff = n > 0 ? std::sqrt (sq / (double) n) : 0.0;
            if (a.size() != b.size())
                e.maxAbs = 1e9;   // length mismatch: always a regression
            out.push_back (e);
        }
    }
    return out;
}

juce::String sci (double v) { return juce::String::formatted ("%.6e", v); }

int blocks (const juce::File& dir, const juce::File* baselineFile, const juce::File* recordTo)
{
    auto errs = measureBlocks (dir);
    std::cout << "block-size invariance, 44100 Hz, 60 s (error vs the 512-frame render)\n";
    for (auto& e : errs)
        std::cout << "  " << e.key.paddedRight (' ', 18) << (e.maxAbs == 0.0 ? " identical" : " differs  ")
                  << "  max|d| " << sci (e.maxAbs) << "  rms(d) " << sci (e.rmsDiff)
                  << "  rms " << juce::String (e.rms, 6) << " / " << juce::String (e.refRms, 6) << "\n";

    if (recordTo != nullptr)
    {
        juce::String t;
        t << "# RawDubBaseline block-size error baseline - written by `RawDubBaseline blocks-record`\n"
          << "# fingerprint: " << fingerprint() << "\n"
          << "# 44100 Hz, 60 s, error of each block size vs the 512-frame render\n"
          << "# demo frames max_abs_diff rms_diff\n";
        for (auto& e : errs)
            t << e.key << " " << sci (e.maxAbs) << " " << sci (e.rmsDiff) << "\n";
        recordTo->replaceWithText (t);
        return 0;
    }
    if (baselineFile == nullptr)
        return 0;

    juce::String storedPrint;
    std::map<juce::String, std::pair<double, double>> stored;
    for (auto& line : juce::StringArray::fromLines (baselineFile->loadFileAsString()))
    {
        if (line.startsWith ("# fingerprint: "))
            storedPrint = line.fromFirstOccurrenceOf ("# fingerprint: ", false, false).trim();
        if (line.startsWith ("#") || line.trim().isEmpty())
            continue;
        auto tok = juce::StringArray::fromTokens (line, " ", "");
        if (tok.size() >= 4)
            stored[tok[0] + " " + tok[1]] = { tok[2].getDoubleValue(), tok[3].getDoubleValue() };
    }
    const bool sameBuild = storedPrint == fingerprint();
    std::cout << (sameBuild ? "same build fingerprint: block errors must not grow\n"
                            : "different build fingerprint: block errors reported against the baseline, not enforced\n");
    int failures = 0;
    std::map<juce::String, bool> seen;
    for (auto& e : errs)
    {
        seen[e.key] = true;
        auto it = stored.find (e.key);
        if (it == stored.end()) { ++failures; std::cout << "  FAIL " << e.key << " - not in block baseline\n"; continue; }
        // A growth of more than 1 % (plus 1e-12 so exact zeros stay exact) is a regression.
        const bool grew = e.maxAbs > it->second.first * 1.01 + 1e-12 || e.rmsDiff > it->second.second * 1.01 + 1e-12;
        const bool shrank = e.maxAbs < it->second.first * 0.99 || e.rmsDiff < it->second.second * 0.99;
        if (grew && sameBuild) ++failures;
        std::cout << "  " << (grew ? (sameBuild ? "FAIL  " : "worse ") : shrank ? "better" : "ok    ") << " " << e.key
                  << "  max|d| " << sci (e.maxAbs) << " (baseline " << sci (it->second.first) << ")"
                  << "  rms(d) " << sci (e.rmsDiff) << " (baseline " << sci (it->second.second) << ")\n";
    }
    for (auto& [key, v] : stored)
        if (! seen.count (key)) { ++failures; std::cout << "  FAIL " << key << " - in block baseline but not measured\n"; }
    std::cout << (failures == 0 ? "block errors within baseline\n" : juce::String (failures) + " block-size errors grew\n");
    return failures == 0 ? 0 : 1;
}

int timing (const juce::File& dir, int lanes)
{
    auto file = dir.getChildFile ("Rockers96.json");
    const double sr = 48000.0;
    std::cout << "callback timing, " << file.getFileName() << " @ 48000 Hz, 30 s" << (lanes > 0 ? ", " + juce::String (lanes) + " continuous lanes" : juce::String()) << ", offline on "
              << juce::SystemStats::getOperatingSystemName() << " (" << juce::SystemStats::getCpuModel() << ")\n";
    for (int frames : { 64, 256, 1024 })
    {
        AudioEngine engine;
        if (! loadDemo (engine, file, sr, frames))
        {
            std::cerr << "cannot load " << file.getFullPathName() << "\n";
            return 1;
        }
        // D5 control grid load: continuous lanes on the first voices' first params
        for (int l = 0; l < lanes; ++l)
            engine.addContinuousParam ((VoiceId) (l % numVoices), 0);
        juce::AudioBuffer<float> buffer (2, frames);
        std::vector<double> us;
        const int blocks = (int) (30.0 * sr / frames);
        us.reserve ((size_t) blocks);
        for (int b = 0; b < blocks; ++b)
        {
            buffer.clear();
            auto t0 = std::chrono::steady_clock::now();
            engine.renderNextBlock (buffer, frames);
            auto t1 = std::chrono::steady_clock::now();
            us.push_back (std::chrono::duration<double, std::micro> (t1 - t0).count());
        }
        std::vector<double> sorted (us);
        std::sort (sorted.begin(), sorted.end());
        double mean = 0.0;
        for (double v : us) mean += v;
        mean /= (double) us.size();
        double p99 = sorted[(size_t) (0.99 * (double) (sorted.size() - 1))];
        double worst = sorted.back();
        double budget = 1e6 * frames / sr;
        std::cout << "  " << juce::String (frames).paddedLeft (' ', 4) << " frames: budget " << juce::String (budget, 0)
                  << " us, mean " << juce::String (mean, 1) << " us, p99 " << juce::String (p99, 1)
                  << " us, worst " << juce::String (worst, 1) << " us (" << juce::String (100.0 * worst / budget, 1)
                  << "% of budget)\n";
    }
    return 0;
}

// ---- S14: capacity of 16 drum slots ----

std::size_t heapInUse()
{
    malloc_statistics_t st {};
    malloc_zone_statistics (nullptr, &st);
    return st.size_in_use;
}

struct CallbackTimes { double mean, p99, worst; };

CallbackTimes timeBlocks (AudioEngine& engine, int frames, double sr, double seconds)
{
    juce::AudioBuffer<float> buffer (2, frames);
    std::vector<double> us;
    const int blocks = (int) (seconds * sr / frames);
    us.reserve ((size_t) blocks);
    for (int b = 0; b < blocks; ++b)
    {
        buffer.clear();
        auto t0 = std::chrono::steady_clock::now();
        engine.renderNextBlock (buffer, frames);
        us.push_back (std::chrono::duration<double, std::micro> (std::chrono::steady_clock::now() - t0).count());
    }
    std::vector<double> sorted (us);
    std::sort (sorted.begin(), sorted.end());
    double mean = 0.0;
    for (double v : us) mean += v;
    return { mean / (double) us.size(), sorted[(size_t) (0.99 * (double) (sorted.size() - 1))], sorted.back() };
}

// every drum slot on `eng`, every step on and accented with a x8 roll, all
// sending to the delay, delay on; bass, skank and lead as in the demo
void configureWorstCase (AudioEngine& engine, DrumEngine eng, int slots)
{
    for (int slot = 0; slot < slots; ++slot)
    {
        const auto v = drumSlotVoice (slot);
        engine.setDrumEngine (v, eng);
        for (int bankSlot = 0; bankSlot < AudioEngine::bankSize; ++bankSlot)   // whatever section the song is in
        {
            auto& p = engine.stepsAt (v, bankSlot);
            p.clearAll();
            p.setActiveLength (16);
            for (int step = 0; step < 16; ++step)
            {
                p.setOn (step, true);
                p.setRoll (step, 4);
                p.setLevel (step, StepLevel::Accent);
            }
        }
        engine.mix[(size_t) v].sends[0].store (1.0f);
        engine.mix[(size_t) v].resolvedSends[0].store (1.0f);
        engine.mix[(size_t) v].mute.store (false);
    }
    engine.delay.bypass.store (false);
    engine.delay.wet.store (0.5f);
    engine.publishAllPatterns();
}

int worstCase (const juce::File& dir)
{
    auto file = dir.getChildFile ("Rockers96.json");
    const double sr = 48000.0;
    std::cout << "S14 worst case @ 48000 Hz, offline on " << juce::SystemStats::getOperatingSystemName() << " (" << juce::SystemStats::getCpuModel() << ")\n";

    // memory
    const auto heap0 = heapInUse();
    auto engine = std::make_unique<AudioEngine>();
    const auto heap1 = heapInUse();
    engine->prepare (sr, 1024);
    const auto heap2 = heapInUse();
    std::cout << "memory: sizeof(AudioEngine) " << sizeof (AudioEngine) / 1024 << " KiB; heap after construction +" << (heap1 - heap0) / 1024
              << " KiB, after prepare +" << (heap2 - heap1) / 1024 << " KiB; total " << (heap2 - heap0) / 1024 << " KiB ("
              << juce::String ((double) (heap2 - heap0) / 1048576.0, 2) << " MiB, " << numDrumSlots << " drum slots)\n"
              << "  of which one drum slot: sizeof " << sizeof (DrumVoice) << " B + pattern bank " << AudioEngine::bankSize << " x StepPattern ("
              << sizeof (StepPattern) << " B + heap) ; one section (GlobalPattern) " << sizeof (AudioEngine::GlobalPattern) / 1024 << " KiB x " << AudioEngine::globalPatternBankSize << "\n";
    engine.reset();

    // which engine is heaviest: one slot at a time, x8 rolls, 4 slots
    DrumEngine heaviest = DrumEngine::Kick;
    double heaviestMean = -1.0;
    for (int e = 0; e < numDrumEngines; ++e)
    {
        AudioEngine probe;
        if (! loadDemo (probe, file, sr, 256)) { std::cerr << "cannot load " << file.getFullPathName() << "\n"; return 1; }
        configureWorstCase (probe, (DrumEngine) e, 4);
        probe.play();
        const auto t = timeBlocks (probe, 256, sr, 8.0);
        std::cout << "  engine " << e << " on 4 slots: mean " << juce::String (t.mean, 1) << " us @ 256\n";
        if (t.mean > heaviestMean) { heaviestMean = t.mean; heaviest = (DrumEngine) e; }
    }
    std::cout << "heaviest drum engine: " << (int) heaviest << " (0 Kick, 1 Snare, 2 HiHat, 3 Perc)\n";

    for (int slots : { 4, 16 })
    {
        std::cout << (slots == 4 ? "reference, 4 slots rolling x8 on the heaviest engine (today's four voices):\n" : "worst case, 16 slots rolling x8 on the heaviest engine, delay on:\n");
        for (int frames : { 64, 256, 1024 })
        {
            AudioEngine e;
            if (! loadDemo (e, file, sr, frames)) { std::cerr << "cannot load " << file.getFullPathName() << "\n"; return 1; }
            configureWorstCase (e, heaviest, slots);
            e.play();
            const auto t = timeBlocks (e, frames, sr, 30.0);
            const double budget = 1e6 * frames / sr;
            std::cout << "  " << juce::String (frames).paddedLeft (' ', 4) << " frames: budget " << juce::String (budget, 0) << " us, mean " << juce::String (t.mean, 1)
                      << " us (" << juce::String (100.0 * t.mean / budget, 1) << "%), p99 " << juce::String (t.p99, 1) << " us (" << juce::String (100.0 * t.p99 / budget, 1)
                      << "%), worst " << juce::String (t.worst, 1) << " us (" << juce::String (100.0 * t.worst / budget, 1) << "%)\n";
        }
    }
    return 0;
}
}

int main (int argc, char** argv)
{
    if (argc < 3)
    {
        std::cerr << "usage: RawDubBaseline render <demosDir> [out.txt] | check <demosDir> <baseline.txt> | timing <demosDir> [lanes] | blocks <demosDir> [baseline.txt] | blocks-record <demosDir> <out.txt> | dump <demosDir> <name> <sampleRate> <out.f32>\n";
        return 2;
    }
    juce::String mode (argv[1]);
    juce::File dir = juce::File::getCurrentWorkingDirectory().getChildFile (argv[2]);
    std::cout << "fingerprint: " << fingerprint() << "\n";

    if (demoFiles (dir).isEmpty())
    {
        std::cerr << "FAIL: no *.json projects in " << dir.getFullPathName() << "\n";
        return 1;
    }

    if (mode == "render")
    {
        auto results = renderAll (dir);
        int bad = 0;
        for (auto& r : results)
            if (! usable (r))
            {
                ++bad;
                std::cerr << "FAIL: " << r.key << (r.sha == "LOAD-FAILED" ? " did not load (or has no song)" : " is silent or non-finite") << "\n";
            }
        if (bad != 0)
        {
            std::cerr << "baseline NOT written: " << bad << " unusable renders\n";
            return 1;
        }
        if (argc > 3)
            juce::File::getCurrentWorkingDirectory().getChildFile (argv[3]).replaceWithText (baselineText (results));
        return 0;
    }
    if (mode == "check" && argc > 3)
        return check (dir, juce::File::getCurrentWorkingDirectory().getChildFile (argv[3]));
    if (mode == "worst-case")
        return worstCase (dir);
    if (mode == "dump" && argc > 5)
    {
        // dump <demosDir> <name> <sampleRate> <out.f32>: the interleaved stereo float32 samples of one golden render, for comparing two builds
        std::vector<float> keep;
        auto r = renderDemo (dir.getChildFile (juce::String (argv[3]) + ".json"), juce::String (argv[4]).getDoubleValue(), blockSize, &keep);
        auto o = juce::File::getCurrentWorkingDirectory().getChildFile (argv[5]);
        o.deleteFile();
        juce::FileOutputStream out (o);
        out.write (keep.data(), keep.size() * sizeof (float));
        std::cout << r.key << " " << keep.size() / 2 << " frames\n";
        return 0;
    }
    if (mode == "timing")
        return timing (dir, argc > 3 ? juce::String (argv[3]).getIntValue() : 0);
    if (mode == "blocks")
    {
        if (argc > 3)
        {
            auto b = juce::File::getCurrentWorkingDirectory().getChildFile (argv[3]);
            return blocks (dir, &b, nullptr);
        }
        return blocks (dir, nullptr, nullptr);
    }
    if (mode == "blocks-record" && argc > 3)
    {
        auto o = juce::File::getCurrentWorkingDirectory().getChildFile (argv[3]);
        return blocks (dir, nullptr, &o);
    }

    std::cerr << "unknown mode\n";
    return 2;
}
