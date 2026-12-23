// RawDubBassLab - offline experimental renderer for the Bass V2 envelope / register-timbre / Sub Lock study. NOT production code.
// It reproduces BassVoice (Source/BassVoice.cpp: 3 ms attack, hold = Length, 100 ms release, 8 ms choke, legato hold restart, Settle, Glide, accent push)
// on the experimental voice copy Tools/lab/bassv2_lab_voice.h, and adds experimental envelopes, filters and lock variants. With the default
// settings (env=0, lockMix=1, compAlpha=1, no filter) it is the production algorithm (verified against RawDubBassParity renders in Tools/analysis/lab_verify.py).
//
//   RawDubBassLab <score.txt> <out.wav>
// score: lines "key value" (globals) and "note t gate freq level [k=v ...]" (seconds, Hz). Globals (slider units as in the UI unless noted):
//   sr, seconds, Weight Grit Fold Focus Metal MetalRatio Instability Settle(cents) Speed(ms) Glide(ms) Drift ignored, AccentMetalFold AccentFocus AccentDecay
//   env 0|1|2 : 0 production, 1 attack/decay/release (B), 2 = 1 with the envelope continuing across legato notes (C)
//   atk_ms, atk_shape (0 raised cosine, 1 linear, 2 exponential), dec_db_s (natural decay in the held part, 0 = sustain), dec_floor_db (decay stops there),
//   dec_shape (0 exponential = constant dB/s, 1 linear in amplitude), rel_ms, rel_shape (0 cosine, 1 exponential),
//   relift (0..1, env 2: fraction of the decay restored at each legato note), retrig (0 choke 8 ms + voice reset as production, 1 re-attack from the current level, voice keeps running)
//   tone tone_to tone_t0 tone_dur tone_smooth_ms: Bass V3 Tone (u 0..1, log 80 Hz - 12.8 kHz over u 0..0.98, Open above = bypass), 4th-order TPT state-variable low-pass after the lock;
//   u ramps linearly from tone to tone_to between tone_t0 and tone_t0+tone_dur (seconds); tone_smooth_ms = one-pole smoothing of u (production live-knob smoothing is 5 ms); 5 ms crossfade to/from Open. Absent = no Tone (today's sound).
//   lp_pre_hz lp_post_hz (4th-order low-pass ahead of / after the Sub Lock), lp_k (tracking exponent: fc = hz * (f0/lp_ref)^k), lp_ref
//   pdW pdG (Weight / Grit slider change per octave above pd_ref), pd_ref
//   lockMix compAlpha (Sub Lock variants), gain (output scale; 1 = production voiceGain * 0.85-step level)
// note options: legato=1, accent=1, W= G= F= M= (slider overrides), level=
#include <algorithm>
#include <cstdint>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <cmath>
#include <string>
#include <vector>
#include <map>
#include <sstream>
#include <fstream>
#include <iostream>
#include "lab/bassv2_lab_voice.h"

using namespace RawDub::bassv2;

struct Note { double t, gate, freq; double level = 1.0; bool legato = false, accent = false; std::map<std::string, double> o; };

static std::map<std::string, double> G;
static double g (const char* k, double d) { auto it = G.find (k); return it == G.end() ? d : it->second; }

struct LP4 { Biquad a, b; double fc = 0; void set (double f, double fs) { if (std::fabs (f - fc) < 1e-3) return; fc = f; a.design (false, std::min (f, 0.45 * fs), fs, 0.54119610014619698); b.design (false, std::min (f, 0.45 * fs), fs, 1.3065629648763766); } double tick (double x) { return b.tick (a.tick (x)); } };

// Bass V3 Tone: log taper and TPT (Zavalishin) state-variable pair (Butterworth 4th order). Stable under per-tick coefficient changes (the biquad pair spikes on large steps, see Tools/analysis/arch_tone_design.py).
static double toneHz (double u) { const double fLo = 80.0, fHi = 12800.0, uOpen = 0.98; return fLo * std::pow (fHi / fLo, std::min (1.0, u / uOpen)); }
struct ToneLP
{
    double s1[2] = { 0, 0 }, s2[2] = { 0, 0 }, g = 0, a1[2] = { 0, 0 }, mix = 1.0; bool primed = false;
    static constexpr double kk[2] = { 1.8477590650225735, 0.7653668647301796 };   // 1/Q of the two Butterworth sections (Q 0.5412, 1.3066)
    void set (double fc, double fs) { g = std::tan (3.141592653589793 * std::min (fc, 0.45 * fs) / fs); for (int i = 0; i < 2; ++i) a1[i] = 1.0 / (1.0 + g * (g + kk[i])); }
    double tick (double x) { double v = x; for (int i = 0; i < 2; ++i) { const double v3 = v - s2[i], v1 = a1[i] * (s1[i] + g * v3), v2 = s2[i] + g * v1; s1[i] = 2 * v1 - s1[i]; s2[i] = 2 * v2 - s2[i]; v = v2; } return v; }
};

int main (int argc, char** argv)
{
    if (argc < 3) { std::puts ("usage: RawDubBassLab score.txt out.wav"); return 1; }
    std::ifstream in (argv[1]);
    std::vector<Note> notes; std::string line;
    while (std::getline (in, line))
    {
        std::istringstream ss (line); std::string k; ss >> k;
        if (k.empty() || k[0] == '#') continue;
        if (k == "note")
        {
            Note n; ss >> n.t >> n.gate >> n.freq >> n.level; std::string kv;
            while (ss >> kv) { auto e = kv.find ('='); if (e == std::string::npos) continue; const std::string key = kv.substr (0, e); const double v = std::atof (kv.c_str() + e + 1);
                if (key == "legato") n.legato = v != 0; else if (key == "accent") n.accent = v != 0; else if (key == "level") n.level = v; else n.o[key] = v; }
            notes.push_back (n);
        }
        else { double v; ss >> v; G[k] = v; }
    }
    const double sr = g ("sr", 44100.0);
    const int total = (int) (g ("seconds", 10.0) * sr);
    const int envMode = (int) g ("env", 0);
    const double kVoiceGain = 0.209 * 1.9952623149688795 / 0.85;
    const double outScale = kVoiceGain * g ("gain", 1.0);
    const double atkP = 0.003, relP = 0.1, chokeTau = 0.008;       // production
    const double atkE = g ("atk_ms", 3.0) / 1000.0, relE = g ("rel_ms", 100.0) / 1000.0;
    const int atkShape = (int) g ("atk_shape", 0), relShape = (int) g ("rel_shape", 0), decShape = (int) g ("dec_shape", 0);
    const double decDbS = g ("dec_db_s", 0.0), decFloor = g ("dec_floor_db", -60.0), relift = g ("relift", 0.0);
    const int retrig = (int) g ("retrig", 0);
    const double lpPreHz = g ("lp_pre_hz", 0.0), lpPostHz = g ("lp_post_hz", 0.0), lpK = g ("lp_k", 0.0), lpRef = g ("lp_ref", 55.0);
    const double pdW = g ("pdW", 0.0), pdG = g ("pdG", 0.0), pdRef = g ("pd_ref", 43.65);
    const double glideMs = g ("Glide", 0.0), settleC = g ("Settle", 0.0), settleTau = std::max (0.005, g ("Speed", 100.0) / 1000.0);
    const double accDecay = std::max (0.005, g ("AccentDecay", 150.0) / 1000.0);

    Voice<true> voice; voice.prepare (sr);
    LP4 post;
    const bool toneOn = G.count ("tone") > 0; const double toneU0 = g ("tone", 1.0), toneU1 = g ("tone_to", toneU0), toneT0 = g ("tone_t0", 0.0), toneDur = std::max (1e-6, g ("tone_dur", 1e-6)), toneSmoothMs = g ("tone_smooth_ms", 0.0);
    ToneLP toneF; double toneUs = toneU0, toneFc = 0; double toneMix = toneU0 >= 0.98 ? 0.0 : 1.0;
    std::vector<float> out ((size_t) total, 0.f);
    std::vector<float> envOut ((size_t) total, 0.f);

    // state
    bool active = false, choking = false; double t = 0, hold = 0, chokeT = 0, chokeStart = 0, ampNow = 0, relStartAmp = 1, level = 1;
    double dT = 0;                        // decay clock (s of held time since the last full level)
    double freq = 55, glideF = 55, noteAge = 0, gainNow = 1, relT = -1, atkStartAmp = 0;
    bool accentOn = false; double accAge = 0, accMF = 0, accF = 0, accG = 0;
    Note cur, pend; bool havePend = false; size_t ni = 0;
    float tickBuf[kTick]; int tickPos = kTick;
    std::map<std::string, double> ov;

    auto startNote = [&] (const Note& n, bool reset)
    {
        cur = n; ov = n.o;
        if (reset) { voice.reset(); tickPos = kTick; }
        active = true; choking = false; t = 0; relT = -1; atkStartAmp = reset ? 0.0 : ampNow; dT = 0; noteAge = 0;
        freq = n.freq; hold = std::max (0.02, n.gate); level = n.level; gainNow = level;
        glideF = freq;
        if (n.accent) { accentOn = true; accAge = 0; accMF = std::min (1.0, g ("AccentMetalFold", 0)); accF = std::min (1.0, g ("AccentFocus", 0)); accG = 0.25 * std::min (1.0, 16.0 * std::max (accMF, accF)); }
    };

    auto timbre = [&] (const char* key, const char* okey, double dflt) { auto it = ov.find (okey); return it != ov.end() ? it->second : g (key, dflt); };

    for (int i = 0; i < total; ++i)
    {
        const double ts = i / sr;
        while (ni < notes.size() && notes[ni].t <= ts + 1e-12)
        {
            const Note& n = notes[ni++];
            if (active && ! choking && n.legato && t < (envMode ? atkE : atkP) + hold && retrig != 1 && relT < 0)
            {
                // legato: keep the voice running, move to the new pitch (Glide), restart the hold (production); env 2 keeps the envelope's evolution
                cur = n; ov = n.o; freq = n.freq; level = n.level;
                const double a = envMode ? atkE : atkP;
                if (envMode == 2) { hold = (t - a) + std::max (0.02, n.gate); dT *= (1.0 - relift); }
                else { if (t > a) t = a; hold = std::max (0.02, n.gate); dT = 0; }
                if (n.accent) { accentOn = true; accAge = 0; accMF = std::min (1.0, g ("AccentMetalFold", 0)); accF = std::min (1.0, g ("AccentFocus", 0)); accG = 0.25 * std::min (1.0, 16.0 * std::max (accMF, accF)); }
            }
            else if (active && retrig == 1 && ! choking)
            {
                startNote (n, false);           // re-attack from the current level, the oscillator and the lock keep running
            }
            else if (active)
            {
                choking = true; chokeStart = ampNow; chokeT = 0; pend = n; havePend = true;
            }
            else startNote (n, true);
        }
        if (! active) continue;

        if (tickPos >= kTick)
        {
            const double dt = (double) kTick / sr;
            if (glideF != freq) glideF += (freq - glideF) * (glideMs > 0 ? 1.0 - std::exp (-dt / (glideMs / 1000.0 / 3.0)) : 1.0);
            double f0 = glideF;
            if (settleC != 0.0) f0 *= std::pow (2.0, settleC * std::exp (-noteAge / settleTau) / 1200.0);
            noteAge += dt;
            const double oct = std::log2 (glideF / pdRef);
            Targets tg;
            tg.f0 = f0;
            tg.b = weightBias ((float) std::clamp (timbre ("Weight", "W", 0.216) + pdW * oct, 0.0, 1.0));
            tg.g = (float) std::clamp (timbre ("Grit", "G", 0.4) + pdG * oct, 0.0, 1.0);
            tg.w = foldDepth ((float) timbre ("Fold", "F", 0.0));
            tg.f = focusDepth ((float) g ("Focus", 0.0));
            tg.I = metalIndex ((float) timbre ("Metal", "M", 0.0));
            tg.sigma = instability ((float) g ("Instability", 0.0));
            tg.R = (float) std::clamp (g ("MetalRatio", 1.41), 1.0, 8.0);
            if (accentOn)
            {
                const float d = (float) std::exp (-accAge / accDecay);
                tg.I += 0.50f * (float) accMF * d; tg.w += 0.12f / 0.9f * (float) accMF * d; tg.f += 0.25f * (float) accF * d; tg.g = std::min (1.0f, tg.g + (float) accG * d);
                accAge += dt; if (d < 1e-4f) accentOn = false;
            }
            tg.lockMix = (float) g ("lockMix", 1.0); tg.compAlpha = (float) g ("compAlpha", 1.0);
            if (lpPreHz > 0) tg.preLp = (float) (lpPreHz * std::pow (std::max (1.0, f0) / lpRef, lpK));
            if (lpPostHz > 0) post.set (lpPostHz * std::pow (std::max (1.0, f0) / lpRef, lpK), sr);
            if (toneOn)
            {
                const double tt = (double) i / sr, ramp = std::min (1.0, std::max (0.0, (tt - toneT0) / toneDur)), uT = toneU0 + (toneU1 - toneU0) * ramp;
                if (toneSmoothMs > 0) toneUs += (1.0 - std::exp (-32.0 / (sr * toneSmoothMs * 0.001))) * (uT - toneUs); else toneUs = uT;
                toneF.set (toneHz (toneUs), sr);
            }
            voice.tick (tg, tickBuf); tickPos = 0;
        }
        double y = tickBuf[tickPos++];
        if (lpPostHz > 0) y = post.tick (y);
        if (toneOn)
        {
            const double mt = toneUs >= 0.98 ? 0.0 : 1.0, step = 1.0 / (0.005 * sr);   // 5 ms crossfade to / from Open
            toneMix += std::max (-step, std::min (step, mt - toneMix));
            const double f = toneF.tick (y);   // the filter always runs here (lab); production may skip it while Open and prime it ~30 ms before a crossfade
            if (toneMix >= 1.0) y = f; else if (toneMix > 0.0) y = y + toneMix * (f - y);   // toneMix 0 = bypass: y untouched, bit-exact with no Tone
        }

        double env;
        if (choking)
        {
            env = chokeStart * (0.5 + 0.5 * std::cos (kPi * (chokeT / chokeTau)));
            chokeT += 1.0 / sr;
            ampNow = env; out[(size_t) i] += (float) (y * env * gainNow * outScale); envOut[(size_t) i] = (float) env;
            if (chokeT >= chokeTau) { choking = false; startNote (pend, true); havePend = false; }
            continue;
        }
        if (envMode == 0)
        {
            if (t < atkP) env = 0.5 - 0.5 * std::cos (kPi * t / atkP);
            else if (t < atkP + hold) env = 1.0;
            else if (t < atkP + hold + relP) env = 0.5 + 0.5 * std::cos (kPi * ((t - atkP - hold) / relP));
            else env = 0.0;
            t += 1.0 / sr;
            if (t >= atkP + hold + relP) active = false;
        }
        else
        {
            // attack: rises from atkStartAmp to 1; held part: natural decay on the decay clock dT; release from the level at the gate end
            double a = 1.0;
            if (t < atkE) { const double x = t / atkE; a = atkShape == 0 ? 0.5 - 0.5 * std::cos (kPi * x) : (atkShape == 1 ? x : (1.0 - std::exp (-5.0 * x)) / (1.0 - std::exp (-5.0))); a = atkStartAmp + (1.0 - atkStartAmp) * a; }
            double dec = 1.0;
            if (decDbS > 0.0)
            {
                if (decShape == 0) dec = std::pow (10.0, -std::min (decDbS * dT, -decFloor) / 20.0);                       // exponential: constant dB per second
                else dec = std::max (std::pow (10.0, decFloor / 20.0), 1.0 - dT * (1.0 - std::pow (10.0, -decDbS / 20.0)));   // linear in amplitude (reaches the same level after 1 s)
            }
            const bool inHold = t < atkE + hold;
            if (inHold) { env = a * dec; relStartAmp = env; dT += 1.0 / sr; }
            else
            {
                if (relT < 0) { relT = 0; relStartAmp = ampNow; }
                const double x = std::min (1.0, relT / relE);
                env = relStartAmp * (relShape == 0 ? 0.5 + 0.5 * std::cos (kPi * x) : (std::exp (-6.0 * x) - std::exp (-6.0)) / (1.0 - std::exp (-6.0)));
                relT += 1.0 / sr;
                if (relT >= relE) { active = false; env = 0.0; }
            }
            t += 1.0 / sr;
        }
        ampNow = env;
        out[(size_t) i] += (float) (y * env * gainNow * outScale); envOut[(size_t) i] = (float) env;
    }

    // mono 32-bit float WAV, plus the envelope as a second channel for analysis
    std::ofstream f (argv[2], std::ios::binary);
    const int ch = 2; const uint32_t dataBytes = (uint32_t) total * ch * 4, rate = (uint32_t) sr;
    auto w32 = [&] (uint32_t v) { f.write ((char*) &v, 4); }; auto w16 = [&] (uint16_t v) { f.write ((char*) &v, 2); };
    f.write ("RIFF", 4); w32 (36 + dataBytes); f.write ("WAVEfmt ", 8); w32 (16); w16 (3); w16 (ch); w32 (rate); w32 (rate * ch * 4); w16 (ch * 4); w16 (32); f.write ("data", 4); w32 (dataBytes);
    for (int i = 0; i < total; ++i) { f.write ((char*) &out[(size_t) i], 4); f.write ((char*) &envOut[(size_t) i], 4); }
    return 0;
}
