// RawDubRegressions - DSP regression checks from docs/DESIGN_REVIEW.md (Phase 0).
//
//   build/RawDubRegressions_artefacts/RawDubRegressions [contract|known-failures|all]
//   build/RawDubRegressions_artefacts/RawDubRegressions realtime <demo-dir>
//
// Two groups, run separately so RawDubTests stays green:
//
//   contract        must pass today and keep passing: silence in -> silence
//                   out, every voice stable at the settings the demos use,
//                   cutoff jumps inside the stable region, same-pitch modal
//                   restrike. Default group.
//   known-failures  reproduce the defects found in the review. Each one is
//                   EXPECTED TO FAIL until its Phase 1 fix lands; a fix
//                   moves the case into the contract group.
//
//   realtime        (needs a directory of demo .json files) renders each demo
//                   through AudioEngine::renderNextBlock, with live triggers
//                   and mutes pushed during playback, and requires ZERO heap
//                   allocations on the audio thread. See the operator new
//                   replacement below: it counts only while a thread-local
//                   "in audio callback" flag is set.
//
// Exit code 0 = every check in the chosen group passed.
//
// Conventions for every voice check: mono float renders through the
// real synth class (renderAdd), 512-sample blocks, sample rates 44100,
// 48000 and 96000. "Stable" means: no non-finite sample, peak below a
// stated bound, the last 0.5 s of a tail with no new hits below
// -60 dBFS RMS, audible output (peak >= -40 dBFS, RMS >= -60 dBFS), and an
// overall RMS within +3.5 dB of the same render at 96 kHz (see judgeRates). Thresholds are stated next to each check.

#include <JuceHeader.h>
#include "../Source/AudioEngine.h"
#include "../Source/ProjectIO.h"
#include "../Source/KickSynth.h"
#include "../Source/BassSynth.h"
#include "../Source/SkankSynth.h"
#include "../Source/SnareSynth.h"
#include "../Source/HiHatSynth.h"
#include "../Source/PercSynth.h"
#include "../Source/LeadSynth.h"
#include "../Source/DubDelay.h"
#include "../Source/Resonator.h"

#include <atomic>
#include <cmath>
#include <cstdlib>
#include <new>
#include <functional>
#include <iostream>
#include <limits>
#include <vector>

using namespace RawDub;

// ---- audio-thread allocation counter (test-only) ---------------------------
// Replaces the global operator new/delete of THIS executable. Every call
// counts while the calling thread has inAudioCallback set; other threads and
// code outside the flagged region are not counted. Aligned and nothrow forms
// are replaced as well so nothing slips past.
namespace
{
thread_local bool inAudioCallback = false;
std::atomic<long> audioThreadAllocations { 0 };

void* countedAlloc (std::size_t n)
{
    if (inAudioCallback)
        audioThreadAllocations.fetch_add (1, std::memory_order_relaxed);
    void* p = std::malloc (n != 0 ? n : 1);
    if (p == nullptr)
        throw std::bad_alloc();
    return p;
}

void* countedAlignedAlloc (std::size_t n, std::size_t align)
{
    if (inAudioCallback)
        audioThreadAllocations.fetch_add (1, std::memory_order_relaxed);
    void* p = nullptr;
    if (posix_memalign (&p, align < sizeof (void*) ? sizeof (void*) : align, n != 0 ? n : 1) != 0)
        throw std::bad_alloc();
    return p;
}
}

void* operator new (std::size_t n) { return countedAlloc (n); }
void* operator new[] (std::size_t n) { return countedAlloc (n); }
void* operator new (std::size_t n, const std::nothrow_t&) noexcept { try { return countedAlloc (n); } catch (...) { return nullptr; } }
void* operator new[] (std::size_t n, const std::nothrow_t&) noexcept { try { return countedAlloc (n); } catch (...) { return nullptr; } }
void* operator new (std::size_t n, std::align_val_t a) { return countedAlignedAlloc (n, (std::size_t) a); }
void* operator new[] (std::size_t n, std::align_val_t a) { return countedAlignedAlloc (n, (std::size_t) a); }
void operator delete (void* p) noexcept { std::free (p); }
void operator delete[] (void* p) noexcept { std::free (p); }
void operator delete (void* p, std::size_t) noexcept { std::free (p); }
void operator delete[] (void* p, std::size_t) noexcept { std::free (p); }
void operator delete (void* p, std::align_val_t) noexcept { std::free (p); }
void operator delete[] (void* p, std::align_val_t) noexcept { std::free (p); }
void operator delete (void* p, std::size_t, std::align_val_t) noexcept { std::free (p); }
void operator delete[] (void* p, std::size_t, std::align_val_t) noexcept { std::free (p); }

namespace
{
int checks = 0, failures = 0;

void expect (const juce::String& what, bool ok, const juce::String& detail)
{
    ++checks;
    if (! ok)
        ++failures;
    std::cout << (ok ? "  ok   " : "  FAIL ") << what << " - " << detail << "\n";
}

constexpr double rates[] { 44100.0, 48000.0, 96000.0 };
constexpr int blockSize = 512;

struct Stats
{
    long nonFinite = 0;
    double peak = 0.0;
    double tailRms = 0.0;   // RMS of the last 0.5 s
    double rms = 0.0;       // RMS of the whole render
};

// Renders `seconds` of a voice. `hit (sampleIndex)` is called at the start
// of every block that contains a hit time; hits land on block starts.
Stats renderVoice (double sr, double seconds, const std::vector<double>& hitTimes,
                   const std::function<void()>& hit,
                   const std::function<void (float*, int)>& render)
{
    const int total = (int) std::llround (seconds * sr);
    const int tailStart = total - (int) (0.5 * sr);
    std::vector<float> block ((size_t) blockSize);
    Stats s;
    double tailSq = 0.0, sumSq = 0.0;
    size_t nextHit = 0;

    for (int pos = 0; pos < total; pos += blockSize)
    {
        int n = std::min (blockSize, total - pos);
        while (nextHit < hitTimes.size() && hitTimes[nextHit] * sr < pos + n)
        {
            hit();
            ++nextHit;
        }
        std::fill (block.begin(), block.end(), 0.0f);
        render (block.data(), n);
        for (int i = 0; i < n; ++i)
        {
            double x = block[(size_t) i];
            if (! std::isfinite (x)) { ++s.nonFinite; continue; }
            s.peak = std::max (s.peak, std::abs (x));
            sumSq += x * x;
            if (pos + i >= tailStart)
                tailSq += x * x;
        }
    }
    s.tailRms = std::sqrt (tailSq / std::max (1, total - tailStart));
    s.rms = std::sqrt (sumSq / std::max (1, total));
    return s;
}

juce::String describe (const Stats& s)
{
    return "non-finite " + juce::String (s.nonFinite) + ", peak " + juce::String (s.peak, 4)
         + ", RMS " + juce::String (s.rms, 4) + ", tail RMS " + juce::String (s.tailRms, 6);
}

// Four hits in the first second, then 2.5 s with no hits.
const std::vector<double> fourHits { 0.0, 0.25, 0.5, 0.75 };
constexpr double runSeconds = 3.5;
constexpr double tailRmsLimit = 0.001;   // -60 dBFS

// DubDelay settings for the delay checks: feedback, tone (Hz), drive, wet, time (ms).
constexpr float delayFeedback = 0.4f, delayTone = 3000.0f, delayDrive = 0.15f, delayWet = 0.35f, delayTimeMs = 350.0f;

// A voice that renders nothing (muted, broken, never triggered) must not pass
// just because silence is finite and bounded: every triggered render needs a
// peak above -40 dBFS and an overall RMS above -60 dBFS.
constexpr double minPeak = 0.01, minRms = 0.001;

bool audible (const Stats& s) { return s.peak >= minPeak && s.rms >= minRms; }

bool stable (const Stats& s, double peakLimit)
{
    return s.nonFinite == 0 && s.peak < peakLimit && s.tailRms < tailRmsLimit && audible (s);
}

juce::String rateName (double sr) { return juce::String ((int) sr) + " Hz"; }

// A saturating instability can stay finite and bounded (the voice's drive
// stage clips it) while the note plays at full level. So a voice must also
// render at the same level at every rate: the 96 kHz render, where every
// filter in the review is stable, is the reference, and the other rates
// must stay within +3.5 dB RMS of it (ratio 1.5).
constexpr double rmsRatioLimit = 1.5;

void judgeRates (const juce::String& name, const std::function<Stats (double)>& run, double peakLimit)
{
    Stats byRate[3];
    for (int i = 0; i < 3; ++i)
        byRate[i] = run (rates[i]);
    const Stats& ref = byRate[2];
    for (int i = 0; i < 3; ++i)
    {
        const Stats& s = byRate[i];
        double ratio = ref.rms > 0.0 ? s.rms / ref.rms : 1.0;
        bool ok = stable (s, peakLimit) && (i == 2 || ratio <= rmsRatioLimit);
        expect (name + " @ " + rateName (rates[i]), ok,
                describe (s) + (i == 2 ? juce::String (" (reference)") : ", RMS vs 96 kHz x" + juce::String (ratio, 2)));
    }
}

// ---- per-voice stability -------------------------------------------------
// Each takes the cutoff/resonance to test, so the same code serves the
// contract group (demo settings) and the known-failure group (the
// unstable region of the Chamberlin filters, see DESIGN_REVIEW.md).

void kickCase (const juce::String& label, float cutoff, float res, double peakLimit)
{
    judgeRates ("Kick " + label, [&] (double sr)
    {
        KickSynth v;
        v.prepare (sr);
        v.cutoffHz.store (cutoff);
        v.resonance.store (res);
        return renderVoice (sr, runSeconds, fourHits, [&] { v.trigger(); }, [&] (float* o, int n) { v.renderAdd (o, n); });
    }, peakLimit);
}

void hihatCase (const juce::String& label, float cutoff, float res, double peakLimit)
{
    judgeRates ("Hi-Hat " + label, [&] (double sr)
    {
        HiHatSynth v;
        v.prepare (sr);
        v.cutoffHz.store (cutoff);
        v.resonance.store (res);
        return renderVoice (sr, runSeconds, fourHits, [&] { v.trigger(); }, [&] (float* o, int n) { v.renderAdd (o, n); });
    }, peakLimit);
}

void percCase (const juce::String& label, float cutoff, float drive, double peakLimit)
{
    judgeRates ("Perc " + label, [&] (double sr)
    {
        PercSynth v;
        v.prepare (sr);
        v.cutoffHz.store (cutoff);
        v.drive.store (drive);
        return renderVoice (sr, runSeconds, fourHits, [&] { v.trigger(); }, [&] (float* o, int n) { v.renderAdd (o, n); });
    }, peakLimit);
}

void skankCase (const juce::String& label, float cutoff, float res, double peakLimit)
{
    judgeRates ("Skank " + label, [&] (double sr)
    {
        SkankSynth v;
        v.prepare (sr);
        v.cutoffHz.store (cutoff);
        v.resonance.store (res);
        return renderVoice (sr, runSeconds, fourHits, [&] { v.triggerChord(); }, [&] (float* o, int n) { v.renderAdd (o, n); });
    }, peakLimit);
}

// Bass on a key-tracked engine: a note `semitones` above the base pushes the
// effective cutoff up by the same ratio (BassSynth.cpp, filter key tracking).
void bassCase (const juce::String& label, BassEngine engine, float cutoff, float res, int semitones, double peakLimit)
{
    judgeRates ("Bass " + label, [&] (double sr)
    {
        BassSynth v;
        v.prepare (sr);
        v.engine.store ((int) engine);
        v.cutoffHz.store (cutoff);
        v.resonance.store (res);
        return renderVoice (sr, runSeconds, fourHits, [&] { v.trigger (semitones); }, [&] (float* o, int n) { v.renderAdd (o, n); });
    }, peakLimit);
}

// ---- contract ------------------------------------------------------------

void contractSilence()
{
    std::cout << "silence in, silence out (no hits, 1 s)\n";
    for (double sr : rates)
    {
        KickSynth kick;   kick.prepare (sr);
        BassSynth bass;   bass.prepare (sr);
        SkankSynth skank; skank.prepare (sr);
        SnareSynth snare; snare.prepare (sr);
        HiHatSynth hihat; hihat.prepare (sr);
        PercSynth perc;   perc.prepare (sr);
        LeadSynth lead;   lead.prepare (sr);
        std::vector<float> out ((size_t) sr, 0.0f);
        kick.renderAdd (out.data(), (int) out.size());
        bass.renderAdd (out.data(), (int) out.size());
        skank.renderAdd (out.data(), (int) out.size());
        snare.renderAdd (out.data(), (int) out.size());
        hihat.renderAdd (out.data(), (int) out.size());
        perc.renderAdd (out.data(), (int) out.size());
        lead.renderAdd (out.data(), (int) out.size());
        bool allZero = std::all_of (out.begin(), out.end(), [] (float x) { return x == 0.0f; });
        expect ("all voices untriggered @ " + rateName (sr), allZero, allZero ? "exact zeros" : "non-zero output");
    }
}

void contractDemoSettings()
{
    // The filter settings stored in demos/*.json (Kick 8 kHz / 0.1,
    // Hi-Hat 6 kHz / 0.1, Perc filter off, Skank 2.5 kHz / 0.78, Bass default).
    std::cout << "voices stable at the demos' filter settings\n";
    kickCase ("8 kHz res 0.1", 8000.0f, 0.1f, 2.0);
    hihatCase ("6 kHz res 0.1", 6000.0f, 0.1f, 2.0);
    percCase ("filter off, drive 0.1", 20000.0f, 0.1f, 2.0);
    skankCase ("2.5 kHz res 0.78", 2490.0f, 0.78f, 2.0);
    bassCase ("Analog default cutoff", BassEngine::Analog, 1200.0f, 0.1f, 0, 2.0);
}

void contractCutoffJumps()
{
    // Coefficients jump at every hit, staying inside the stable region
    // (f well under the q-dependent bound at every rate).
    std::cout << "cutoff jumps between hits, stable region\n";
    for (double sr : rates)
    {
        HiHatSynth v;
        v.prepare (sr);
        v.resonance.store (0.1f);
        int k = 0;
        auto s = renderVoice (sr, runSeconds, { 0.0, 0.1, 0.2, 0.3, 0.4, 0.5, 0.6, 0.7 },
                              [&] { v.cutoffHz.store ((k++ % 2) ? 8000.0f : 2000.0f); v.trigger(); },
                              [&] (float* o, int n) { v.renderAdd (o, n); });
        expect ("Hi-Hat 2 <-> 8 kHz @ " + rateName (sr), stable (s, 2.0), describe (s));
    }
}

double modalPeak (double sr, int set, double firstHz, double secondHz, double gapSeconds, double ring)
{
    ModalBank m;
    m.prepare (sr);
    m.strike (set, firstHz, ring, 1.0);
    for (int i = 0; i < (int) (gapSeconds * sr); ++i)
        m.process();
    m.strike (set, secondHz, ring, 1.0);
    double peak = 0.0;
    for (int i = 0; i < (int) (sr / 10); ++i)
        peak = std::max (peak, std::abs (m.process()));
    return peak;
}

void contractModalSamePitch()
{
    // A same-pitch restrike may build up (physical), but stays well under 2x a single strike.
    std::cout << "modal bank, same-pitch restrike (Skin, ring 0.25 s, 100 ms gap)\n";
    for (double sr : rates)
    {
        double single = modalPeak (sr, 2, 440.0, 440.0, 10.0, 0.25);   // first strike fully decayed
        double again = modalPeak (sr, 2, 440.0, 440.0, 0.1, 0.25);
        expect ("440 -> 440 Hz @ " + rateName (sr), again < 2.0 * single,
                "peak " + juce::String (again, 3) + " vs single " + juce::String (single, 3));
    }
}

// ---- known failures --------------------------------------------------------

void contractPercFilter()
{
    // Phase 1: TPT filter, stable at every cutoff the knob can reach.
    std::cout << "Perc filter across the cutoff range\n";
    percCase ("16 kHz, drive 0.1", 16000.0f, 0.1f, 2.0);
    percCase ("16 kHz, drive 0 (TESTS.md production case)", 16000.0f, 0.0f, 10.0);
    for (float fc : { 40.0f, 500.0f, 4000.0f, 10000.0f, 12000.0f, 18000.0f, 19990.0f })
        percCase (juce::String ((int) fc) + " Hz, drive 0", fc, 0.0f, 2.0);
    // bypass boundary (filter switches off at >= 19999 Hz): no jump in level
    percCase ("19998 Hz (last filtered), drive 0", 19998.0f, 0.0f, 2.0);
    percCase ("19999 Hz (bypass), drive 0", 19999.0f, 0.0f, 2.0);
}

void knownFilterInstability()
{
    // Chamberlin SVF, f = min(2 sin(pi fc / sr), 1.9), q = 1 - res: stable only
    // while f^2 + 2 f q < 4 (DESIGN_REVIEW.md, "Verified DSP findings" 1).
    // Expected: 44.1 and 48 kHz fail, 96 kHz passes.
    std::cout << "Chamberlin filters in their unstable region\n";
    hihatCase ("12 kHz res 0.1", 12000.0f, 0.1f, 2.0);
    kickCase ("10 kHz res 0", 10000.0f, 0.0f, 2.0);
    skankCase ("15 kHz res 0.1", 15000.0f, 0.1f, 2.0);
    bassCase ("Analog 4 kHz res 0.1, +36 st (key tracking)", BassEngine::Analog, 4000.0f, 0.1f, 36, 2.0);
}

void contractPercIntoDelay()
{
    // Engine path (was a known failure before the Phase 1 Perc filter fix): Perc overflowed with Drive 0, its delay send is 0, but
    // inf * 0 = NaN reaches DubDelay. After the Perc filter is switched off,
    // the master must be finite again within 3 s, without a reload.
    std::cout << "Perc overflow with zero delay send, through AudioEngine\n";
    for (double sr : { 44100.0, 48000.0 })
    {
        AudioEngine engine;
        engine.prepare (sr, blockSize);
        engine.perc.cutoffHz.store (16000.0f);
        engine.perc.drive.store (0.0f);
        engine.mix[(size_t) RawDub::VoiceId::Perc].sends[0].store (0.0f);
        juce::AudioBuffer<float> buffer (2, blockSize);
        long badDuring = 0, badAfter = 0;
        engine.requestManualPercTrigger();
        for (int pos = 0; pos < (int) sr; pos += blockSize)
        {
            buffer.clear();
            engine.renderNextBlock (buffer, blockSize);
            for (int i = 0; i < blockSize; ++i)
                if (! std::isfinite (buffer.getSample (0, i))) ++badDuring;
        }
        engine.perc.cutoffHz.store (20000.0f);
        for (int pos = 0; pos < (int) (4 * sr); pos += blockSize)
        {
            buffer.clear();
            engine.renderNextBlock (buffer, blockSize);
            if (pos >= (int) sr)   // allow 1 s to settle
                for (int i = 0; i < blockSize; ++i)
                    if (! std::isfinite (buffer.getSample (0, i))) ++badAfter;
        }
        expect ("master finite while Perc overflows @ " + rateName (sr), badDuring == 0,
                juce::String (badDuring) + " non-finite master samples in 1 s");
        expect ("master recovers without reload @ " + rateName (sr), badAfter == 0,
                juce::String (badAfter) + " non-finite master samples in the last 3 s");
    }
}

// Renders DubDelay for `seconds`; `send` returns the send sample for an
// absolute sample index. Returns the output.
std::vector<float> runDelay (DubDelay& d, double sr, double seconds, const std::function<float (int)>& send)
{
    const int total = (int) std::llround (seconds * sr);
    std::vector<float> in ((size_t) blockSize), out ((size_t) total, 0.0f);
    for (int pos = 0; pos < total; pos += blockSize)
    {
        int n = std::min (blockSize, total - pos);
        for (int i = 0; i < n; ++i)
            in[(size_t) i] = send (pos + i);
        d.process (out.data() + pos, in.data(), n, delayFeedback, delayTone, delayDrive, delayWet, delayTimeMs);
    }
    return out;
}

double peakIn (const std::vector<float>& x, int from, int to)
{
    double p = 0.0;
    for (int i = std::max (0, from); i < std::min ((int) x.size(), to); ++i)
        p = std::max (p, (double) std::abs (x[(size_t) i]));
    return p;
}

void knownDelayRecovery()
{
    // One Inf sample into the send at t = 0. The delay must be finite again
    // after 2 s and, when a fresh unit impulse is sent at t = 3 s, must give
    // back its first echo at t = 3 s + Time with the same level (within 1 dB)
    // as a delay that never saw the Inf. Checks, per rate: finite after 2 s,
    // and the echo matches the clean reference.
    std::cout << "DubDelay after one injected Inf, then a fresh impulse\n";
    for (double sr : rates)
    {
        const int impulseAt = (int) (3.0 * sr);
        const int echoAt = impulseAt + (int) std::llround (delayTimeMs * 0.001 * sr);
        const int window = (int) (0.02 * sr);   // +-20 ms around the expected echo

        DubDelay clean;
        clean.prepare (sr);
        auto ref = runDelay (clean, sr, 4.0, [&] (int i) { return i == impulseAt ? 1.0f : 0.0f; });
        double refEcho = peakIn (ref, echoAt - window, echoAt + window);

        DubDelay hit;
        hit.prepare (sr);
        auto out = runDelay (hit, sr, 4.0, [&] (int i)
        {
            if (i == 10) return std::numeric_limits<float>::infinity();
            return i == impulseAt ? 1.0f : 0.0f;
        });
        long bad = 0;
        for (int i = (int) (2.0 * sr); i < (int) out.size(); ++i)
            if (! std::isfinite (out[(size_t) i])) ++bad;
        double echo = peakIn (out, echoAt - window, echoAt + window);
        double db = (echo > 0.0 && refEcho > 0.0) ? 20.0 * std::log10 (echo / refEcho) : -999.0;

        expect ("finite again after 2 s @ " + rateName (sr), bad == 0, juce::String (bad) + " non-finite samples from 2 s on");
        expect ("fresh impulse echoes again @ " + rateName (sr),
                std::isfinite (echo) && refEcho >= minPeak && std::abs (db) <= 1.0,
                "echo peak " + juce::String (echo, 4) + " vs clean " + juce::String (refEcho, 4)
                    + (std::isfinite (db) && db > -999.0 ? " (" + juce::String (db, 2) + " dB)" : juce::String()));
    }
}

void contractSilenceIsRejected()
{
    // Guard self-check: a voice rendering nothing must FAIL the stability
    // criterion, so a muted or broken voice can't pass by being silent.
    std::cout << "stability criterion rejects a silent voice\n";
    for (double sr : rates)
    {
        PercSynth v;
        v.prepare (sr);
        // gain 0 = what a strip at volume 0 (or muted) hands the synth
        auto s = renderVoice (sr, runSeconds, fourHits, [&] { v.trigger(); }, [&] (float* o, int n) { v.renderAdd (o, n, 0.0); });
        expect ("Perc at volume 0 is not 'stable' @ " + rateName (sr), ! stable (s, 2.0), describe (s));
    }
}

void contractDelayEcho()
{
    // The clean reference itself: an impulse gives an audible first echo at Time.
    std::cout << "DubDelay echo of a unit impulse (clean)\n";
    for (double sr : rates)
    {
        DubDelay d;
        d.prepare (sr);
        auto out = runDelay (d, sr, 1.0, [] (int i) { return i == 0 ? 1.0f : 0.0f; });
        const int echoAt = (int) std::llround (delayTimeMs * 0.001 * sr);
        const int window = (int) (0.02 * sr);
        double echo = peakIn (out, echoAt - window, echoAt + window);
        double early = peakIn (out, window, echoAt - window);
        expect ("first echo at " + juce::String (delayTimeMs, 0) + " ms @ " + rateName (sr),
                echo >= minPeak && early < 0.1 * echo,
                "echo peak " + juce::String (echo, 4) + ", before it " + juce::String (early, 4));
    }
}

void knownModalRetune()
{
    // Retuning a ringing mode downward scales its residual by ~f_old/f_new
    // (state kept, coefficients replaced). Bound: no more than 1.25x the
    // same-pitch restrike at the same spacing.
    std::cout << "modal bank, downward retune while ringing (Skin, ring 0.25 s, 100 ms gap)\n";
    for (double sr : rates)
    {
        double same = modalPeak (sr, 2, 440.0, 440.0, 0.1, 0.25);
        for (double to : { 110.0, 60.0 })
        {
            double retuned = modalPeak (sr, 2, 440.0, to, 0.1, 0.25);
            expect ("440 -> " + juce::String ((int) to) + " Hz @ " + rateName (sr), retuned <= 1.25 * same,
                    "peak " + juce::String (retuned, 3) + " vs same-pitch " + juce::String (same, 3));
        }
    }
}

void knownStaleModes()
{
    // Wood (6 modes) -> Block (3 modes) -> long wait -> Wood at zero gain.
    // Block decays fully; slots 4-6 must not come back with old state.
    std::cout << "modal bank, stale slots after a smaller mode set\n";
    for (double sr : rates)
    {
        ModalBank m;
        m.prepare (sr);
        m.strike (0, 330.0, 0.3, 1.0);
        for (int i = 0; i < (int) (0.1 * sr); ++i) m.process();
        m.strike (3, 330.0, 0.3, 1.0);
        for (int i = 0; i < (int) (5.0 * sr); ++i) m.process();
        m.strike (0, 330.0, 0.3, 0.0);
        double peak = 0.0;
        for (int i = 0; i < (int) (0.1 * sr); ++i) peak = std::max (peak, std::abs (m.process()));
        expect ("Wood -> Block -> Wood (gain 0) @ " + rateName (sr), peak < 1e-3, "peak " + juce::String (peak, 4));
    }
}
}

// Renders every demo for `seconds`, calling renderNextBlock exactly as the
// audio device would (flag set around it), while a message-thread stand-in
// pushes live triggers and mutes between blocks. Allocation inside the
// flagged region must be zero.
// S12: a drum slot changes engine while playing. The cut is covered, so the
// output has no jump bigger than clickLimit (full scale 1.0; a 40 Hz kick at
// full level moves about 0.006 per sample), nothing is non-finite or beyond
// the stability peak, and the audio thread allocates nothing.
void contractDrumEngineSwitch()
{
    std::cout << "drum engine switch while playing\n";
    constexpr double sr = 48000.0;
    constexpr int block = 64;
    constexpr double clickLimit = 0.05;
    AudioEngine engine;
    engine.prepare (sr, block);
    engine.setTempoBpm (120.0);                        // 6000 samples per step
    for (int v = 0; v < numVoices; ++v)
        for (int slot = 0; slot < AudioEngine::bankSize; ++slot)
            engine.stepsAt ((VoiceId) v, slot).clearAll();
    for (int step : { 0, 4, 8, 12 })
    {
        engine.stepsAt (VoiceId::Kick, 0).setOn (step, true);
        engine.stepsAt (VoiceId::Snare, 0).setOn (step + 2, true);
    }
    engine.publishAllPatterns();
    engine.play();

    juce::AudioBuffer<float> buffer (2, block);
    const int blocksPerBar = 24000 / block;            // one bar = 4 steps' worth of kicks (every 4th step)
    double previous = 0.0, worstJump = 0.0, peak = 0.0;
    long nonFinite = 0;
    audioThreadAllocations.store (0);
    int switches = 0;
    for (int bar = 0; bar < 40; ++bar)
        for (int b = 0; b < blocksPerBar; ++b)
        {
            if (b == 32)                               // 2048 samples after a hit: ringing
            {
                const auto next = (DrumEngine) ((bar + 1) % numDrumEngines);
                engine.setDrumEngine (VoiceId::Kick, next);
                ++switches;
            }
            buffer.clear();
            inAudioCallback = true;
            engine.renderNextBlock (buffer, block);
            inAudioCallback = false;
            if (b >= 32 && b <= 34)
                for (int i = 0; i < block; ++i)
                {
                    const double x = buffer.getSample (0, i);
                    if (! std::isfinite (x)) { ++nonFinite; continue; }
                    worstJump = std::max (worstJump, std::abs (x - previous));
                    peak = std::max (peak, std::abs (x));
                    previous = x;
                }
            else if (b > 0)
                previous = buffer.getSample (0, block - 1);
        }
    expect ("engine switches happened", switches == 40, juce::String (switches));
    expect ("no non-finite sample across the switches", nonFinite == 0, juce::String (nonFinite));
    expect ("peak across the switches is within the stability limit", peak < 2.0, juce::String (peak, 4));
    expect ("no jump above the click limit " + juce::String (clickLimit) + " across 40 switches", worstJump <= clickLimit, "worst jump " + juce::String (worstJump, 4));
    expect ("zero audio-thread allocations across 40 switches", audioThreadAllocations.load() == 0, juce::String (audioThreadAllocations.load()));
}

// S13: x8 rolls at 140 BPM (a hit every 13.4 ms) on every drum engine, with
// the other drum slots rolling too: nothing non-finite, nothing beyond the
// stability peak, no sample-to-sample jump above rollJumpLimit, no refused
// roll hit, and no audio-thread allocation.
std::array<double, numDrumEngines> contractRollsAt (int rollForTest, int slots)
{
    std::array<double, numDrumEngines> jumps {};
    std::cout << "x8 rolls at 140 BPM on every drum engine\n";
    constexpr double sr = 48000.0;
    constexpr int block = 64;
    for (int eng = 0; eng < numDrumEngines; ++eng)
    {
        AudioEngine engine;
        engine.prepare (sr, block);
        engine.setTempoBpm (140.0);
        for (int slot = 0; slot < slots; ++slot)
        {
            const auto v = drumSlotVoice (slot);
            engine.setDrumEngine (v, (DrumEngine) ((eng + slot) % numDrumEngines));
            auto& p = engine.stepsAt (v, 0);
            p.clearAll();
            p.setActiveLength (16);
            for (int step = 0; step < 16; step += 2)
            {
                p.setOn (step, true);
                p.setRoll (step, rollForTest);
                p.setLevel (step, StepLevel::Accent);
            }
        }
        engine.publishAllPatterns();
        engine.play();
        juce::AudioBuffer<float> buffer (2, block);
        double previous = 0.0, worstJump = 0.0, peak = 0.0;
        long nonFinite = 0;
        audioThreadAllocations.store (0);
        for (int b = 0; b < (int) (6.0 * sr / block); ++b)
        {
            buffer.clear();
            inAudioCallback = true;
            engine.renderNextBlock (buffer, block);
            inAudioCallback = false;
            for (int i = 0; i < block; ++i)
            {
                const double x = buffer.getSample (0, i);
                if (! std::isfinite (x)) { ++nonFinite; continue; }
                worstJump = std::max (worstJump, std::abs (x - previous));
                peak = std::max (peak, std::abs (x));
                previous = x;
            }
        }
        const juce::String name = juce::String (slots) + " slots, roll x" + juce::String (rollForTest) + ", engine rotation " + juce::String (eng);
        expect (name + ": no non-finite sample", nonFinite == 0, juce::String (nonFinite));
        expect (name + ": peak within the stability limit", peak < 2.0 && peak > minPeak, juce::String (peak, 4));
        jumps[(size_t) eng] = worstJump;
        expect (name + ": no refused roll hit", engine.getRollRefusedCount() == 0, juce::String (engine.getRollRefusedCount()));
        expect (name + ": zero audio-thread allocations", audioThreadAllocations.load() == 0, juce::String (audioThreadAllocations.load()));
    }
    return jumps;
}

// The click limit for rolls is relative: the same four-drum pattern played
// without rolls already has hard noise onsets (worst jump about 1.4-1.6 across
// the master limiter), so a roll must not add more than 10% on top of it.
void contractRolls()
{
    const auto plain = contractRollsAt (1, 4);
    const auto rolled = contractRollsAt (8, 4);
    contractRollsAt (8, numDrumSlots);   // all sixteen slots: finite, bounded, nothing refused, no allocation
    for (int eng = 0; eng < numDrumEngines; ++eng)
        expect ("x8 on engine rotation " + juce::String (eng) + ": worst jump no more than 10% above the unrolled pattern",
                rolled[(size_t) eng] <= plain[(size_t) eng] * 1.1, "unrolled " + juce::String (plain[(size_t) eng], 4) + ", x8 " + juce::String (rolled[(size_t) eng], 4));
}

void realtimeNoAllocation (const juce::File& dir)
{
    std::cout << "audio thread performs no heap allocation (demos in " << dir.getFullPathName() << ")\n";
    auto demos = dir.findChildFiles (juce::File::findFiles, false, "*.json");
    demos.sort();
    expect ("demos found", demos.size() >= 3, juce::String (demos.size()) + " file(s)");

    // Guard self-check: the counter must see an allocation made inside the
    // flagged region, and ignore one outside it (same idea as
    // contractSilenceIsRejected: a broken instrument can't pass by counting nothing).
    {
        audioThreadAllocations.store (0);
        void* outside = ::operator new (16);
        const long outsideCount = audioThreadAllocations.load();
        inAudioCallback = true;
        void* inside = ::operator new (16);
        inAudioCallback = false;
        const long insideCount = audioThreadAllocations.load();
        ::operator delete (outside);
        ::operator delete (inside);
        expect ("counter ignores allocations outside the audio callback", outsideCount == 0, juce::String (outsideCount));
        expect ("counter sees an allocation inside the audio callback", insideCount == 1, juce::String (insideCount));
    }

    constexpr double sr = 48000.0;
    constexpr int block = 512;
    constexpr double seconds = 20.0;
    for (const auto& f : demos)
    {
        AudioEngine engine;
        if (! ProjectIO::load (engine, f))
        {
            expect (f.getFileName() + " loads", false, "load failed");
            continue;
        }
        engine.prepare (sr, block);
        engine.requestPlaySong();
        engine.play();

        juce::AudioBuffer<float> buffer (2, block);
        const int blocks = (int) (seconds * sr / block);
        audioThreadAllocations.store (0);
        long blocksWithAllocation = 0;
        for (int b = 0; b < blocks; ++b)
        {
            // message-thread activity, outside the flagged region
            if (b % 9 == 0)  engine.requestTrigger ((VoiceId) ((b / 9) % numVoices), (b * 37) % block);
            // S8: republish every voice's pattern so the audio thread swaps its copies (inside the flagged region)
            if (b % 7 == 0)  engine.publishAllPatterns();
            if (b % 40 == 0) engine.setMuted ((VoiceId) ((b / 40) % numVoices), (b / 40) % 2 == 0, (b * 11) % block);

            const long before = audioThreadAllocations.load();
            buffer.clear();
            inAudioCallback = true;
            engine.renderNextBlock (buffer, block);
            inAudioCallback = false;
            if (audioThreadAllocations.load() != before)
                ++blocksWithAllocation;
        }
        expect (f.getFileName() + ": the audio thread swapped published patterns while rendering", engine.getPatternSwapCount() > 100,
                juce::String (engine.getPatternSwapCount()) + " swaps");
        expect (f.getFileName() + ": zero allocations in " + juce::String (blocks) + " blocks",
                audioThreadAllocations.load() == 0,
                juce::String (audioThreadAllocations.load()) + " allocation(s) in " + juce::String (blocksWithAllocation) + " block(s)");
    }

    // S11: the same with continuous lanes on (the control grid splits the chunks), at 64-frame blocks
    if (! demos.isEmpty())
    {
        AudioEngine engine;
        if (ProjectIO::load (engine, demos[0]))
        {
            engine.prepare (sr, 64);
            for (int l = 0; l < 6; ++l)
                engine.addContinuousParam ((VoiceId) (l % numVoices), 0);
            engine.requestPlaySong();
            engine.play();
            juce::AudioBuffer<float> buffer (2, 64);
            audioThreadAllocations.store (0);
            for (int b = 0; b < (int) (10.0 * sr / 64); ++b)
            {
                if (b % 7 == 0)
                    engine.publishAllPatterns();
                buffer.clear();
                inAudioCallback = true;
                engine.renderNextBlock (buffer, 64);
                inAudioCallback = false;
            }
            expect (demos[0].getFileName() + ": zero allocations with 6 continuous lanes at 64 frames",
                    audioThreadAllocations.load() == 0, juce::String (audioThreadAllocations.load()) + " allocation(s)");
        }
    }
}

int main (int argc, char** argv)
{
    juce::String group = argc > 1 ? juce::String (argv[1]) : "contract";
    if (group != "contract" && group != "known-failures" && group != "all" && group != "realtime")
    {
        std::cerr << "usage: RawDubRegressions [contract|known-failures|all] | realtime <demo-dir>\n";
        return 2;
    }
    if (group == "realtime")
    {
        if (argc < 3)
        {
            std::cerr << "usage: RawDubRegressions realtime <demo-dir>\n";
            return 2;
        }
        std::cout << "== realtime (must pass)\n";
        realtimeNoAllocation (juce::File (argv[2]));
        std::cout << "\n" << (checks - failures) << " of " << checks << " checks passed\n";
        return failures == 0 ? 0 : 1;
    }

    if (group == "contract" || group == "all")
    {
        std::cout << "== contract (must pass)\n";
        contractSilence();
        contractDemoSettings();
        contractPercFilter();
        contractPercIntoDelay();
        contractCutoffJumps();
        contractModalSamePitch();
        contractSilenceIsRejected();
        contractDelayEcho();
        contractDrumEngineSwitch();
        contractRolls();
    }
    if (group == "known-failures" || group == "all")
    {
        std::cout << "== known failures (expected to fail until their fix)\n";
        knownFilterInstability();
        knownDelayRecovery();
        knownModalRetune();
        knownStaleModes();
    }

    std::cout << "\n" << (checks - failures) << " of " << checks << " checks passed\n";
    return failures == 0 ? 0 : 1;
}
