#include "ProjectIO.h"
#include "ParamInfo.h"
#include "DrumCatalogue.h"

// Project format v4 (D7; v3 = Bass V2 parameters, v4 = the DRUMS page: explicit drum voices): versioned JSON, one generic voice serialiser.
//
//   { "formatVersion": 4, "tempo", "delay": {...}, "voices": [ {voice}, ... ],
//     "sections": [ {section}, ... ], "song": [ ... ] }
//
// A voice: id, engine (selector, 0 where the voice has none), params (the
// engine-scope ParamInfo names), settings (switches that are not curve
// parameters), mix (level, mute, sends), optional sample/sampleRel, the
// selected pattern slot and the bank. Curves and section overrides are keyed
// by scope and name ("engine.Tune", "voice.Send0"), never by number, so the
// file no longer depends on enum order. Files without formatVersion 4 are
// refused, nothing is migrated. "voices" holds Bass, Skank and Lead and every
// drum slot that is a voice of the project (used, name, chokeGroup, sound = a catalogue id, optional), empty or
// not; a drum slot that is not listed is free.
namespace RawDub
{
namespace
{
constexpr int noVoice = -1;   // the delay's own pattern/overrides: no voice-scope params

const char* voiceKey (int voice)
{
    static const char* const keys[numVoices] = { "kick", "bass", "skank", "snare", "hihat", "perc", "lead",
                                                 "drum4", "drum5", "drum6", "drum7", "drum8", "drum9", "drum10", "drum11",
                                                 "drum12", "drum13", "drum14", "drum15" };
    return keys[voice];
}

using Table = ParamTable;

// the engine-scope table of `voice` as it is now (a drum slot's active engine)
Table engineTable (int voice, DrumEngine drumEngine) { return engineParamTable (voice, drumEngine); }
Table voiceScopeTable() { return tableOf (kVoiceParams); }

std::atomic<float>* engineParam (AudioEngine& e, VoiceId v, int id) { return e.baseParamOf (v, id); }

// the engine selector (Classic/Analog/...) of what the voice runs now, or nullptr
std::atomic<int>* engineSelector (AudioEngine& e, VoiceId v, int& maxValue)
{
    maxValue = 0;
    switch (v)
    {
        case VoiceId::Skank: maxValue = (int) SkankEngine::Count - 1; return &e.skank.engine;
        case VoiceId::Lead:  maxValue = (int) LeadEngine::Count - 1;  return &e.lead.engine;
        default: break;
    }
    if (isDrumVoice (v) && e.getDrumEngine (v) == DrumEngine::Kick)
    {
        maxValue = 1;   // 0 Classic, 1 Sweep
        return &e.drumSlot (v).kick.engine;
    }
    if (isDrumVoice (v) && e.getDrumEngine (v) == DrumEngine::Snare)
    {
        maxValue = 2;   // 0 Classic, 1 Modal, 2 Sweep
        return &e.drumSlot (v).snare.engine;
    }
    if (isDrumVoice (v) && e.getDrumEngine (v) == DrumEngine::Clap)
    {
        maxValue = ClapSynth::numCharacters - 1;   // 0 Clap, 1 Gated
        return &e.drumSlot (v).clap.character;
    }
    if (isDrumVoice (v) && e.getDrumEngine (v) == DrumEngine::Block)
    {
        maxValue = BlockSynth::numCharacters - 1;   // 0-3 the blocks, 4-7 the rims, 8-9 the cowbells, 10 the clave, 11-14 the congas, 15 the bongo
        return &e.drumSlot (v).block.character;
    }
    if (isDrumVoice (v) && e.getDrumEngine (v) == DrumEngine::Shaker)
    {
        maxValue = ShakerSynth::numCharacters - 1;   // 0 Shaker, 1-2 the maracas, 3-5 the cabasas, 6-7 the tambourines
        return &e.drumSlot (v).shaker.character;
    }
    if (isDrumVoice (v) && e.getDrumEngine (v) == DrumEngine::Hat)
    {
        maxValue = HatSynth::numCharacters - 1;   // the ten HR-16 hats: Chh1, Chh2, Halfhat, Ohh1, Ohh2, Closed, R&B Closed, Mid, Rock, Open
        return &e.drumSlot (v).hat.character;
    }
    if (isDrumVoice (v) && e.getDrumEngine (v) == DrumEngine::Cymbal)
    {
        maxValue = CymbalSynth::numCharacters - 1;   // the five HR-16 cymbals: Ride Cymbal, Ride1, Ride2, Crash, Crash Cymbal
        return &e.drumSlot (v).cymbal.character;
    }
    return nullptr;
}

// Switches and non-curve values a voice carries besides its ParamInfo table.
struct Setting
{
    const char* name;
    std::atomic<float>* f = nullptr;
    std::atomic<int>* i = nullptr;
    std::atomic<bool>* b = nullptr;
    int maxInt = 0;
};

std::vector<Setting> settingsOf (AudioEngine& e, VoiceId v)
{
    std::vector<Setting> out;
    auto flag = [&] (const char* name, std::atomic<bool>& a) { Setting s { name }; s.b = &a; out.push_back (s); };
    auto number = [&] (const char* name, std::atomic<float>& a) { Setting s { name }; s.f = &a; out.push_back (s); };
    auto choice = [&] (const char* name, std::atomic<int>& a, int maxValue) { Setting s { name }; s.i = &a; s.maxInt = maxValue; out.push_back (s); };
    switch (v)
    {
        case VoiceId::Bass:  flag ("legato", e.bass.legato); return out;
        case VoiceId::Skank: flag ("minor", e.skank.minorChord); flag ("openVoicing", e.skank.openVoicing); return out;
        case VoiceId::Lead:  flag ("legato", e.lead.legato); return out;
        default: break;
    }
    if (isDrumVoice (v))
    {
        auto& slot = e.drumSlot (v);
        if (e.getDrumEngine (v) == DrumEngine::Snare)
            choice ("modeSet", slot.snare.modeSet, numModeSets - 1);
        else if (e.getDrumEngine (v) == DrumEngine::Perc)
            choice ("modeSet", slot.perc.modeSet, numModeSets - 1);
    }
    return out;
}

DrumLayers* layersOf (AudioEngine& e, VoiceId v)
{
    return isDrumVoice (v) ? &e.drumSlot (v).layers : nullptr;
}

SampleSlot* sampleSlotOf (AudioEngine& e, VoiceId v)
{
    return v == VoiceId::Skank ? &e.skank.sample : v == VoiceId::Lead ? &e.lead.sample : nullptr;
}

int findByName (const Table& t, const juce::String& name)
{
    for (int i = 0; i < t.count; ++i)
        if (name == t.rows[i].name)
            return i;
    return -1;
}

juce::String scopedKey (const char* scope, const char* name) { return juce::String (scope) + "." + name; }

// "engine.Tune" / "voice.Send0" -> in-memory param id (engine ids as is,
// voice-scope ids through voiceParamId), or -1 for anything that is not a real
// parameter of this voice. Keys come from the file: untrusted.
int resolveKey (int voice, DrumEngine de, const juce::String& key)
{
    if (key.startsWith ("engine."))
        return findByName (engineTable (voice, de), key.fromFirstOccurrenceOf (".", false, false));
    if (voice != noVoice && key.startsWith ("voice."))
    {
        int id = findByName (voiceScopeTable(), key.fromFirstOccurrenceOf (".", false, false));
        return id < 0 ? -1 : voiceParamId ((VoiceParamID) id);
    }
    return -1;
}

juce::var curveToVar (const PointCurve& curve);
void curveFromVar (const juce::var& v, PointCurve& curve);

juce::var patternToVar (const StepPattern& pattern, int voice, DrumEngine de = DrumEngine::Kick)
{
    juce::Array<juce::var> onArr, levelArr, offsetArr;
    for (int i = 0; i < StepPattern::maxLength; ++i)
    {
        onArr.add (pattern.isOn (i));
        levelArr.add ((int) pattern.getLevel (i));
        offsetArr.add (pattern.getSemitoneOffset (i));
    }

    auto* obj = new juce::DynamicObject();
    obj->setProperty ("activeLength", pattern.getActiveLength());
    obj->setProperty ("on", onArr);
    obj->setProperty ("levels", levelArr);
    obj->setProperty ("offsets", offsetArr);
    // D3: written only when some step is not neutral, so older projects and
    // untouched patterns keep their exact file
    bool anyScale = false, anyRoll = false;
    juce::Array<juce::var> scaleArr, rollArr;
    for (int i = 0; i < StepPattern::maxLength; ++i)
    {
        scaleArr.add ((double) pattern.getDecayScale (i));
        rollArr.add (pattern.getRoll (i));
        anyScale = anyScale || pattern.getDecayScale (i) != 1.0f;
        anyRoll = anyRoll || pattern.getRoll (i) != 1;
    }
    if (anyScale) obj->setProperty ("decayScales", scaleArr);
    if (anyRoll)  obj->setProperty ("rolls", rollArr);

    // sparse: only parameters someone requested a curve for
    auto* curvesObj = new juce::DynamicObject();
    auto table = engineTable (voice, de);
    for (int id = 0; id < table.count; ++id)
        if (pattern.getCurveSlots()[(size_t) id].active.load())
            curvesObj->setProperty (scopedKey ("engine", table.rows[id].name), curveToVar (pattern.getCurveSlots()[(size_t) id].curve));
    if (voice != noVoice)
        for (int id = 0; id < numVoiceParams; ++id)
            if (pattern.getVoiceCurveSlots()[(size_t) id].active.load())
                curvesObj->setProperty (scopedKey ("voice", voiceScopeTable().rows[id].name),
                                        curveToVar (pattern.getVoiceCurveSlots()[(size_t) id].curve));
    obj->setProperty ("curves", juce::var (curvesObj));
    return juce::var (obj);
}

void patternFromVar (const juce::var& v, StepPattern& pattern, int voice, DrumEngine de = DrumEngine::Kick)
{
    pattern.clearAll();   // steps, levels, offsets and every curve: a load never keeps the previous project's
    if (! v.isObject())
        return;

    pattern.setActiveLength ((int) v.getProperty ("activeLength", pattern.getActiveLength()));

    auto* onArr = v.getProperty ("on", juce::var()).getArray();
    auto* levelArr = v.getProperty ("levels", juce::var()).getArray();
    auto* offsetArr = v.getProperty ("offsets", juce::var()).getArray();
    if (auto* scaleArr = v.getProperty ("decayScales", juce::var()).getArray())
        for (int i = 0; i < StepPattern::maxLength && i < scaleArr->size(); ++i)
            pattern.setDecayScale (i, (float) (double) (*scaleArr)[i]);
    if (auto* rollArr = v.getProperty ("rolls", juce::var()).getArray())
        for (int i = 0; i < StepPattern::maxLength && i < rollArr->size(); ++i)
            pattern.setRoll (i, (int) (*rollArr)[i]);
    if (onArr != nullptr)
        for (int i = 0; i < StepPattern::maxLength && i < onArr->size(); ++i)
        {
            pattern.setOn (i, (bool) (*onArr)[i]);
            if (levelArr != nullptr && i < levelArr->size())
                pattern.setLevel (i, (StepLevel) (int) (*levelArr)[i]);
            if (offsetArr != nullptr && i < offsetArr->size())
                pattern.setSemitoneOffset (i, (int) (*offsetArr)[i]);
        }

    if (auto* curvesObj = v.getProperty ("curves", juce::var()).getDynamicObject())
        for (const auto& prop : curvesObj->getProperties())
        {
            int paramId = resolveKey (voice, de, prop.name.toString());
            if (paramId < 0)
                continue;
            curveFromVar (prop.value, pattern.getOrCreateCurve (paramId, 0.5f));
        }
}

juce::var curveToVar (const PointCurve& curve)
{
    juce::Array<juce::var> points;
    int count = curve.getPointCount();
    for (int i = 0; i < count; ++i)
    {
        auto* pt = new juce::DynamicObject();
        pt->setProperty ("pos", (double) curve.getPointPosition (i));
        pt->setProperty ("val", (double) curve.getPointValue (i));
        points.add (juce::var (pt));
    }
    return points;
}

void curveFromVar (const juce::var& v, PointCurve& curve)
{
    curve.resetToValue (0.5f);

    auto* arr = v.getArray();
    if (arr == nullptr || arr->size() < 2)
        return;

    // first/last saved points are always the anchors (position 0 and 1
    // by construction) - just restore their values; interior points
    // get re-inserted in order
    curve.setPointValue (0, (float) (double) (*arr)[0].getProperty ("val", 0.5));
    curve.setPointValue (1, (float) (double) (*arr)[arr->size() - 1].getProperty ("val", 0.5));
    for (int i = 1; i < arr->size() - 1; ++i)
    {
        auto ptVar = (*arr)[i];
        float pos = (float) (double) ptVar.getProperty ("pos", 0.5);
        float val = (float) (double) ptVar.getProperty ("val", 0.5);
        curve.insertPoint (pos, val);
    }
}


void saveSampleRef (juce::DynamicObject* obj, const juce::String& path, const juce::File& projectFile)
{
    if (path.isEmpty())
        return;
    obj->setProperty ("sample", path);
    obj->setProperty ("sampleRel", juce::File (path).getRelativePathFrom (projectFile.getParentDirectory()));
}

// the file to load for a saved "sample"/"sampleRel" pair, or File() if the
// project has none
juce::File sampleRefFile (const juce::var& obj, const juce::File& projectFile)
{
    auto path = obj.getProperty ("sample", juce::String()).toString();
    if (path.isEmpty())
        return {};
    auto relative = projectFile.getParentDirectory().getChildFile (obj.getProperty ("sampleRel", juce::String()).toString());
    bool useRelative = obj.hasProperty ("sampleRel") && (relative.existsAsFile() || relative.isDirectory());
    return useRelative ? relative : juce::File (path);
}


// Section overrides, sparse: only slots someone touched (everTouched), so a
// toggled-off-but-configured override still round-trips.
juce::var overrideMapToVar (const AudioEngine::OverrideSlots& slots, int voice, DrumEngine de = DrumEngine::Kick)
{
    auto* obj = new juce::DynamicObject();
    auto write = [&] (const AudioEngine::ParamOverride& ov, const juce::String& key)
    {
        if (! ov.everTouched.load())
            return;
        auto* entry = new juce::DynamicObject();
        entry->setProperty ("active", ov.active.load());
        entry->setProperty ("value", (double) ov.value.load());
        entry->setProperty ("hasCurve", ov.hasCurve.load());
        entry->setProperty ("curve", curveToVar (ov.curve));
        obj->setProperty (key, juce::var (entry));
    };
    auto table = engineTable (voice, de);
    for (int id = 0; id < table.count; ++id)
        write (slots.engine[(size_t) id], scopedKey ("engine", table.rows[id].name));
    if (voice != noVoice)
        for (int id = 0; id < numVoiceParams; ++id)
            write (slots.voice[(size_t) id], scopedKey ("voice", voiceScopeTable().rows[id].name));
    return juce::var (obj);
}

void overrideMapFromVar (const juce::var& v, AudioEngine::OverrideSlots& slots, int voice, DrumEngine de = DrumEngine::Kick)
{
    AudioEngine::clearOverrides (slots);
    auto* obj = v.getDynamicObject();
    if (obj == nullptr)
        return;
    for (const auto& prop : obj->getProperties())
    {
        int paramId = resolveKey (voice, de, prop.name.toString());
        if (paramId < 0)
            continue;
        auto& ov = slots[(size_t) paramId];
        ov.everTouched.store (true);
        ov.active.store ((bool) prop.value.getProperty ("active", false));
        ov.value.store ((float) (double) prop.value.getProperty ("value", 0.0));
        ov.hasCurve.store ((bool) prop.value.getProperty ("hasCurve", false));
        curveFromVar (prop.value.getProperty ("curve", juce::var()), ov.curve);
    }
}

// ---- the generic voice serialiser ------------------------------------

juce::var voiceToVar (AudioEngine& engine, VoiceId v, const juce::File& projectFile)
{
    auto* obj = new juce::DynamicObject();
    obj->setProperty ("id", voiceKey ((int) v));

    int maxEngine = 0;
    auto* selector = engineSelector (engine, v, maxEngine);
    obj->setProperty ("engine", selector != nullptr ? selector->load() : 0);

    auto* params = new juce::DynamicObject();
    auto table = engineTable ((int) v, engine.getDrumEngine (v));
    for (int id = 0; id < table.count; ++id)
        if (auto* p = engineParam (engine, v, id))
            params->setProperty (table.rows[id].name, (double) p->load());
    obj->setProperty ("params", juce::var (params));

    // the voice-scope values that are not sends: a drum slot's sample layer, whatever engine it runs
    if (isDrumVoice (v))
    {
        obj->setProperty ("drumEngine", (int) engine.getDrumEngine (v));
        obj->setProperty ("used", engine.drumSlot (v).used.load());
        obj->setProperty ("name", engine.drumSlot (v).name);
        obj->setProperty ("chokeGroup", engine.drumSlot (v).chokeGroup.load());
        if (const auto* sound = soundOf (engine.drumSlot (v)))
            obj->setProperty ("sound", juce::String (sound->id));   // the catalogue id; the saved knobs stay the truth
        auto* voiceParams = new juce::DynamicObject();
        for (int id = (int) VoiceParamID::SampleLevel; id < numVoiceParams; ++id)
            voiceParams->setProperty (voiceScopeTable().rows[id].name, (double) engine.voiceParamOf (v, (VoiceParamID) id)->load());
        obj->setProperty ("voiceParams", juce::var (voiceParams));
    }

    auto* settings = new juce::DynamicObject();
    for (const auto& s : settingsOf (engine, v))
    {
        if (s.f != nullptr) settings->setProperty (s.name, (double) s.f->load());
        if (s.i != nullptr) settings->setProperty (s.name, s.i->load());
        if (s.b != nullptr) settings->setProperty (s.name, s.b->load());
    }
    obj->setProperty ("settings", juce::var (settings));

    const auto& strip = engine.mix[(size_t) v];
    auto* mix = new juce::DynamicObject();
    mix->setProperty ("level", (double) strip.level.load());
    mix->setProperty ("mute", strip.mute.load());
    juce::Array<juce::var> sends;
    for (auto& s : strip.sends)
        sends.add ((double) s.load());
    mix->setProperty ("sends", sends);
    obj->setProperty ("mix", juce::var (mix));

    if (auto* layers = layersOf (engine, v))
        saveSampleRef (obj, layers->samplePath, projectFile);
    if (auto* slot = sampleSlotOf (engine, v))
        saveSampleRef (obj, slot->path, projectFile);

    obj->setProperty ("currentPattern", engine.getCurrentPatternIndex (v));
    juce::Array<juce::var> bankArr;
    engine.withBank (v, [&] (auto& bank)
    {
        for (auto& slot : bank)
        {
            auto* s = new juce::DynamicObject();
            s->setProperty ("pattern", patternToVar (stepsOf (slot), (int) v, engine.getDrumEngine (v)));
            if constexpr (std::is_same_v<std::decay_t<decltype (slot)>, SkankPatternSlot>)
            {
                juce::Array<juce::var> chordArr;
                for (int i = 0; i < StepPattern::maxLength; ++i)
                    chordArr.add (slot.getChordIsMinor (i));
                s->setProperty ("chordIsMinor", chordArr);
            }
            bankArr.add (juce::var (s));
        }
        return 0;
    });
    obj->setProperty ("bank", bankArr);
    return juce::var (obj);
}

void voiceFromVar (AudioEngine& engine, VoiceId v, const juce::var& obj, const juce::File& projectFile)
{
    if (isDrumVoice (v))
    {
        // the engines that are not saved start from their defaults, so a load never keeps what a previous project left in them
        engine.drumSlot (v).resetAllToDefaults();
        engine.setDrumEngine (v, (DrumEngine) juce::jlimit (0, numDrumEngines - 1, (int) obj.getProperty ("drumEngine", (int) originalDrumEngine (v))));
        auto& slot = engine.drumSlot (v);
        slot.used.store ((bool) obj.getProperty ("used", true));
        slot.chokeGroup.store (juce::jlimit (0, 2, (int) obj.getProperty ("chokeGroup", 0)));
        slot.sound.store (soundIndex (obj.getProperty ("sound", juce::String()).toString().toRawUTF8()));   // an id this build does not know leaves no label
        slot.name = obj.getProperty ("name", juce::String()).toString().trim().substring (0, DrumVoice::maxNameLength);
        if (slot.name.isEmpty())
            slot.name = AudioEngine::drumEngineName (engine.getDrumEngine (v));
    }
    int maxEngine = 0;
    if (auto* selector = engineSelector (engine, v, maxEngine))
        selector->store (juce::jlimit (0, maxEngine, (int) obj.getProperty ("engine", selector->load())));

    auto params = obj.getProperty ("params", juce::var());
    auto table = engineTable ((int) v, engine.getDrumEngine (v));
    for (int id = 0; id < table.count; ++id)
        if (auto* p = engineParam (engine, v, id))
        {
            // a key the file does not have keeps the live value (older formats) - except the Bass parameters added after V2 (Tone, Engine, Decay, Release): a project from before them must sound as it did (Open, engine A, flat hold, 100 ms), whatever they were left at
            const bool newerDefault = v == VoiceId::Bass && id >= (int) BassParamID::Tone && ! params.hasProperty (table.rows[id].name);
            p->store (newerDefault ? BassVoice::defaultOf ((BassParamID) id) : (float) (double) params.getProperty (table.rows[id].name, (double) p->load()));
        }

    if (isDrumVoice (v))
    {
        auto voiceParams = obj.getProperty ("voiceParams", juce::var());
        for (int id = (int) VoiceParamID::SampleLevel; id < numVoiceParams; ++id)
        {
            auto* cell = engine.voiceParamOf (v, (VoiceParamID) id);
            cell->store ((float) (double) voiceParams.getProperty (voiceScopeTable().rows[id].name, (double) cell->load()));
        }
    }

    auto settings = obj.getProperty ("settings", juce::var());
    for (const auto& s : settingsOf (engine, v))
    {
        if (s.f != nullptr) s.f->store ((float) (double) settings.getProperty (s.name, (double) s.f->load()));
        if (s.i != nullptr) s.i->store (juce::jlimit (0, s.maxInt, (int) settings.getProperty (s.name, s.i->load())));
        if (s.b != nullptr) s.b->store ((bool) settings.getProperty (s.name, s.b->load()));
    }

    auto& strip = engine.mix[(size_t) v];
    auto mix = obj.getProperty ("mix", juce::var());
    strip.level.store ((float) (double) mix.getProperty ("level", (double) strip.level.load()));
    strip.mute.store ((bool) mix.getProperty ("mute", strip.mute.load()));
    if (auto* sends = mix.getProperty ("sends", juce::var()).getArray())
        for (int r = 0; r < numReturns && r < sends->size(); ++r)
            strip.sends[(size_t) r].store ((float) (double) (*sends)[r]);

    // a project with no sample must not keep the previous project's
    auto sampleFile = sampleRefFile (obj, projectFile);
    if (auto* layers = layersOf (engine, v))
    {
        if (sampleFile == juce::File())
            layers->clearSample();
        else
            layers->loadSample (engine.samples, sampleFile);
    }
    if (auto* slot = sampleSlotOf (engine, v))
    {
        if (sampleFile == juce::File())
            slot->clear();
        else
            slot->load (engine.samples, sampleFile);
    }

    auto* bankArr = obj.getProperty ("bank", juce::var()).getArray();
    engine.withBank (v, [&] (auto& bank)
    {
        int i = 0;
        for (auto& slot : bank)
        {
            auto slotVar = bankArr != nullptr && i < bankArr->size() ? (*bankArr)[i] : juce::var();
            patternFromVar (slotVar.getProperty ("pattern", juce::var()), stepsOf (slot), (int) v, engine.getDrumEngine (v));
            if constexpr (std::is_same_v<std::decay_t<decltype (slot)>, SkankPatternSlot>)
            {
                auto* chordArr = slotVar.getProperty ("chordIsMinor", juce::var()).getArray();
                for (int step = 0; step < StepPattern::maxLength; ++step)
                    slot.setChordIsMinor (step, chordArr != nullptr && step < chordArr->size() && (bool) (*chordArr)[step]);
            }
            ++i;
        }
        return 0;
    });
    engine.setCurrentPatternIndex (v, juce::jlimit (0, AudioEngine::bankSize - 1, (int) obj.getProperty ("currentPattern", 0)));
}

// Structural check, done before anything is touched: a file that fails here
// leaves the engine exactly as it was.
juce::String validate (const juce::var& root)
{
    if (! root.isObject())
        return "This is not a RawDub project file.";
    if (! root.hasProperty ("formatVersion"))
        return "This project was saved by an older version of RawDub (no formatVersion) and cannot be opened. Open it in the version that saved it, or rebuild it.";
    if ((int) root.getProperty ("formatVersion", 0) != ProjectIO::formatVersion)
        return "This project uses format version " + root.getProperty ("formatVersion", 0).toString()
               + "; this version of RawDub reads only version " + juce::String (ProjectIO::formatVersion) + ".";
    if (! root.getProperty ("delay", juce::var()).isObject())
        return "Project file is damaged: no delay section.";
    auto* voices = root.getProperty ("voices", juce::var()).getArray();
    if (voices == nullptr)
        return "Project file is damaged: no voices.";
    std::array<bool, numVoices> seen {};
    for (int i = 0; i < voices->size(); ++i)
    {
        auto voiceVar = (*voices)[i];
        const auto id = voiceVar.getProperty ("id", juce::var()).toString();
        int index = -1;
        for (int v = 0; v < numVoices; ++v)
            if (id == voiceKey (v))
                index = v;
        if (! voiceVar.isObject() || index < 0 || seen[(size_t) index])
            return "Project file is damaged: voice " + juce::String (i) + " ('" + id + "') is unknown or repeated.";
        seen[(size_t) index] = true;
        if (voiceVar.getProperty ("bank", juce::var()).getArray() == nullptr)
            return "Project file is damaged: voice '" + id + "' has no pattern bank.";
    }
    for (VoiceId required : { VoiceId::Bass, VoiceId::Skank, VoiceId::Lead })
        if (! seen[(size_t) required])
            return "Project file is damaged: voice '" + juce::String (voiceKey ((int) required)) + "' is missing.";
    if (root.getProperty ("sections", juce::var()).getArray() == nullptr || root.getProperty ("song", juce::var()).getArray() == nullptr)
        return "Project file is damaged: no sections or song.";
    return {};
}
}

juce::File ProjectIO::getDefaultProjectFile()
{
    auto dir = juce::File::getSpecialLocation (juce::File::userApplicationDataDirectory)
                   .getChildFile ("RawDubPrototype");
    dir.createDirectory();
    return dir.getChildFile ("project.json");
}

juce::File ProjectIO::getUserSoundsFile()
{
    return getDefaultProjectFile().getParentDirectory().getChildFile ("user_sounds.json");
}

namespace
{
const char* const* soundTypeKeys()
{
    static const char* keys[] = { "kick", "snare", "rim", "clap", "tom", "closedHat", "openHat", "cymbal", "block", "congaBongo", "bell", "shaker", "tambourine", "synthPerc" };
    return keys;
}
// the largest value the engine's selector (kick/snare engine, Character) can take, -1 for an engine without one
int userSoundSelectorMax (DrumEngine de)
{
    switch (de)
    {
        case DrumEngine::Kick:   return 1;
        case DrumEngine::Snare:  return 2;
        case DrumEngine::Clap:   return ClapSynth::numCharacters - 1;
        case DrumEngine::Block:  return BlockSynth::numCharacters - 1;
        case DrumEngine::Shaker: return ShakerSynth::numCharacters - 1;
        case DrumEngine::Hat:    return HatSynth::numCharacters - 1;
        case DrumEngine::Cymbal: return CymbalSynth::numCharacters - 1;
        default: return -1;
    }
}
Table userSoundTable (DrumEngine de) { return engineTable ((int) drumSlotVoice (0), de); }
}

bool ProjectIO::saveUserSounds (const juce::File& file)
{
    juce::Array<juce::var> list;
    for (const auto* s : userSoundViews())
    {
        auto* o = new juce::DynamicObject();
        o->setProperty ("id", juce::String (s->id));
        o->setProperty ("name", juce::String (s->name));
        o->setProperty ("description", juce::String (s->description));
        o->setProperty ("type", juce::String (soundTypeKeys()[(int) s->type]));
        o->setProperty ("drumEngine", (int) s->engine);
        o->setProperty ("selector", s->own->engine);
        o->setProperty ("modeSet", s->own->modeSet);
        auto table = userSoundTable (s->engine);
        auto* values = new juce::DynamicObject();
        for (const auto& pv : s->own->values)
            if (pv.paramId >= 0 && pv.paramId < table.count)
                values->setProperty (table.rows[pv.paramId].name, (double) pv.value);
        o->setProperty ("values", juce::var (values));
        list.add (juce::var (o));
    }
    auto* root = new juce::DynamicObject();
    root->setProperty ("version", 1);
    root->setProperty ("sounds", list);
    const auto text = juce::JSON::toString (juce::var (root), false);
    juce::TemporaryFile temp (file);
    return temp.getFile().replaceWithText (text) && temp.overwriteTargetFileWithTemporary();
}

bool ProjectIO::loadUserSounds (const juce::File& file)
{
    if (! file.existsAsFile())
        return false;
    const auto root = juce::JSON::parse (file);
    const auto* list = root.getProperty ("sounds", juce::var()).getArray();
    if (list == nullptr)
        return false;
    for (const auto& o : *list)
    {
        const auto id = o.getProperty ("id", juce::String()).toString();
        const auto name = o.getProperty ("name", juce::String()).toString();
        const int de = (int) o.getProperty ("drumEngine", -1);
        if (id.isEmpty() || name.isEmpty() || de < 0 || de >= numDrumEngines || findSound (id.toRawUTF8()) != nullptr)
            continue;
        int type = -1;
        const auto typeKey = o.getProperty ("type", juce::String()).toString();
        for (int t = 0; t < (int) SoundType::Count; ++t)
            if (typeKey == soundTypeKeys()[t])
                type = t;
        if (typeKey == "perc")
            type = (int) SoundType::Block;   // the type that no longer exists
        if (type < 0)
            continue;
        InstrumentPreset preset { nullptr, {} };
        const int selectorMax = userSoundSelectorMax ((DrumEngine) de);
        preset.engine = selectorMax < 0 ? -1 : juce::jlimit (-1, selectorMax, (int) o.getProperty ("selector", -1));
        preset.modeSet = juce::jlimit (-1, numModeSets - 1, (int) o.getProperty ("modeSet", -1));
        const auto table = userSoundTable ((DrumEngine) de);
        const auto values = o.getProperty ("values", juce::var());
        for (int pid = 0; pid < table.count; ++pid)
            if (values.hasProperty (table.rows[pid].name))
                preset.values.push_back ({ pid, (float) (double) values.getProperty (table.rows[pid].name, 0.0) });
        addUserSound (id.toStdString(), name.toStdString(), o.getProperty ("description", juce::String()).toString().toStdString(),
                      (SoundType) type, (DrumEngine) de, std::move (preset));
    }
    return true;
}

bool ProjectIO::save (AudioEngine& engine, const juce::File& file)
{
    auto* root = new juce::DynamicObject();
    root->setProperty ("formatVersion", formatVersion);
    root->setProperty ("tempo", engine.getTempoBpm());

    // the send effect: its own five values plus bypass, and the Feedback/Tone/
    // Drive/Wet curves + Length (a pattern with no steps in use)
    auto* delay = new juce::DynamicObject();
    delay->setProperty ("timeMs",   (double) engine.delay.timeMs.load());
    delay->setProperty ("sync",     engine.delay.syncDivision.load());
    delay->setProperty ("feedback", (double) engine.delay.feedback.load());
    delay->setProperty ("toneHz",   (double) engine.delay.toneHz.load());
    delay->setProperty ("drive",    (double) engine.delay.drive.load());
    delay->setProperty ("wet",      (double) engine.delay.wet.load());
    delay->setProperty ("bypass",   engine.delay.bypass.load());
    delay->setProperty ("pattern",  patternToVar (engine.delayPattern, noVoice));
    root->setProperty ("delay", juce::var (delay));

    // every non-drum voice, and every drum slot that is a voice of the project (empty or not)
    auto written = [&engine] (int v) { return ! isDrumVoice ((VoiceId) v) || engine.isDrumUsed ((VoiceId) v); };
    juce::Array<juce::var> voices;
    for (int v = 0; v < numVoices; ++v)
        if (written (v))
            voices.add (voiceToVar (engine, (VoiceId) v, file));
    root->setProperty ("voices", voices);

    // sections (Global Patterns): the selected slot of every voice plus the
    // section overrides, which are independent of "used"
    juce::Array<juce::var> sections;
    for (int i = 0; i < AudioEngine::globalPatternBankSize; ++i)
    {
        const auto& gp = engine.globalPatterns[(size_t) i];
        auto* obj = new juce::DynamicObject();
        obj->setProperty ("used", engine.isGlobalPatternUsed (i));
        obj->setProperty ("length", gp.sectionLength.load());
        auto* patterns = new juce::DynamicObject();
        auto* overrides = new juce::DynamicObject();
        for (int v = 0; v < numVoices; ++v)
        {
            if (! written (v))
                continue;
            patterns->setProperty (voiceKey (v), gp.patternIndex[(size_t) v]);
            overrides->setProperty (voiceKey (v), overrideMapToVar (gp.overrides[(size_t) v], v, engine.getDrumEngine ((VoiceId) v)));
        }
        obj->setProperty ("patterns", juce::var (patterns));
        obj->setProperty ("overrides", juce::var (overrides));
        obj->setProperty ("delayOverrides", overrideMapToVar (gp.delayOverrides, noVoice));
        sections.add (juce::var (obj));
    }
    root->setProperty ("sections", sections);

    // the section list only, never which one is playing
    juce::Array<juce::var> songArr;
    for (int i = 0; i < engine.getSongLength(); ++i)
    {
        const auto& section = engine.songSectionAt (i);
        auto* obj = new juce::DynamicObject();
        obj->setProperty ("section", section.globalPatternSlot.load());
        obj->setProperty ("repeat", section.repeatCount.load());
        obj->setProperty ("label", section.label);
        songArr.add (juce::var (obj));
    }
    root->setProperty ("song", songArr);

    return file.replaceWithText (juce::JSON::toString (juce::var (root)));
}

bool ProjectIO::load (AudioEngine& engine, const juce::File& file, juce::String* errorMessage)
{
    auto fail = [&] (const juce::String& message)
    {
        if (errorMessage != nullptr)
            *errorMessage = message;
        return false;
    };

    if (! file.existsAsFile())
        return fail ("File not found: " + file.getFullPathName());

    auto rootVar = juce::JSON::parse (file.loadFileAsString());
    if (auto problem = validate (rootVar); problem.isNotEmpty())
        return fail (problem);

    engine.setTempoBpm ((double) rootVar.getProperty ("tempo", engine.getTempoBpm()));

    auto delayVar = rootVar.getProperty ("delay", juce::var());
    engine.delay.timeMs.store   ((float) (double) delayVar.getProperty ("timeMs",   (double) engine.delay.timeMs.load()));
    engine.delay.syncDivision.store (juce::jlimit (0, DubDelay::numSyncDivisions - 1, (int) delayVar.getProperty ("sync", 0)));
    engine.delay.feedback.store ((float) (double) delayVar.getProperty ("feedback", (double) engine.delay.feedback.load()));
    engine.delay.toneHz.store   ((float) (double) delayVar.getProperty ("toneHz",   (double) engine.delay.toneHz.load()));
    engine.delay.drive.store    ((float) (double) delayVar.getProperty ("drive",    (double) engine.delay.drive.load()));
    engine.delay.wet.store      ((float) (double) delayVar.getProperty ("wet",      (double) engine.delay.wet.load()));
    engine.delay.bypass.store   ((bool) delayVar.getProperty ("bypass", engine.delay.bypass.load()));
    // a loaded project's delay buffer must never carry over old audio
    engine.delay.clearBuffer();
    patternFromVar (delayVar.getProperty ("pattern", juce::var()), engine.delayPattern, noVoice);

    auto* voices = rootVar.getProperty ("voices", juce::var()).getArray();
    for (int v = 0; v < numVoices; ++v)
    {
        juce::var entry;
        for (auto& candidate : *voices)
            if (candidate.getProperty ("id", juce::var()).toString() == voiceKey (v))
                entry = candidate;
        if (entry.isObject())
            voiceFromVar (engine, (VoiceId) v, entry, file);
        else
        {
            engine.resetDrumVoice ((VoiceId) v);   // a slot the file does not list is free
            engine.drumSlot ((VoiceId) v).used.store (false);
            engine.drumSlot ((VoiceId) v).name = juce::String();
        }
    }

    auto* sections = rootVar.getProperty ("sections", juce::var()).getArray();
    for (int i = 0; i < AudioEngine::globalPatternBankSize; ++i)
    {
        auto& gp = engine.globalPatterns[(size_t) i];
        auto slotVar = i < sections->size() ? (*sections)[i] : juce::var();
        gp.used = (bool) slotVar.getProperty ("used", false);
        engine.setSectionLength (i, (int) slotVar.getProperty ("length", 0));
        auto patterns = slotVar.getProperty ("patterns", juce::var());
        auto overrides = slotVar.getProperty ("overrides", juce::var());
        for (int v = 0; v < numVoices; ++v)
        {
            gp.patternIndex[(size_t) v] = juce::jlimit (0, AudioEngine::bankSize - 1, (int) patterns.getProperty (voiceKey (v), 0));
            overrideMapFromVar (overrides.getProperty (voiceKey (v), juce::var()), gp.overrides[(size_t) v], v, engine.getDrumEngine ((VoiceId) v));
        }
        overrideMapFromVar (slotVar.getProperty ("delayOverrides", juce::var()), gp.delayOverrides, noVoice);
    }

    auto* songArr = rootVar.getProperty ("song", juce::var()).getArray();
    int count = juce::jmin (songArr->size(), AudioEngine::maxSongSections);
    for (int i = 0; i < count; ++i)
    {
        auto sectionVar = (*songArr)[i];
        auto& section = engine.songSectionAt (i);
        section.globalPatternSlot.store (juce::jlimit (0, AudioEngine::globalPatternBankSize - 1, (int) sectionVar.getProperty ("section", 0)));
        section.repeatCount.store (juce::jmax (1, (int) sectionVar.getProperty ("repeat", 1)));
        section.label = sectionVar.getProperty ("label", juce::String()).toString();
    }
    engine.setSongLength (count);

    // the loaded project becomes what the audio thread plays at its next step
    engine.publishAllPatterns();
    return true;
}
}
