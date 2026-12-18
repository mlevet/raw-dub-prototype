// P1: Bass V2 optimised C++ benchmark, accuracy check and parity dumps. Standalone (no JUCE, nothing from Source/).
//   bassv2_bench bench    [fs]            CPU: ns/sample, % of one core, per-buffer p99 for several settings and pitches
//   bassv2_bench accuracy [fs]            fast approximations vs libm (same chain): rms/peak difference, dB re the signal
//   bassv2_bench dump DIR [fs]            float32 raw renders (1 s, after 0.3 s warm-up) for the parity script, plus a glide case
//   bassv2_bench design   [fs]            halfband designs and latency
#include <chrono>
#include <cstdio>
#include <cstdlib>
#include <string>
#include <vector>
#include "bassv2_voice.h"

using namespace bassv2;
using Clock = std::chrono::steady_clock;

struct Case { const char* name; Targets t; };
static Targets T (double f0, float g, float w, float f, float I, float R, float sig, float b = 0.07f)
{
    Targets t; t.f0 = f0; t.g = g; t.w = w; t.f = f; t.I = I; t.R = R; t.sigma = sig; t.b = b; return t;
}
static std::vector<Case> cases (double f0)
{
    return {
        { "core",       T (f0, 0.4f, 0, 0, 0, 1.41f, 0) },
        { "G6",         T (f0, 0.4f, 0.04f, 0.06f, 0.2f, 1.41f, 0.05f) },
        { "G3peak",     T (f0, 0.4f, 0.12f, 0, 0.45f, 1.41f, 0) },
        { "G4peak",     T (f0, 0.4f, 0, 0.25f, 0, 1.41f, 0) },
        { "VPS6F2",     T (f0, 0.4f, 0.2f, 0.6f, 0, 1.41f, 0) },
        { "C5",         T (f0, 0.4f, 0.198f, 0, 1.0f, 1.41f, 0) },
        { "C7",         T (f0, 0.4f, 0.466f, 0, 2.0f, 2.76f, 1.0f) },
        { "everything", T (f0, 1.0f, 1.0f, 1.0f, 3.0f, 2.76f, 1.0f) },
    };
}

template <bool Fast>
static void render (Voice<Fast>& v, const Targets& t, int ticks, std::vector<float>& out)
{
    out.resize ((size_t) ticks * kTick);
    for (int i = 0; i < ticks; ++i) v.tick (t, out.data() + (size_t) i * kTick);
}

static double nowSec() { return std::chrono::duration<double> (Clock::now().time_since_epoch()).count(); }

template <bool Fast>
static void doBench (double fs, bool onlyOnePitch)
{
    std::printf ("CPU benchmark, fs %.0f Hz, fixed 8x, %s math, one voice. ns/sample (best of 5 x 4 s), %% of one core = ns/sample * fs / 1e7.\n", fs, Fast ? "fast" : "libm");
    std::printf ("Per-buffer figures: the voice processes buffers of B samples as B/32 ticks; time per buffer vs the buffer duration, 20 s of audio per cell.\n");
    const int ticksPer4s = (int) (4.0 * fs / kTick);
    for (double f0 : { 30.87, 65.41, 130.8 })
    {
        if (onlyOnePitch && f0 != 65.41) continue;
        std::printf ("-- pitch %.2f Hz\n  %-11s %9s %8s | %-17s | %-17s | %-17s\n", f0, "setting", "ns/sample", "% core", "B=64 mean/p99/max%", "B=256 mean/p99/max%", "B=512 mean/p99/max%");
        for (auto& c : cases (f0))
        {
            Voice<Fast> v; v.prepare (fs);
            std::vector<float> o;
            render (v, c.t, 200, o);                               // warm-up
            double best = 1e9;
            for (int r = 0; r < 5; ++r) { const double a = nowSec(); render (v, c.t, ticksPer4s, o); best = std::min (best, (nowSec() - a) / (ticksPer4s * kTick)); }
            std::printf ("  %-11s %9.1f %8.2f |", c.name, best * 1e9, best * fs * 100);
            for (int B : { 64, 256, 512 })
            {
                const int tpb = std::max (1, B / kTick), nb = (int) (20.0 * fs / B);
                std::vector<double> d; d.reserve ((size_t) nb);
                std::vector<float> buf ((size_t) B);
                Voice<Fast> w; w.prepare (fs); render (w, c.t, 100, o);
                for (int i = 0; i < nb; ++i)
                {
                    const double a = nowSec();
                    for (int k = 0; k < tpb; ++k) w.tick (c.t, buf.data() + (size_t) k * kTick);
                    d.push_back (nowSec() - a);
                }
                std::sort (d.begin(), d.end());
                double mean = 0; for (double x : d) mean += x; mean /= (double) d.size();
                const double dur = B / fs;
                std::printf (" %5.2f/%5.2f/%6.2f |", mean / dur * 100, d[(size_t) (0.99 * (double) d.size())] / dur * 100, d.back() / dur * 100);
            }
            std::printf ("\n");
        }
    }
}

static void doAccuracy (double fs)
{
    std::printf ("ACCURACY: the same chain with std::sin/std::tanh (reference) vs the fast approximations; difference rms and peak in dB re the signal rms (1 s after 0.3 s).\n");
    for (double f0 : { 30.87, 65.41, 130.8 })
        for (auto& c : cases (f0))
        {
            Voice<false> a; Voice<true> b; a.prepare (fs); b.prepare (fs);
            std::vector<float> ya, yb; const int n = (int) (1.3 * fs / kTick);
            render (a, c.t, n, ya); render (b, c.t, n, yb);
            double e = 0, s = 0, pk = 0;
            for (size_t i = (size_t) (0.3 * fs); i < ya.size(); ++i) { const double d = (double) ya[i] - yb[i]; e += d * d; s += (double) ya[i] * ya[i]; pk = std::max (pk, std::fabs (d)); }
            std::printf ("  %5.2f Hz %-11s rms diff %7.1f dB   peak diff %7.1f dB re rms\n", f0, c.name, 10 * std::log10 (e / s + 1e-30), 20 * std::log10 (pk / std::sqrt (s / (double) (ya.size() - (size_t) (0.3 * fs))) + 1e-30));
        }
}

static void doDesign (double fs)
{
    Voice<true> v; v.prepare (fs);
    std::printf ("halfband taps (nonzero ~ N/2): stage 8x->4x %d, 4x->2x %d, 2x->1x %d; latency %d samples at 8x = %.3f base samples = %.3f ms\n",
                 v.halfbandTaps (0), v.halfbandTaps (1), v.halfbandTaps (2), v.tauOs, v.latencySamples(), v.latencySamples() / fs * 1000);
}

static void doSoak (double fs, double seconds)
{
    // adversarial automation for `seconds` of audio: new random targets for every parameter at every tick, random pitch in 30..140 Hz changing every 0.5 s with glide
    Voice<true> v; v.prepare (fs);
    uint64_t r = 12345; auto u = [&] { r ^= r << 13; r ^= r >> 7; r ^= r << 17; return (double) (r >> 11) / 9007199254740992.0; };
    const long ticks = (long) (seconds * fs / kTick);
    Targets t; float out[kTick]; double peak = 0, f0a = 50, f0b = 50; bool finite = true; long bad = 0; double maxDrift = 0;
    for (long i = 0; i < ticks; ++i)
    {
        if (i % (long) (0.5 * fs / kTick) == 0) { f0a = f0b; f0b = 30 + 110 * u(); }
        t.f0 = f0a + (f0b - f0a) * std::min (1.0, (double) (i % (long) (0.5 * fs / kTick)) / (0.25 * fs / kTick));
        t.b = (float) (1.5 * u()); t.g = (float) u(); t.w = (float) u(); t.f = (float) u(); t.I = (float) (3 * u()); t.sigma = (float) u(); if (i % 4000 == 0) t.R = (float) (1.2 + 5 * u());
        v.tick (t, out);
        for (float s : out) { if (!std::isfinite (s)) { finite = false; ++bad; } peak = std::max (peak, (double) std::fabs (s)); }
        if (i % 100000 == 0) maxDrift = std::max (maxDrift, v.sumDrift());
    }
    maxDrift = std::max (maxDrift, v.sumDrift());
    std::printf ("SOAK %.0f s of adversarial automation: finite %s (%ld bad), peak %.3f (= %+.1f dB re A), running-sum drift vs exact %.2e (re A %.1f dB)\n", seconds, finite ? "yes" : "NO", bad, peak, 20 * std::log10 (peak / kA), maxDrift, 20 * std::log10 (maxDrift / kA + 1e-30));
}

static void dumpRaw (const std::string& path, const std::vector<float>& x, size_t from)
{
    FILE* f = std::fopen (path.c_str(), "wb");
    std::fwrite (x.data() + from, sizeof (float), x.size() - from, f);
    std::fclose (f);
}

static void doDump (const std::string& dir, double fs)
{
    for (double f0 : { 30.87, 41.20, 65.41 })
        for (auto& c : cases (f0))
        {
            Voice<true> v; v.prepare (fs); std::vector<float> o;
            render (v, c.t, (int) (1.3 * fs / kTick), o);
            char nm[256]; std::snprintf (nm, sizeof nm, "%s/%s_%.2f.f32", dir.c_str(), c.name, f0);
            dumpRaw (nm, o, (size_t) (0.3 * fs));
        }
    // glide: E1 -> C2 over 1 s on the G6 setting, then a retrigger-free hold
    {
        Voice<true> v; v.prepare (fs); std::vector<float> o; Targets t = cases (41.20)[1].t; t.sigma = 0.0f;
        const int total = (int) (3.0 * fs / kTick);
        o.resize ((size_t) total * kTick);
        for (int i = 0; i < total; ++i)
        {
            const double s = i * (double) kTick / fs;
            t.f0 = 41.20 * std::pow (65.41 / 41.20, std::min (1.0, std::max (0.0, s - 1.0)));
            v.tick (t, o.data() + (size_t) i * kTick);
        }
        dumpRaw (dir + "/glide_E1_C2.f32", o, 0);
    }
    std::printf ("dumped to %s\n", dir.c_str());
}

int main (int argc, char** argv)
{
    const std::string mode = argc > 1 ? argv[1] : "bench";
    if (mode == "dump") { doDump (argc > 2 ? argv[2] : ".", argc > 3 ? std::atof (argv[3]) : 44100.0); return 0; }
    const double fs = argc > 2 ? std::atof (argv[2]) : 44100.0;
    if (mode == "bench") { doDesign (fs); doBench<true> (fs, false); doBench<false> (fs, true); }
    else if (mode == "soak") doSoak (fs, argc > 3 ? std::atof (argv[3]) : 600.0);
    else if (mode == "accuracy") doAccuracy (fs);
    else if (mode == "design") doDesign (fs);
    return 0;
}
