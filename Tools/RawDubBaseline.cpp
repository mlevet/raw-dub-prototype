// RawDubBaseline - golden renders of the demo projects, and callback timing
// (docs/DESIGN_REVIEW.md, Phase 0).
//
//   RawDubBaseline render <demosDir> [out.txt]   render, print, optionally write a baseline
//   RawDubBaseline check  <demosDir> <baseline>  render again and compare
//   RawDubBaseline timing <demosDir>             per-callback render time
//   RawDubBaseline blocks <demosDir>             block-size invariance (64/256/1024 vs 512)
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

Result renderDemo (const juce::File& file, double sr, int frames = blockSize)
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

// Same demo, same rate, different callback sizes. Reports whether the
// output is bit-identical to the 512-frame render and, if not, how far apart.
int blocks (const juce::File& dir)
{
    std::cout << "block-size invariance, 44100 Hz, 60 s\n";
    for (auto& f : demoFiles (dir))
    {
        auto ref = renderDemo (f, 44100.0, 512);
        for (int frames : { 64, 256, 1024 })
        {
            auto r = renderDemo (f, 44100.0, frames);
            std::cout << "  " << f.getFileNameWithoutExtension().paddedRight (' ', 12) << juce::String (frames).paddedLeft (' ', 5)
                      << " vs 512: " << (r.sha == ref.sha ? "identical" : "differs")
                      << "  peak " << juce::String (r.peak, 6) << " / " << juce::String (ref.peak, 6)
                      << "  rms " << juce::String (r.rms, 6) << " / " << juce::String (ref.rms, 6) << "\n";
        }
    }
    return 0;
}

int timing (const juce::File& dir)
{
    auto file = dir.getChildFile ("Rockers96.json");
    const double sr = 48000.0;
    std::cout << "callback timing, " << file.getFileName() << " @ 48000 Hz, 30 s, offline on "
              << juce::SystemStats::getOperatingSystemName() << " (" << juce::SystemStats::getCpuModel() << ")\n";
    for (int frames : { 64, 256, 1024 })
    {
        AudioEngine engine;
        if (! loadDemo (engine, file, sr, frames))
        {
            std::cerr << "cannot load " << file.getFullPathName() << "\n";
            return 1;
        }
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
}

int main (int argc, char** argv)
{
    if (argc < 3)
    {
        std::cerr << "usage: RawDubBaseline render <demosDir> [out.txt] | check <demosDir> <baseline.txt> | timing <demosDir> | blocks <demosDir>\n";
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
    if (mode == "timing")
        return timing (dir);
    if (mode == "blocks")
        return blocks (dir);

    std::cerr << "unknown mode\n";
    return 2;
}
