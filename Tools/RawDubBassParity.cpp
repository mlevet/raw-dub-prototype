// RawDubBassParity - Bass V2 sonic parity audit (offline). Builds a RawDub project from a spec made only of what the UI can set (slider
// values, step levels, per-step decay scale, drawn curves), saves it as a normal project file and renders it through the real
// AudioEngine (play(), master stage included). Nothing here changes the engine.
//
//   (spec may name a factory "preset"; "params" then override it)
//   RawDubBassParity <spec.json> <outDir> [sampleRate]      writes <outDir>/<name>.json (project) and <outDir>/<name>.wav (engine output, left)
//
// spec: { name, bpm, length, seconds, params {Weight, Grit, ... (slider units; Tune/MetalRatio/Length/Settle/Speed/Glide/Drift/Accent* in their own units)},
//         notes [ {step, semi, accent, scale} ], curves [ {param, points [[pos, value]...]} ] }
#include <JuceHeader.h>
#include "../Source/AudioEngine.h"
#include "../Source/ProjectIO.h"
#include "../Source/InstrumentPreset.h"
#include "../Source/BassVoice.h"
#include <iostream>
#include <cmath>
#include "../Source/BassV2Dsp.h"

using namespace RawDub;

// "mode":"direct": the production voice DSP only (bassv2::Voice<true>, 8x shaper, Sub Lock, 25 Hz high-pass), driven with INTERNAL values - no UI mapping, envelope, mix or master.
// spec: f0, seconds, base {b,g,w,f,I,sigma,R}, tracks {g|w|f|I|sigma|b: [[t, value], ...]} (linear between points). Output: mono float WAV.
static int renderDirect (const juce::var& spec, const juce::File& outDir, double sr, const juce::String& name)
{
    bassv2::Voice<true> voice;
    voice.prepare (sr);
    bassv2::Targets tg;
    tg.f0 = (double) spec["f0"];
    auto set = [&] (const juce::String& k, float v)
    {
        if (k == "b") tg.b = v; else if (k == "g") tg.g = v; else if (k == "w") tg.w = v; else if (k == "f") tg.f = v;
        else if (k == "I") tg.I = v; else if (k == "sigma") tg.sigma = v; else if (k == "R") tg.R = v;
    };
    if (auto* o = spec["base"].getDynamicObject())
        for (auto& p : o->getProperties()) set (p.name.toString(), (float) (double) p.value);
    const int total = ((int) ((double) spec["seconds"] * sr) / bassv2::kTick) * bassv2::kTick;
    std::vector<float> out ((size_t) total);
    auto* tracks = spec["tracks"].getDynamicObject();
    for (int pos = 0; pos < total; pos += bassv2::kTick)
    {
        const double t = pos / sr;
        if (tracks != nullptr)
            for (auto& p : tracks->getProperties())
            {
                auto* pts = p.value.getArray();
                double v = (double) (*(*pts)[0].getArray())[1];
                for (int i = 1; i < pts->size(); ++i)
                {
                    const double t0 = (double) (*(*pts)[i - 1].getArray())[0], t1 = (double) (*(*pts)[i].getArray())[0];
                    const double v0 = (double) (*(*pts)[i - 1].getArray())[1], v1 = (double) (*(*pts)[i].getArray())[1];
                    if (t >= t1) v = v1; else if (t >= t0) { v = v0 + (v1 - v0) * (t - t0) / (t1 - t0); break; }
                }
                set (p.name.toString(), (float) v);
            }
        voice.tick (tg, out.data() + pos);
    }
    juce::AudioBuffer<float> buf (1, total);
    std::copy (out.begin(), out.end(), buf.getWritePointer (0));
    auto wav = outDir.getChildFile (name + ".wav");
    wav.deleteFile();
    std::unique_ptr<juce::OutputStream> stream (wav.createOutputStream());
    auto writer = juce::WavAudioFormat().createWriterFor (stream, juce::AudioFormatWriterOptions{}.withSampleRate (sr).withNumChannels (1).withBitsPerSample (32)
                                                                   .withSampleFormat (juce::AudioFormatWriterOptions::SampleFormat::floatingPoint));
    if (writer == nullptr) return 3;
    writer->writeFromAudioSampleBuffer (buf, 0, total);
    std::cout << "wrote " << wav.getFullPathName() << "\n";
    return 0;
}

// "mode":"voice": the production BassVoice only (frame + engine + Tone, no mix / master), driven by a note list with sample-exact times: the way the lab renders and the frozen
// anchors are made. spec: params {slider units, any BassParamID name incl. Engine, Tone, Decay, Release}, notes [ {t, gate, freq, level, legato} ], seconds. Output mono float WAV.
static int renderVoice (const juce::var& spec, const juce::File& outDir, double sr, const juce::String& name)
{
    static const char* const names[] = { "Tune", "Weight", "Grit", "Focus", "Fold", "Metal", "MetalRatio", "Instability", "Settle", "Speed",
                                         "Length", "Glide", "Drift", "AccentMetalFold", "AccentFocus", "AccentDecay", "Tone", "Engine", "Decay", "Release", "RegisterWeight", "RegisterGrit" };
    BassVoice v;
    v.prepare (sr);
    if (auto* obj = spec["params"].getDynamicObject())
        for (auto& p : obj->getProperties())
        {
            int id = -1;
            for (int i = 0; i < (int) BassParamID::Count; ++i)
                if (p.name.toString() == names[i]) id = i;
            if (id < 0) { std::cout << "unknown param " << p.name.toString() << "\n"; return 2; }
            v.getParam ((BassParamID) id)->store ((float) (double) p.value);
        }
    struct N { double t, gate, freq, level; bool legato; };
    std::vector<N> notes;
    for (auto& n : *spec["notes"].getArray())
        notes.push_back ({ (double) n["t"], (double) n["gate"], (double) n["freq"], n.hasProperty ("level") ? (double) n["level"] : 0.85, n.hasProperty ("legato") && (double) n["legato"] != 0.0 });
    std::sort (notes.begin(), notes.end(), [] (const N& a, const N& b) { return a.t < b.t; });
    const int total = (int) ((double) spec["seconds"] * sr);
    std::vector<float> out ((size_t) total, 0.0f);
    size_t next = 0;
    int pos = 0;
    while (pos < total)
    {
        while (next < notes.size() && (int) std::lround (notes[next].t * sr) <= pos)
        {
            const auto& n = notes[next++];
            v.getParam (BassParamID::Tune)->store ((float) n.freq);
            v.getParam (BassParamID::Length)->store ((float) (n.gate * 1000.0));
            v.legato.store (n.legato);
            v.trigger (0, (float) n.level, {}, false);
        }
        int len = std::min (512, total - pos);
        if (next < notes.size()) len = std::min (len, std::max (1, (int) std::lround (notes[next].t * sr) - pos));
        v.renderAdd (out.data() + pos, len, 1.0);
        pos += len;
    }
    juce::AudioBuffer<float> buf (1, total);
    std::copy (out.begin(), out.end(), buf.getWritePointer (0));
    auto wav = outDir.getChildFile (name + ".wav");
    wav.deleteFile();
    std::unique_ptr<juce::OutputStream> stream (wav.createOutputStream());
    auto writer = juce::WavAudioFormat().createWriterFor (stream, juce::AudioFormatWriterOptions{}.withSampleRate (sr).withNumChannels (1).withBitsPerSample (32)
                                                                   .withSampleFormat (juce::AudioFormatWriterOptions::SampleFormat::floatingPoint));
    if (writer == nullptr) return 3;
    writer->writeFromAudioSampleBuffer (buf, 0, total);
    std::cout << "wrote " << wav.getFullPathName() << "\n";
    return 0;
}

int main (int argc, char* argv[])
{
    if (argc < 3)
    {
        std::cout << "usage: RawDubBassParity spec.json outDir [sampleRate]\n";
        return 1;
    }
    const auto spec = juce::JSON::parse (juce::File (argv[1]));
    const juce::File outDir (argv[2]);
    outDir.createDirectory();
    const double sr = argc > 3 ? juce::String (argv[3]).getDoubleValue() : 44100.0;
    const auto name = spec["name"].toString();

    if (spec["mode"].toString() == "direct")
        return renderDirect (spec, outDir, sr, name);
    if (spec["mode"].toString() == "voice")
        return renderVoice (spec, outDir, sr, name);

    auto engine = std::make_unique<AudioEngine>();
    auto& e = *engine;
    e.prepare (sr, 512);
    e.setTempoBpm ((double) spec["bpm"]);
    for (int v = 0; v < numVoices; ++v)
        e.stepsAt ((VoiceId) v, 0).clearAll();
    e.delay.bypass.store (true);

    static const char* const names[] = { "Tune", "Weight", "Grit", "Focus", "Fold", "Metal", "MetalRatio", "Instability", "Settle", "Speed",
                                         "Length", "Glide", "Drift", "AccentMetalFold", "AccentFocus", "AccentDecay", "Tone", "Engine", "Decay", "Release", "RegisterWeight", "RegisterGrit" };
    auto idOf = [] (const juce::String& n) -> int
    {
        for (int i = 0; i < (int) BassParamID::Count; ++i)
            if (n == names[i])
                return i;
        return -1;
    };
    if (spec.hasProperty ("preset"))
    {
        bool found = false;
        for (const auto& pr : bassPresets())
            if (spec["preset"].toString() == pr.name) { applyPreset (e.bass, pr); found = true; }
        if (! found) { std::cout << "unknown preset " << spec["preset"].toString() << "\n"; return 2; }
    }
    if (auto* obj = spec["params"].getDynamicObject())
        for (auto& p : obj->getProperties())
        {
            const int id = idOf (p.name.toString());
            if (id < 0) { std::cout << "unknown param " << p.name.toString() << "\n"; return 2; }
            e.bass.getParam ((BassParamID) id)->store ((float) (double) p.value);
        }
    // "drums": [{voice: kick|perc|hihat, preset, steps ("X" accent, "x" normal, "g" ghost, "." rest), level}] for the in-context renders (same length as the bass pattern)
    if (auto* dr = spec["drums"].getArray())
        for (auto& d : *dr)
        {
            const auto v = d["voice"].toString();
            const VoiceId vid = v == "kick" ? VoiceId::Kick : (v == "perc" ? VoiceId::Perc : VoiceId::HiHat);
            if (d.hasProperty ("preset"))
            {
                const auto pn = d["preset"].toString();
                if (vid == VoiceId::Kick) { for (const auto& pr : kickPresets()) if (pn == pr.name) applyPreset (e.kick, pr); }
                if (vid == VoiceId::Perc) { for (const auto& pr : percPresets()) if (pn == pr.name) applyPreset (e.perc, pr); }
            }
            if (d.hasProperty ("level")) e.mix[(size_t) vid].level.store ((float) (double) d["level"]);
            e.mix[(size_t) vid].sends[0].store (0.0f);
            auto& dp = e.stepsAt (vid, 0);
            dp.clearAll();
            auto str = d["steps"].toString().removeCharacters (" ");
            dp.setActiveLength (str.length());
            for (int i = 0; i < str.length(); ++i)
            {
                const auto c = (char) str[i];
                if (c == 'X' || c == 'x' || c == 'g') { dp.setOn (i, true); dp.setLevel (i, c == 'X' ? StepLevel::Accent : (c == 'g' ? StepLevel::Ghost : StepLevel::Normal)); }
            }
        }
    e.mix[(size_t) VoiceId::Bass].sends[0].store (0.0f);
    if (spec.hasProperty ("legato"))
        e.bass.legato.store ((bool) spec["legato"]);

    auto& pat = e.stepsAt (VoiceId::Bass, 0);
    pat.setActiveLength ((int) spec["length"]);
    for (auto& n : *spec["notes"].getArray())
    {
        const int step = (int) n["step"];
        pat.setOn (step, true);
        pat.setLevel (step, (bool) n["accent"] ? StepLevel::Accent : StepLevel::Normal);
        pat.setSemitoneOffset (step, (int) n["semi"]);
        if (n.hasProperty ("scale"))
            pat.setDecayScale (step, (float) (double) n["scale"]);
    }
    if (auto* curves = spec["curves"].getArray())
        for (auto& c : *curves)
        {
            const int id = idOf (c["param"].toString());
            auto* pts = c["points"].getArray();
            auto& curve = pat.getOrCreateCurve (id, (float) (double) (*(*pts)[0].getArray())[1]);
            curve.resetToValue ((float) (double) (*(*pts)[0].getArray())[1]);
            for (int i = 1; i < pts->size() - 1; ++i)
                curve.insertPoint ((float) (double) (*(*pts)[i].getArray())[0], (float) (double) (*(*pts)[i].getArray())[1]);
            curve.setPointValue (curve.getPointCount() - 1, (float) (double) (*(*pts)[pts->size() - 1].getArray())[1]);
        }
    e.publishAllPatterns();
    ProjectIO::save (e, outDir.getChildFile (name + ".json"));

    const int total = (int) ((double) spec["seconds"] * sr);
    juce::AudioBuffer<float> block (2, 512), all (2, total);
    // knobTracks: [{param, points [[t, value]...], step (quantise, 0 = none), interval (s between stores, 0 = every block)}] - what a hand on a slider does:
    // plain stores into the parameter between audio blocks, as the message thread does (UI value, not DSP value).
    struct KnobTrack { int id; std::vector<std::pair<double, double>> pts; double step, interval, last; };
    std::vector<KnobTrack> knobTracks;
    if (auto* kt = spec["knobTracks"].getArray())
        for (auto& k : *kt)
        {
            KnobTrack tr { idOf (k["param"].toString()), {}, k.hasProperty ("step") ? (double) k["step"] : 0.0, k.hasProperty ("interval") ? (double) k["interval"] : 0.0, -1.0e9 };
            for (auto& pt : *k["points"].getArray()) tr.pts.emplace_back ((double) (*pt.getArray())[0], (double) (*pt.getArray())[1]);
            knobTracks.push_back (std::move (tr));
        }
    e.play();
    for (int pos = 0; pos < total; pos += 512)
    {
        const double now = pos / sr;
        for (auto& tr : knobTracks)
        {
            if (now - tr.last < tr.interval) continue;
            double v = tr.pts.front().second;
            for (size_t i = 1; i < tr.pts.size(); ++i)
                if (now >= tr.pts[i].first) v = tr.pts[i].second;
                else if (now >= tr.pts[i - 1].first) { v = tr.pts[i - 1].second + (tr.pts[i].second - tr.pts[i - 1].second) * (now - tr.pts[i - 1].first) / (tr.pts[i].first - tr.pts[i - 1].first); break; }
            if (tr.step > 0.0) v = std::round (v / tr.step) * tr.step;
            e.bass.getParam ((BassParamID) tr.id)->store ((float) v);
            tr.last = now;
        }
        const int n = juce::jmin (512, total - pos);
        block.clear();
        e.renderNextBlock (block, n);
        for (int ch = 0; ch < 2; ++ch)
            all.copyFrom (ch, pos, block, ch, 0, n);
    }
    auto wav = outDir.getChildFile (name + ".wav");
    wav.deleteFile();
    std::unique_ptr<juce::OutputStream> stream (wav.createOutputStream());
    auto writer = juce::WavAudioFormat().createWriterFor (stream, juce::AudioFormatWriterOptions{}.withSampleRate (sr).withNumChannels (2).withBitsPerSample (32)
                                                                   .withSampleFormat (juce::AudioFormatWriterOptions::SampleFormat::floatingPoint));
    if (writer == nullptr) { std::cout << "writer failed\n"; return 3; }
    writer->writeFromAudioSampleBuffer (all, 0, total);
    std::cout << "wrote " << wav.getFullPathName() << "\n";
    return 0;
}
