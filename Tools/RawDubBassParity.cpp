// RawDubBassParity - Bass V2 sonic parity audit (offline). Builds a RawDub project from a spec made only of what the UI can set (slider
// values, step levels, per-step decay scale, drawn curves), saves it as a normal project file and renders it through the real
// AudioEngine (play(), master stage included). Nothing here changes the engine.
//
//   RawDubBassParity <spec.json> <outDir> [sampleRate]      writes <outDir>/<name>.json (project) and <outDir>/<name>.wav (engine output, left)
//
// spec: { name, bpm, length, seconds, params {Weight, Grit, ... (slider units; Tune/MetalRatio/Length/Settle/Speed/Glide/Drift/Accent* in their own units)},
//         notes [ {step, semi, accent, scale} ], curves [ {param, points [[pos, value]...]} ] }
#include <JuceHeader.h>
#include "../Source/AudioEngine.h"
#include "../Source/ProjectIO.h"
#include <iostream>

using namespace RawDub;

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

    auto engine = std::make_unique<AudioEngine>();
    auto& e = *engine;
    e.prepare (sr, 512);
    e.setTempoBpm ((double) spec["bpm"]);
    for (int v = 0; v < numVoices; ++v)
        e.stepsAt ((VoiceId) v, 0).clearAll();
    e.delay.bypass.store (true);

    static const char* const names[] = { "Tune", "Weight", "Grit", "Focus", "Fold", "Metal", "MetalRatio", "Instability", "Settle", "Speed",
                                         "Length", "Glide", "Drift", "AccentMetalFold", "AccentFocus", "AccentDecay" };
    auto idOf = [] (const juce::String& n) -> int
    {
        for (int i = 0; i < (int) BassParamID::Count; ++i)
            if (n == names[i])
                return i;
        return -1;
    };
    if (auto* obj = spec["params"].getDynamicObject())
        for (auto& p : obj->getProperties())
        {
            const int id = idOf (p.name.toString());
            if (id < 0) { std::cout << "unknown param " << p.name.toString() << "\n"; return 2; }
            e.bass.getParam ((BassParamID) id)->store ((float) (double) p.value);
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
    e.play();
    for (int pos = 0; pos < total; pos += 512)
    {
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
