// RawDubArchLab - offline experimental renderer for the comparative synthesis study (docs/architecture/BASS_SYNTHESIS_COMPARISON.md). NOT production code.
// Architectures (arch=): 3 C subtractive I (triangle/square -> 24 dB/oct low-pass), 4 D subtractive II (saw/pulse with variable width -> same filter),
//   5 E two-operator phase modulation, 6 F minimal additive (8 partials), 7 G hybrid (clean sub + separate filtered harmonic layer).
// Common chain (identical for all): note scheduler (mono, gate, legato with optional glide, 8 ms choke on retrigger) -> generator at os x the base rate (default 8x)
//   -> Kaiser halfband decimation (design verified on a dense grid, as Tools/lab/bassv2_lab_voice.h) -> optional one-cycle fundamental lock (pitch-synchronous
//   quadrature estimate, Sheet SYN-ADD-PITCHSYNC-001; target compensates the 25 Hz high-pass) -> 4th-order 25 Hz high-pass -> amplitude envelope * level * gain.
// Sheet claim IDs used: FILT-TPT-001 (TPT state-variable filter), MOD-FMPM-001 (phase modulation, separate A(t) and I(t)), OSC-BANDLIMIT-001 (oversample + measure alias),
//   ENV-SEGMENT-001 (declared segments), SYN-ADD-001 (partial phase update), SYN-ADD-PITCHSYNC-001 (lock estimate). Everything else is an experimental choice and is labelled so in the report.
//   RawDubArchLab <score.txt> <out.wav>      score: "key value" globals and "note t gate freq [level=..] [legato=1]".
#include <algorithm>
#include <chrono>
#include <cstdint>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <cmath>
#include <complex>
#include <string>
#include <vector>
#include <map>
#include <sstream>
#include <fstream>
#include <iostream>
#include "lab/bassv2_lab_voice.h"
using namespace RawDub::bassv2;

struct Note { double t, gate, freq, level = 1.0; bool legato = false; };
struct Svf   // TPT state-variable filter, Sheet FILT-TPT-001: R = 1/(2Q); h = 1/(1+2Rg+g^2); hp=(x-(2R+g)s1-s2)h; bp=g hp+s1; lp=g bp+s2; s1+=2(g hp)?  (states updated per the Sheet: s1<-g hp+bp, s2<-g bp+lp)
{
    double s1 = 0, s2 = 0, g = 0, h = 0, R = 0;
    void set (double fc, double q, double fsOs) { g = std::tan (kPi * std::min (fc, 0.45 * fsOs) / fsOs); R = 1.0 / (2.0 * q); h = 1.0 / (1.0 + 2 * R * g + g * g); }
    inline void tick (double x, double& lp, double& hp, double& bp)
    {
        hp = (x - (2 * R + g) * s1 - s2) * h; bp = g * hp + s1; lp = g * bp + s2; s1 = g * hp + bp; s2 = g * bp + lp;
    }
};

int main (int argc, char** argv)
{
    if (argc < 3) { std::puts ("usage: RawDubArchLab score.txt out.wav"); return 1; }
    std::map<std::string, double> P; std::vector<Note> notes;
    { std::ifstream f (argv[1]); std::string line;
      while (std::getline (f, line)) { std::istringstream is (line); std::string k; if (! (is >> k)) continue;
        if (k == "note") { Note n; is >> n.t >> n.gate >> n.freq; std::string kv; while (is >> kv) { auto e = kv.find ('='); if (e == std::string::npos) continue; auto key = kv.substr (0, e); double v = atof (kv.c_str() + e + 1); if (key == "level") n.level = v; else if (key == "legato") n.legato = v != 0; } notes.push_back (n); }
        else { double v; is >> v; P[k] = v; } } }
    auto g = [&] (const char* k, double d) { auto it = P.find (k); return it == P.end() ? d : it->second; };
    std::sort (notes.begin(), notes.end(), [] (const Note& a, const Note& b) { return a.t < b.t; });
    const double fs = g ("sr", 44100), secs = g ("seconds", 4); const int OS = (int) g ("os", 8), arch = (int) g ("arch", 3);
    const int total = (int) std::lround (secs * fs); const double fsOs = fs * OS;
    const int pad = 4096; const int NB = total + pad;                       // base samples generated (padding absorbs the decimator delay)
    // ---- decimator chain (log2 OS stages), same design call as the production lab voice
    int stages = 0; for (int o = OS; o > 1; o >>= 1) ++stages;
    std::vector<Halfband> hb ((size_t) std::max (stages, 1)); const int blk = 256 * OS / 8 > 0 ? 256 : 256;
    double tauOs = 0;
    { double rate = fsOs; int mult = 1; for (int s = 0; s < stages; ++s) { hb[(size_t) s].design (rate, 20000.0, 100, 0.02, 4096); tauOs += (double) mult * hb[(size_t) s].c; rate *= 0.5; mult *= 2; } }
    // ---- controls
    const double atk = g ("atk_ms", 3) * 1e-3, decDb = g ("dec_db_s", 0), rel = std::max (1e-3, g ("rel_ms", 100) * 1e-3), glideMs = g ("glide", 0) * 1e-3, lockMix = g ("lockMix", 0), lockA = g ("lockA", 1.118588687328);
    const int legCont = (int) g ("legatoCont", 1);
    const double cut = g ("cut", 400), kTr = g ("ktrack", 0), res = g ("res", 0), famt = g ("famt", 0), fdec = std::max (1e-3, g ("fdec", 150) * 1e-3), fref = g ("fref", 60);
    const double wave3 = g ("wave3", 0), triG = g ("triG", 0), sq3G = g ("sq3G", 0), evG = g ("evG", 0), evenGain = g ("evenGain", -1), mixC = g ("mixC", 0), sawMix = g ("sawMix", 1), pw0 = g ("pw", 0.5), pwAmt = g ("pwAmt", 0), pwDec = std::max (1e-3, g ("pwDec", 100) * 1e-3);
    const double ratio = g ("ratio", 1), idx0 = g ("idx0", 1), idxS = g ("idxS", 0.3), idxDec = std::max (1e-3, g ("idxDec", 100) * 1e-3), idxKT = g ("idxKT", 0);
    double aP[9]; aP[1] = 0; for (int k = 2; k <= 8; ++k) aP[k] = g (("a" + std::to_string (k)).c_str(), -99);
    const double hiDecay = g ("hiDecay", 0), hiDelay = g ("hiDelay", 0) * 1e-3, hiRise = std::max (1e-3, g ("hiRise", 10) * 1e-3), roHz = g ("ro_hz", 4000), roK = g ("ro_k", 0), evenG = g ("evenG", 0);
    const double layDb = g ("layDb", -12), layMix = g ("layMix", 0), layPw = g ("layPw", 0.3), hpRatio = g ("hpRatio", 1.5), layAtk = g ("lay_atk", 3) * 1e-3, layDec = g ("lay_dec", 0), subLevel = g ("subLevel", 1);
    const double outGain = g ("gain", 1);

    // ---- control signals at the base rate
    std::vector<double> envv ((size_t) NB, 0.0), f0v ((size_t) NB, 0.0), phv ((size_t) NB, 0.0), tnv ((size_t) NB, 0.0), lvlv ((size_t) NB, 1.0);
    {
        size_t ni = 0; bool active = false; double tStart = 0, holdEnd = 0, relT0 = 0, relV0 = 0, f0 = 40, f0t = 40, level = 1, lastV = 0, chokeT0 = -1; bool havePending = false; Note pend{};
        double phase = 0, ph0 = 0; bool released = false; (void) ph0;
        for (int i = 0; i < NB; ++i)
        {
            const double t = (double) i / fs;
            while (ni < notes.size() && notes[ni].t <= t)
            {
                const Note& n = notes[ni++];
                if (n.legato && active && ! released && t < holdEnd && chokeT0 < 0) { f0t = n.freq; holdEnd = t + n.gate; level = n.level; if (! legCont) tStart = t; }
                else if (active && lastV > 1e-4) { chokeT0 = t; pend = n; havePending = true; }
                else { tStart = t; holdEnd = t + n.gate; f0 = f0t = n.freq; level = n.level; active = true; released = false; phase = 0; }
            }
            double chokeMul = 1.0;
            if (chokeT0 >= 0) { const double x = (t - chokeT0) / 0.008; if (x >= 1) { chokeT0 = -1; if (havePending) { tStart = t; holdEnd = t + pend.gate; f0 = f0t = pend.freq; level = pend.level; active = true; released = false; phase = 0; havePending = false; } } else chokeMul = 0.5 + 0.5 * std::cos (kPi * x); }
            double v = 0, tn = t - tStart;
            if (active)
            {
                if (! released && t >= holdEnd) { released = true; relT0 = holdEnd; relV0 = lastV > 0 ? lastV : 0; }
                if (! released)
                {
                    const double att = tn < atk ? 0.5 - 0.5 * std::cos (kPi * tn / atk) : 1.0;
                    const double dec = std::max (std::pow (10.0, -60.0 / 20.0), std::pow (10.0, -decDb * std::max (0.0, tn) / 20.0));
                    v = att * dec;
                }
                else { const double x = (t - relT0) / rel; v = x >= 1 ? 0.0 : relV0 * (0.5 + 0.5 * std::cos (kPi * x)); if (x >= 1) active = false; }
                if (! released) lastV = v;
            }
            lastV = v;
            if (glideMs > 0) f0 += (f0t - f0) * (1.0 - std::exp (-1.0 / (fs * glideMs))); else f0 = f0t;
            envv[(size_t) i] = v * chokeMul; f0v[(size_t) i] = f0; tnv[(size_t) i] = active ? tn : 1e9; lvlv[(size_t) i] = level;
            phv[(size_t) i] = phase; phase += f0 / fs; phase -= std::floor (phase);
        }
    }
    // ---- generator at OS x
    std::vector<float> xo ((size_t) NB * OS, 0.f);
    Svf f1, f2, lh; const double Q1 = 0.5411961001461970, Q2 = 1.3065629648763766 * (1.0 + 4.0 * res);
    auto t0c = std::chrono::steady_clock::now();
    for (int i = 0; i < NB; ++i)
    {
        const double f0 = f0v[(size_t) i], tn = tnv[(size_t) i]; if (envv[(size_t) i] <= 1e-7 && tn > 1e8) { continue; }
        const double fe = tn < 1e8 ? std::exp (-tn / fdec) : 0.0;
        const double fc = cut * std::pow (f0 / fref, kTr) * std::pow (2.0, famt * fe);
        if (arch == 3 || arch == 4 || arch == 7) { f1.set (fc, Q1, fsOs); f2.set (fc, Q2, fsOs); }
        if (arch == 7) lh.set (std::max (20.0, hpRatio * f0), 0.7071, fsOs);
        double pw = std::min (0.5, std::max (0.02, pw0 + pwAmt * (tn < 1e8 ? std::exp (-tn / pwDec) : 0.0)));
        if (arch == 7) pw = layPw;
        const double I = (idxS + (idx0 - idxS) * (tn < 1e8 ? std::exp (-tn / idxDec) : 0.0)) * std::pow (f0 / fref, -idxKT);
        double pa[9] = { 0 };
        if (arch == 6)
        {
            for (int k = 1; k <= 8; ++k)
            {
                double a = (k == 1) ? 1.0 : std::pow (10.0, aP[k] / 20.0);
                a /= std::sqrt (1.0 + std::pow (k * f0 / (roHz * std::pow (f0 / fref, roK)), 4.0));
                if (k % 2 == 0) a *= std::pow (10.0, evenG / 20.0);
                if (k >= 2) { const double x = (tn - hiDelay) / hiRise; const double rise = x <= 0 ? 0.0 : (x >= 1 ? 1.0 : 0.5 - 0.5 * std::cos (kPi * x)); a *= rise * std::pow (10.0, -hiDecay * ((k - 1) / 7.0) * std::max (0.0, tn) / 20.0); }
                pa[k] = a;
            }
        }
        double layA = 0, layE = 0;
        if (arch == 7) { const double att = tn < layAtk ? 0.5 - 0.5 * std::cos (kPi * tn / layAtk) : 1.0; layE = att * std::pow (10.0, -layDec * std::max (0.0, tn) / 20.0); layA = std::pow (10.0, layDb / 20.0) * layE; }
        double ph = phv[(size_t) i]; const double dph = f0 / fsOs;
        for (int j = 0; j < OS; ++j)
        {
            double y = 0;
            const double p = ph - std::floor (ph);
            switch (arch)
            {
                case 3: { const double tri = 4.0 * std::fabs (p - 0.5) - 1.0; const double sq = p < 0.5 ? 1.0 : -1.0; double lp, hp, bp, lp2; const double x = (1 - mixC) * tri + mixC * sq * 0.8; f1.tick (x, lp, hp, bp); f2.tick (lp, lp2, hp, bp); y = lp2; break; }
                case 4: { const double saw = 2.0 * p - 1.0; const double pu = p < pw ? 1.0 : -1.0; double lp, hp, bp, lp2; double x = sawMix * saw + (1 - sawMix) * pu * 0.8; if (evenGain >= 0) { const double p2 = p + 0.5 - std::floor (p + 0.5), saw2 = 2.0 * p2 - 1.0; x = 0.5 * (saw - saw2) + evenGain * 0.5 * (saw + saw2); }  /* odd part of the saw (a square) + evenGain x even part of the saw: 0 = square, 1 = saw */ if (wave3 > 0) { const double p2 = p + 0.5 - std::floor (p + 0.5), saw2 = 2.0 * (p2) - 1.0; x = triG * (4.0 * std::fabs (p - 0.5) - 1.0) + sq3G * (p < 0.5 ? 1.0 : -1.0) + evG * 0.5 * (saw + saw2); }  /* common formulation: triangle + square + even part of the saw */ f1.tick (x, lp, hp, bp); f2.tick (lp, lp2, hp, bp); y = lp2; break; }
                case 5: { const double m = std::sin (2 * kPi * ratio * p + 0.0); (void) m; const double pm = I * std::sin (2 * kPi * ratio * ph); y = std::sin (2 * kPi * ph + pm); break; }
                case 6: { double s = 0; for (int k = 1; k <= 8; ++k) if (pa[k] > 1e-6) s += pa[k] * std::sin (2 * kPi * k * ph); y = s; break; }
                case 7: { const double saw = 2.0 * p - 1.0; const double pu = p < pw ? 1.0 : -1.0; const double x = (1 - layMix) * saw + layMix * pu * 0.8; double lp, hp, bp, lp2, lpa, hpa, bpa; f1.tick (x, lp, hp, bp); f2.tick (lp, lp2, hp, bp); lh.tick (lp2, lpa, hpa, bpa); y = subLevel * std::sin (2 * kPi * ph) + layA * hpa; break; }
                default: break;
            }
            xo[(size_t) i * OS + (size_t) j] = (float) y; ph += dph;
        }
    }
    const double genSec = std::chrono::duration<double> (std::chrono::steady_clock::now() - t0c).count();
    // ---- decimate
    std::vector<float> cur (xo.begin(), xo.end());
    for (int s = 0; s < stages; ++s)
    {
        std::vector<float> nxt (cur.size() / 2, 0.f); const int B = 2048;
        for (size_t p0 = 0; p0 + (size_t) B <= cur.size(); p0 += (size_t) B) hb[(size_t) s].process (cur.data() + p0, nxt.data() + p0 / 2, B);
        cur.swap (nxt);
    }
    const double dly = (OS > 1) ? tauOs / OS : 0.0;                          // decimator group delay in base samples (fractional)
    const int Dn = (int) std::floor (dly); const double dfr = dly - Dn;     // compensated with a 4-point Catmull-Rom fractional read
    const double tauRes = 0.0;
    auto rd = [&] (int k) { return (k >= 0 && k < (int) cur.size()) ? (double) cur[(size_t) k] : 0.0; };
    std::vector<double> y ((size_t) total, 0.0);
    // ---- lock + high-pass
    Biquad hp[2]; hp[0].design (true, 25.0, fs, 0.54119610014619698); hp[1].design (true, 25.0, fs, 1.3065629648763766);
    const int kMaxL = (int) (fs / 15.0) + 8; std::vector<double> rS ((size_t) kMaxL, 0.0), rC ((size_t) kMaxL, 0.0); double sumS = 0, sumC = 0; long pos = 0; int Lcur = 0;
    std::vector<float> env2 ((size_t) total, 0.f);
    for (int i = 0; i < total; ++i)
    {
        const int idx = i + Dn; double Y;
        { const double a = rd (idx - 1), b = rd (idx), c = rd (idx + 1), d = rd (idx + 2), u = dfr;
          Y = b + 0.5 * u * (c - a + u * (2 * a - 5 * b + 4 * c - d + u * (3 * (b - c) + d - a))); }
        const int ib = std::min (i, NB - 1); const double f0i = std::max (15.0, f0v[(size_t) ib]);
        double lk = 0;
        if (lockMix > 0)
        {
            const double turns = phv[(size_t) ib] + f0i * tauRes / fsOs; const double sn = std::sin (2 * kPi * turns), cn = std::cos (2 * kPi * turns);
            std::complex<double> hr = hp[0].response (f0i, fs) * hp[1].response (f0i, fs); const double hm = std::abs (hr); if (hm < 0.25) hr *= 0.25 / hm;
            const std::complex<double> DT = lockA / hr;
            const double ws = 2 * Y * sn, wc = 2 * Y * cn; const long Lt = std::max (2L, std::min ((long) kMaxL - 2, std::lround (fs / f0i)));
            rS[(size_t) (pos % kMaxL)] = ws; rC[(size_t) (pos % kMaxL)] = wc; sumS += ws; sumC += wc; ++Lcur;
            while (Lcur > Lt) { const long old = pos - Lcur + 1; sumS -= rS[(size_t) (((old % kMaxL) + kMaxL) % kMaxL)]; sumC -= rC[(size_t) (((old % kMaxL) + kMaxL) % kMaxL)]; --Lcur; }
            ++pos; const double Ds = sumS / Lcur, Dc = sumC / Lcur;
            lk = (DT.real() - Ds) * sn + (DT.imag() - Dc) * cn;
            if (envv[(size_t) ib] < 1e-6) { /* silence: the correction is multiplied by the envelope below */ }
        }
        double z = Y + lockMix * lk; z = hp[1].tick (hp[0].tick (z));
        const double e = envv[(size_t) ib]; y[(size_t) i] = z * e * lvlv[(size_t) ib] * outGain; env2[(size_t) i] = (float) e;
    }
    // ---- write: ch0 audio, ch1 envelope
    std::ofstream f (argv[2], std::ios::binary); const int ch = 2; const uint32_t dataBytes = (uint32_t) total * ch * 4, rate = (uint32_t) fs;
    auto w32 = [&] (uint32_t v) { f.write ((char*) &v, 4); }; auto w16 = [&] (uint16_t v) { f.write ((char*) &v, 2); };
    f.write ("RIFF", 4); w32 (36 + dataBytes); f.write ("WAVEfmt ", 8); w32 (16); w16 (3); w16 (ch); w32 (rate); w32 (rate * ch * 4); w16 (ch * 4); w16 (32); f.write ("data", 4); w32 (dataBytes);
    for (int i = 0; i < total; ++i) { float a = (float) y[(size_t) i], b = env2[(size_t) i]; f.write ((char*) &a, 4); f.write ((char*) &b, 4); }
    std::fprintf (stderr, "gen %.3f s for %.2f s audio (os %d)\n", genSec, secs, OS);
    return 0;
}
