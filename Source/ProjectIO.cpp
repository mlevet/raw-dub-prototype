#include "ProjectIO.h"

namespace RawDub
{
namespace
{

// Global Pattern JSON keys per voice, in VoiceId order. These are the
// pre-S3 field names ("kick", "kickOverrides", ...); the file format is
// unchanged. Temporary until S9 (new project format).
juce::String legacyVoiceKey (int voice)
{
    static const char* const keys[numVoices] = { "kick", "bass", "skank", "snare", "hihat", "perc", "lead" };
    return keys[voice];
}

// File numbering of curve and override ids (temporary until S9). Before S6 each
// instrument's enum held DelaySend; it has since moved to VoiceParamID, so
// every later engine id shifted down by one. Files keep the OLD numbering:
// the send's curve/override is written under the old DelaySend id, and the
// engine ids above it are written +1. The reserved Send1 is stored under
// voiceParamIdBase + 1, an id no old file used.
constexpr int legacyDelaySendId[numVoices] = { 4, 11, 3, 6, 4, 7, 14 };   // Kick, Bass, Skank, Snare, HiHat, Perc, Lead
constexpr int noVoice = -1;   // the delay's own pattern/overrides: no send, ids unchanged

int engineIdToFile (int voice, int id)
{
    return voice != noVoice && id >= legacyDelaySendId[voice] ? id + 1 : id;
}

int voiceIdToFile (int voice, int voiceParam)   // voiceParam: a VoiceParamID value
{
    return voiceParam == (int) VoiceParamID::Send0 ? legacyDelaySendId[voice] : voiceParamIdBase + voiceParam;
}

// File id -> in-memory id (engine or voice-scope), or -1 if it does not exist.
// File ids are untrusted input, so every path is bounds-checked here.
int fileIdToMemory (int voice, int fileId)
{
    if (fileId < 0)
        return -1;
    if (voice != noVoice && fileId >= voiceParamIdBase)
        return fileId - voiceParamIdBase < numVoiceParams && fileId != voiceParamIdBase
                   ? fileId : -1;                                  // Send1 (base + 1); base + 0 is never written
    if (fileId >= maxParamsPerInstrument)
        return -1;
    if (voice == noVoice)
        return fileId;
    const int d = legacyDelaySendId[voice];
    if (fileId == d)
        return voiceParamId (VoiceParamID::Send0);
    return fileId > d ? fileId - 1 : fileId;
}

juce::var curveToVar (const PointCurve& curve);
void curveFromVar (const juce::var& v, PointCurve& curve);
juce::var overrideMapToVar (const AudioEngine::OverrideSlots& slots, int voice);
void overrideMapFromVar (const juce::var& v, AudioEngine::OverrideSlots& slots, int voice);

juce::var patternToVar (const StepPattern& pattern, int voice)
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

    // Sparse, generic per-parameter curves (see StepPattern::curves) -
    // "any continuous parameter can become curve-capable," so this is
    // keyed by paramId (a fixed array indexed directly by it, not a
    // fixed field per parameter - see StepPattern.h). Usually empty or
    // small - only params someone actually requested a curve for are
    // active at all.
    {
        const auto& slots = pattern.getCurveSlots();
        const auto& voiceSlots = pattern.getVoiceCurveSlots();
        bool anyActive = false;
        for (const auto& slot : slots)
            if (slot.active.load())
                { anyActive = true; break; }
        for (const auto& slot : voiceSlots)
            if (slot.active.load())
                { anyActive = true; break; }

        if (anyActive)
        {
            auto* curvesObj = new juce::DynamicObject();
            for (int id = 0; id < (int) slots.size(); ++id)
                if (slots[(size_t) id].active.load())
                    curvesObj->setProperty (juce::String (engineIdToFile (voice, id)), curveToVar (slots[(size_t) id].curve));
            if (voice != noVoice)
                for (int id = 0; id < (int) voiceSlots.size(); ++id)
                    if (voiceSlots[(size_t) id].active.load())
                        curvesObj->setProperty (juce::String (voiceIdToFile (voice, id)), curveToVar (voiceSlots[(size_t) id].curve));
            obj->setProperty ("curves", juce::var (curvesObj));
        }
    }

    return juce::var (obj);
}

void patternFromVar (const juce::var& v, StepPattern& pattern, int voice)
{
    if (! v.isObject())
        return;

    pattern.setActiveLength ((int) v.getProperty ("activeLength", pattern.getActiveLength()));

    auto* onArr = v.getProperty ("on", juce::var()).getArray();
    auto* levelArr = v.getProperty ("levels", juce::var()).getArray();
    auto* offsetArr = v.getProperty ("offsets", juce::var()).getArray();
    if (onArr == nullptr)
        return;

    for (int i = 0; i < StepPattern::maxLength && i < onArr->size(); ++i)
    {
        pattern.setOn (i, (bool) (*onArr)[i]);
        if (levelArr != nullptr && i < levelArr->size())
            pattern.setLevel (i, (StepLevel) (int) (*levelArr)[i]);
        if (offsetArr != nullptr && i < offsetArr->size())
            pattern.setSemitoneOffset (i, (int) (*offsetArr)[i]);
    }

    // "curves" is absent on older/legacy project files (or any pattern
    // that never had one requested) - that's just "no curves," not an
    // error, so there's nothing to restore and every param falls back to
    // its base/override value exactly as it always has.
    auto curvesVar = v.getProperty ("curves", juce::var());
    if (auto* curvesObj = curvesVar.getDynamicObject())
    {
        for (const auto& prop : curvesObj->getProperties())
        {
            int paramId = prop.name.toString().getIntValue();
            // paramId comes from a JSON key, i.e. untrusted input (a
            // hand-edited or future-version project file) - StepPattern::
            // curves is now a fixed array, so an out-of-range id must be
            // rejected HERE, at the actual system boundary, rather than
            // trusted through to an out-of-bounds array access.
            paramId = fileIdToMemory (voice, paramId);
            if (paramId < 0)
                continue;
            auto& curve = pattern.getOrCreateCurve (paramId, 0.5f);
            curveFromVar (prop.value, curve);
        }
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

// Old saves (from before SawMix became a normal curve-capable param)
// stored its curve in a dedicated "sawMixCurve" property that existed
// on every slot, flat-by-default even when the user never touched it.
// Migrate it into the new generic curves map only if it actually holds
// an authored shape (isFlat() == false) - otherwise every legacy save
// would materialize a needless flat/expanded curve row on every single
// slot. Skipped entirely if the pattern already picked up a SawMix
// curve the normal way (patternFromVar, called just before this, would
// have already populated it from a "curves" property on newer saves).
void migrateLegacySawMixCurve (const juce::var& slotVar, StepPattern& pattern)
{
    if (pattern.hasCurve ((int) SkankParamID::SawMix))
        return;
    PointCurve legacy;
    curveFromVar (slotVar.getProperty ("sawMixCurve", juce::var()), legacy);
    if (! legacy.isFlat())
        pattern.getOrCreateCurve ((int) SkankParamID::SawMix, 0.5f).copyFrom (legacy);
}

// Sparse per-instrument section-override storage (see AudioEngine::
// OverrideSlots, a fixed array indexed by paramId, not a map) - nested
// object keyed by paramId-as-string, same "absent entry = default/
// inactive" convention patternToVar already uses for StepPattern::
// curves. Only slots someone actually touched (see ParamOverride::
// everTouched) are serialized at all, so an untouched Global Pattern's
// overrides serialize as empty objects, not 16-ish always-present
// zeroed fields per instrument. everTouched (not active) is
// deliberately the sparseness check here - a toggled-off-but-configured
// override must still round-trip (see ParamOverride's own comment).
juce::var overrideMapToVar (const AudioEngine::OverrideSlots& slots, int voice)
{
    auto* obj = new juce::DynamicObject();
    auto write = [&] (const AudioEngine::ParamOverride& ov, int fileId)
    {
        if (! ov.everTouched.load())
            return;
        auto* entry = new juce::DynamicObject();
        entry->setProperty ("active", ov.active.load());
        entry->setProperty ("value", (double) ov.value.load());
        entry->setProperty ("hasCurve", ov.hasCurve.load());
        entry->setProperty ("curve", curveToVar (ov.curve));
        obj->setProperty (juce::String (fileId), juce::var (entry));
    };
    for (int id = 0; id < (int) slots.size(); ++id)
        write (slots.engine[(size_t) id], engineIdToFile (voice, id));
    if (voice != noVoice)
        for (int id = 0; id < numVoiceParams; ++id)
            write (slots.voice[(size_t) id], voiceIdToFile (voice, id));
    return juce::var (obj);
}

void overrideMapFromVar (const juce::var& v, AudioEngine::OverrideSlots& slots, int voice)
{
    // reset every slot first - a key absent from v (legacy save, or a
    // slot simply never touched) must end up fully default, same as an
    // absent std::map entry always was.
    AudioEngine::clearOverrides (slots);

    auto* obj = v.getDynamicObject();
    if (obj == nullptr)
        return;

    for (const auto& prop : obj->getProperties())
    {
        // the id comes from a JSON key, i.e. untrusted input - fileIdToMemory
        // rejects anything that is not a real slot rather than trusting it
        // through to an out-of-bounds array access.
        int paramId = fileIdToMemory (voice, prop.name.toString().getIntValue());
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

// Instrument pattern banks - see project_raw_dub_song_architecture
// memory. Saves every slot in the bank plus which one is currently
// selected, not just the live pattern - so switching banks and saving
// preserves every slot's own material.
// Kick's continuous params by JSON key. Keys are part of the file format:
// never rename one (the first seven predate the layered kick).
const std::pair<const char*, KickParamID> kickParamKeys[] = {
    { "tune", KickParamID::Tune },             { "punch", KickParamID::Punch },
    { "decay", KickParamID::Decay },           { "drive", KickParamID::Drive },
    { "cutoff", KickParamID::Cutoff },         { "resonance", KickParamID::Resonance },
    { "sweep", KickParamID::Sweep },
    { "attack", KickParamID::Attack },         { "hold", KickParamID::Hold },
    { "knockLevel", KickParamID::KnockLevel }, { "knockTune", KickParamID::KnockTune },
    { "knockDecay", KickParamID::KnockDecay }, { "click", KickParamID::Click },
    { "asym", KickParamID::Asym },
    { "sampleLevel", KickParamID::SampleLevel }, { "sampleTune", KickParamID::SampleTune },
    { "synthLevel", KickParamID::SynthLevel }, { "bits", KickParamID::Bits },
    { "crush", KickParamID::Crush },
};

// Drum sample layers (Sampler.h, DrumLayers): the five knobs live in the
// instrument's "params"; the file itself as "sample" (absolute path) +
// "sampleRel" (relative to the project file, tried first on load, so a
// project folder that moves with its samples still finds them). Never
// the audio itself.
const std::pair<const char*, std::atomic<float> DrumLayers::*> layerParamKeys[] = {
    { "sampleLevel", &DrumLayers::sampleLevel }, { "sampleTune", &DrumLayers::sampleTune },
    { "synthLevel", &DrumLayers::synthLevel }, { "bits", &DrumLayers::bits }, { "crush", &DrumLayers::crushHz },
};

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

void saveLayers (juce::DynamicObject* params, juce::DynamicObject* obj, DrumLayers& layers, const juce::File& projectFile)
{
    if (params != nullptr)
        for (const auto& [key, member] : layerParamKeys)
            params->setProperty (key, (double) (layers.*member).load());
    saveSampleRef (obj, layers.samplePath, projectFile);
}

void loadLayers (const juce::var& params, const juce::var& obj, DrumLayers& layers, SampleStore& store, const juce::File& projectFile, bool withParams)
{
    if (withParams)
        for (const auto& [key, member] : layerParamKeys)
            (layers.*member).store ((float) (double) params.getProperty (key, (double) (layers.*member).load()));

    auto file = sampleRefFile (obj, projectFile);
    if (file == juce::File())
        layers.clearSample(); // this project has none - don't keep the previous project's
    else
        layers.loadSample (store, file);
}

// Bass engine params (Phase 4) by JSON key, with the value a file saved
// before they existed must load as (= the shipped default, under which a
// Classic bass sounds exactly as it always did).
const std::tuple<const char*, BassParamID, float> bassEngineKeys[] = {
    { "warmth", BassParamID::Warmth, 0.12f },   { "color", BassParamID::Color, 0.3f },
    { "colorEnv", BassParamID::ColorEnv, 0.0f }, { "colorDecayMs", BassParamID::ColorDecay, 150.0f },
    { "sub", BassParamID::Sub, 0.0f },          { "ratio", BassParamID::Ratio, 1.0f },
    { "feedback", BassParamID::Feedback, 0.0f }, { "glideMs", BassParamID::Glide, 0.0f },
    { "driftCents", BassParamID::Drift, 0.0f },
};

// Bumped when Kick's params change meaning. 1 (absent in the file) = the
// pre-layers kick: Tune was the sweep's START pitch (30-150 Hz, always
// landing an octave lower) and Decay's range began at 50 ms.
constexpr int kickFormatVersion = 2;

// Re-expresses a curve's normalized points in a new range, through a
// transform of the real value - curves store 0-1 positions within their
// param's range, so a range change alone would silently move them.
void remapCurve (PointCurve& curve, float oldLo, float oldHi, float newLo, float newHi, float (*transform) (float))
{
    for (int i = 0; i < curve.getPointCount(); ++i)
    {
        float value = transform (oldLo + curve.getPointValue (i) * (oldHi - oldLo));
        curve.setPointValue (i, (value - newLo) / (newHi - newLo));
    }
}

// A version-1 project rendered through the layered kick sounds identical
// once: body = old Tune / 2 with a 12-semitone sweep (the old fixed
// octave), no attack/hold (decay from the first sample, as before), no
// knock/click/asym. Old pattern curves and section overrides on Tune and
// Decay are rescaled to the new ranges (Tune 15-120, Decay 10-800).
void migrateLegacyKick (AudioEngine& engine)
{
    auto halve = [] (float v) { return v * 0.5f; };
    auto same = [] (float v) { return v; };
    constexpr int tuneId = (int) KickParamID::Tune, decayId = (int) KickParamID::Decay;

    auto& kick = engine.kick;
    kick.tuneHz.store (kick.tuneHz.load() * 0.5f);
    kick.sweepSemitones.store (12.0f);
    kick.attackMs.store (0.0f);
    kick.holdMs.store (0.0f);
    kick.knockLevel.store (0.0f);
    kick.clickLevel.store (0.0f);
    kick.asym.store (0.0f);

    for (auto& pattern : engine.bank<VoiceId::Kick>())
    {
        if (auto* curve = pattern.findCurve (tuneId))
            remapCurve (*curve, 30.0f, 150.0f, 15.0f, 120.0f, halve);
        if (auto* curve = pattern.findCurve (decayId))
            remapCurve (*curve, 50.0f, 800.0f, 10.0f, 800.0f, same);
    }

    for (auto& gp : engine.globalPatterns)
    {
        auto& tuneOv = gp.overrides[(size_t) VoiceId::Kick][(size_t) tuneId];
        tuneOv.value.store (tuneOv.value.load() * 0.5f); // flat override values are real Hz, not normalized
        if (tuneOv.hasCurve.load())
            remapCurve (tuneOv.curve, 30.0f, 150.0f, 15.0f, 120.0f, halve);

        auto& decayOv = gp.overrides[(size_t) VoiceId::Kick][(size_t) decayId];
        if (decayOv.hasCurve.load())
            remapCurve (decayOv.curve, 50.0f, 800.0f, 10.0f, 800.0f, same);
    }
}

juce::var kickBankToVar (AudioEngine& engine)
{
    juce::Array<juce::var> arr;
    for (auto& p : engine.bank<VoiceId::Kick>())
        arr.add (patternToVar (p, (int) VoiceId::Kick));
    return arr;
}

juce::var bassBankToVar (AudioEngine& engine)
{
    juce::Array<juce::var> arr;
    for (auto& p : engine.bank<VoiceId::Bass>())
        arr.add (patternToVar (p, (int) VoiceId::Bass));
    return arr;
}

juce::var snareBankToVar (AudioEngine& engine)
{
    juce::Array<juce::var> arr;
    for (auto& p : engine.bank<VoiceId::Snare>())
        arr.add (patternToVar (p, (int) VoiceId::Snare));
    return arr;
}

juce::var hihatBankToVar (AudioEngine& engine)
{
    juce::Array<juce::var> arr;
    for (auto& p : engine.bank<VoiceId::HiHat>())
        arr.add (patternToVar (p, (int) VoiceId::HiHat));
    return arr;
}

juce::var percBankToVar (AudioEngine& engine)
{
    juce::Array<juce::var> arr;
    for (auto& p : engine.bank<VoiceId::Perc>())
        arr.add (patternToVar (p, (int) VoiceId::Perc));
    return arr;
}

// Perc's own continuous params by JSON key (its sample layer's five go
// through saveLayers/loadLayers like the other drums').
const std::pair<const char*, PercParamID> percParamKeys[] = {
    { "tune", PercParamID::Tune },   { "ring", PercParamID::Ring },         { "crack", PercParamID::Crack },
    { "noiseMix", PercParamID::NoiseMix }, { "decay", PercParamID::Decay }, { "drive", PercParamID::Drive },
    { "cutoff", PercParamID::Cutoff },
};

juce::var leadBankToVar (AudioEngine& engine)
{
    juce::Array<juce::var> arr;
    for (auto& p : engine.bank<VoiceId::Lead>())
        arr.add (patternToVar (p, (int) VoiceId::Lead));
    return arr;
}

const std::pair<const char*, LeadParamID> leadParamKeys[] = {
    { "tune", LeadParamID::Tune },           { "color", LeadParamID::Color },       { "colorEnv", LeadParamID::ColorEnv },
    { "ratio", LeadParamID::Ratio },         { "cutoff", LeadParamID::Cutoff },     { "resonance", LeadParamID::Resonance },
    { "filterEnv", LeadParamID::FilterEnv }, { "attack", LeadParamID::Attack },     { "length", LeadParamID::Length },
    { "release", LeadParamID::Release },     { "glide", LeadParamID::Glide },       { "vibratoDepth", LeadParamID::VibratoDepth },
    { "vibratoRate", LeadParamID::VibratoRate }, { "drive", LeadParamID::Drive },
};

juce::var skankBankToVar (AudioEngine& engine)
{
    juce::Array<juce::var> arr;
    for (auto& slot : engine.bank<VoiceId::Skank>())
    {
        auto* obj = new juce::DynamicObject();
        // SawMix's curve rides along inside "pattern" now (steps.curves,
        // keyed by SkankParamID::SawMix), same as every other
        // curve-capable param - no dedicated property needed any more.
        // Loading still reads the old "sawMixCurve" property for
        // pre-existing saves (see skankBankFromVar's migration).
        obj->setProperty ("pattern", patternToVar (slot.steps, (int) VoiceId::Skank));

        juce::Array<juce::var> chordArr;
        for (int i = 0; i < StepPattern::maxLength; ++i)
            chordArr.add (slot.getChordIsMinor (i));
        obj->setProperty ("chordIsMinor", chordArr);

        arr.add (juce::var (obj));
    }
    return arr;
}
}

juce::File ProjectIO::getDefaultProjectFile()
{
    auto dir = juce::File::getSpecialLocation (juce::File::userApplicationDataDirectory)
                   .getChildFile ("RawDubPrototype");
    dir.createDirectory();
    return dir.getChildFile ("project.json");
}

bool ProjectIO::save (AudioEngine& engine, const juce::File& file)
{
    auto* root = new juce::DynamicObject();
    root->setProperty ("tempo", engine.getTempoBpm());

    // Send effect on the whole mix, not a sequenced instrument - no
    // pattern bank, just its five params plus bypass (see DubDelay.h).
    auto* delayParams = new juce::DynamicObject();
    delayParams->setProperty ("timeMs",   (double) engine.delay.timeMs.load());
    delayParams->setProperty ("sync",     engine.delay.syncDivision.load());
    delayParams->setProperty ("feedback", (double) engine.delay.feedback.load());
    delayParams->setProperty ("toneHz",   (double) engine.delay.toneHz.load());
    delayParams->setProperty ("drive",    (double) engine.delay.drive.load());
    delayParams->setProperty ("wet",      (double) engine.delay.wet.load());
    delayParams->setProperty ("bypass",   engine.delay.bypass.load());
    root->setProperty ("delay", juce::var (delayParams));
    // Feedback/Tone/Drive/Wet curves + Length - see AudioEngine::
    // delayPattern's comment (a curve+Length container, not a bank,
    // reuses the exact same StepPattern serialization every instrument
    // pattern already gets, its unused step on/off/level/pitch data
    // just rides along for free).
    root->setProperty ("delayPattern", patternToVar (engine.delayPattern, noVoice));

    auto* kickParams = new juce::DynamicObject();
    for (const auto& [key, id] : kickParamKeys)
        kickParams->setProperty (key, (double) engine.kick.getParam (id)->load());
    kickParams->setProperty ("delaySend", (double) engine.mix[(size_t) RawDub::VoiceId::Kick].sends[0].load());
    kickParams->setProperty ("volume", (double) engine.mix[(size_t) RawDub::VoiceId::Kick].level.load());
    kickParams->setProperty ("muted", engine.mix[(size_t) RawDub::VoiceId::Kick].mute.load());

    auto* kickObj = new juce::DynamicObject();
    kickObj->setProperty ("version", kickFormatVersion);
    saveLayers (nullptr, kickObj, engine.kick.layers, file);
    kickObj->setProperty ("params", juce::var (kickParams));
    kickObj->setProperty ("currentPatternIndex", engine.getCurrentKickPatternIndex());
    kickObj->setProperty ("patternBank", kickBankToVar (engine));
    root->setProperty ("kick", juce::var (kickObj));

    auto* bassParams = new juce::DynamicObject();
    bassParams->setProperty ("tune",      (double) engine.bass.tuneHz.load());
    bassParams->setProperty ("drive",     (double) engine.bass.drive.load());
    bassParams->setProperty ("cutoff",    (double) engine.bass.cutoffHz.load());
    bassParams->setProperty ("resonance", (double) engine.bass.resonance.load());
    bassParams->setProperty ("length",    (double) engine.bass.decayMs.load());
    bassParams->setProperty ("volume",    (double) engine.mix[(size_t) RawDub::VoiceId::Bass].level.load());
    bassParams->setProperty ("muted", engine.mix[(size_t) RawDub::VoiceId::Bass].mute.load());
    bassParams->setProperty ("delaySend", (double) engine.mix[(size_t) RawDub::VoiceId::Bass].sends[0].load());
    bassParams->setProperty ("useAM",     engine.bass.useAMMode.load());
    bassParams->setProperty ("amRatio",   (double) engine.bass.amRatio.load());
    bassParams->setProperty ("amDepth",   (double) engine.bass.amDepth.load());
    bassParams->setProperty ("pitchEnvAmount", (double) engine.bass.pitchEnvAmount.load());
    bassParams->setProperty ("pitchEnvDecayMs", (double) engine.bass.pitchEnvDecayMs.load());
    bassParams->setProperty ("filterEnvAmount", (double) engine.bass.filterEnvAmount.load());
    bassParams->setProperty ("filterEnvDecayMs", (double) engine.bass.filterEnvDecayMs.load());
    bassParams->setProperty ("driveTransientAmount", (double) engine.bass.driveTransientAmount.load());
    bassParams->setProperty ("engine", engine.bass.engine.load());
    bassParams->setProperty ("legato", engine.bass.legato.load());
    for (const auto& [key, id, fallback] : bassEngineKeys)
        bassParams->setProperty (key, (double) engine.bass.getParam (id)->load());

    auto* bassObj = new juce::DynamicObject();
    bassObj->setProperty ("params", juce::var (bassParams));
    bassObj->setProperty ("currentPatternIndex", engine.getCurrentBassPatternIndex());
    bassObj->setProperty ("patternBank", bassBankToVar (engine));
    root->setProperty ("bass", juce::var (bassObj));

    auto* skankParams = new juce::DynamicObject();
    skankParams->setProperty ("tune",   (double) engine.skank.tuneHz.load());
    skankParams->setProperty ("sawMix", (double) engine.skank.sawMix.load());
    skankParams->setProperty ("decay",  (double) engine.skank.decayMs.load());
    skankParams->setProperty ("drive",  (double) engine.skank.drive.load());
    skankParams->setProperty ("minor",  engine.skank.minorChord.load());
    skankParams->setProperty ("volume", (double) engine.mix[(size_t) RawDub::VoiceId::Skank].level.load());
    skankParams->setProperty ("muted", engine.mix[(size_t) RawDub::VoiceId::Skank].mute.load());
    skankParams->setProperty ("delaySend", (double) engine.mix[(size_t) RawDub::VoiceId::Skank].sends[0].load());
    skankParams->setProperty ("engine", engine.skank.engine.load());
    skankParams->setProperty ("openVoicing", engine.skank.openVoicing.load());
    skankParams->setProperty ("cutoff", (double) engine.skank.cutoffHz.load());
    skankParams->setProperty ("resonance", (double) engine.skank.resonance.load());
    skankParams->setProperty ("color", (double) engine.skank.color.load());

    auto* skankObj = new juce::DynamicObject();
    skankObj->setProperty ("params", juce::var (skankParams));
    saveSampleRef (skankObj, engine.skank.sample.path, file);
    skankObj->setProperty ("currentPatternIndex", engine.getCurrentSkankPatternIndex());
    skankObj->setProperty ("patternBank", skankBankToVar (engine));
    root->setProperty ("skank", juce::var (skankObj));

    auto* snareParams = new juce::DynamicObject();
    snareParams->setProperty ("tune",     (double) engine.snare.tuneHz.load());
    snareParams->setProperty ("noiseMix", (double) engine.snare.noiseMix.load());
    snareParams->setProperty ("cutoff",   (double) engine.snare.cutoffHz.load());
    snareParams->setProperty ("resonance",(double) engine.snare.resonance.load());
    snareParams->setProperty ("decay",    (double) engine.snare.decayMs.load());
    snareParams->setProperty ("drive",    (double) engine.snare.drive.load());
    snareParams->setProperty ("volume",   (double) engine.mix[(size_t) RawDub::VoiceId::Snare].level.load());
    snareParams->setProperty ("muted", engine.mix[(size_t) RawDub::VoiceId::Snare].mute.load());
    snareParams->setProperty ("delaySend",(double) engine.mix[(size_t) RawDub::VoiceId::Snare].sends[0].load());
    snareParams->setProperty ("engine", engine.snare.engine.load());
    snareParams->setProperty ("modeSet", engine.snare.modeSet.load());
    snareParams->setProperty ("ring", (double) engine.snare.ringMs.load());
    snareParams->setProperty ("crack", (double) engine.snare.crack.load());

    auto* snareObj = new juce::DynamicObject();
    saveLayers (snareParams, snareObj, engine.snare.layers, file);
    snareObj->setProperty ("params", juce::var (snareParams));
    snareObj->setProperty ("currentPatternIndex", engine.getCurrentSnarePatternIndex());
    snareObj->setProperty ("patternBank", snareBankToVar (engine));
    root->setProperty ("snare", juce::var (snareObj));

    auto* hihatParams = new juce::DynamicObject();
    hihatParams->setProperty ("cutoff",   (double) engine.hihat.cutoffHz.load());
    hihatParams->setProperty ("resonance",(double) engine.hihat.resonance.load());
    hihatParams->setProperty ("decay",    (double) engine.hihat.decayMs.load());
    hihatParams->setProperty ("drive",    (double) engine.hihat.drive.load());
    hihatParams->setProperty ("volume",   (double) engine.mix[(size_t) RawDub::VoiceId::HiHat].level.load());
    hihatParams->setProperty ("muted", engine.mix[(size_t) RawDub::VoiceId::HiHat].mute.load());
    hihatParams->setProperty ("delaySend",(double) engine.mix[(size_t) RawDub::VoiceId::HiHat].sends[0].load());

    auto* hihatObj = new juce::DynamicObject();
    saveLayers (hihatParams, hihatObj, engine.hihat.layers, file);
    hihatObj->setProperty ("params", juce::var (hihatParams));
    hihatObj->setProperty ("currentPatternIndex", engine.getCurrentHiHatPatternIndex());
    hihatObj->setProperty ("patternBank", hihatBankToVar (engine));
    root->setProperty ("hihat", juce::var (hihatObj));

    auto* percParams = new juce::DynamicObject();
    for (const auto& [key, id] : percParamKeys)
        percParams->setProperty (key, (double) engine.perc.getParam (id)->load());
    percParams->setProperty ("modeSet", engine.perc.modeSet.load());
    percParams->setProperty ("delaySend", (double) engine.mix[(size_t) RawDub::VoiceId::Perc].sends[0].load());
    percParams->setProperty ("volume", (double) engine.mix[(size_t) RawDub::VoiceId::Perc].level.load());
    percParams->setProperty ("muted", engine.mix[(size_t) RawDub::VoiceId::Perc].mute.load());
    auto* percObj = new juce::DynamicObject();
    saveLayers (percParams, percObj, engine.perc.layers, file);
    percObj->setProperty ("params", juce::var (percParams));
    percObj->setProperty ("currentPatternIndex", engine.getCurrentPercPatternIndex());
    percObj->setProperty ("patternBank", percBankToVar (engine));
    root->setProperty ("perc", juce::var (percObj));

    auto* leadParams = new juce::DynamicObject();
    for (const auto& [key, id] : leadParamKeys)
        leadParams->setProperty (key, (double) engine.lead.getParam (id)->load());
    leadParams->setProperty ("engine", engine.lead.engine.load());
    leadParams->setProperty ("legato", engine.lead.legato.load());
    leadParams->setProperty ("delaySend", (double) engine.mix[(size_t) RawDub::VoiceId::Lead].sends[0].load());
    leadParams->setProperty ("volume", (double) engine.mix[(size_t) RawDub::VoiceId::Lead].level.load());
    leadParams->setProperty ("muted", engine.mix[(size_t) RawDub::VoiceId::Lead].mute.load());
    auto* leadObj = new juce::DynamicObject();
    leadObj->setProperty ("params", juce::var (leadParams));
    saveSampleRef (leadObj, engine.lead.sample.path, file);
    leadObj->setProperty ("currentPatternIndex", engine.getCurrentLeadPatternIndex());
    leadObj->setProperty ("patternBank", leadBankToVar (engine));
    root->setProperty ("lead", juce::var (leadObj));

    // Global Patterns - see project_raw_dub_song_architecture memory.
    // No musical data, just five saved indices per slot, plus optional
    // section-level voicing overrides (see AudioEngine::OverrideSlots -
    // one sparse array per instrument, covering every curve/override-
    // capable param on it now, not just Bass Drive/Cutoff/Resonance and
    // Skank Decay). Overrides are independent of "used" (edited through
    // their own controls, not created by Save), so they serialize
    // regardless of whether the slot has a saved combination.
    juce::Array<juce::var> globalPatternsArr;
    for (int i = 0; i < AudioEngine::globalPatternBankSize; ++i)
    {
        auto* obj = new juce::DynamicObject();
        obj->setProperty ("used", engine.isGlobalPatternUsed (i));
        // recall into a scratch state would be needed to read these
        // back out cleanly, but the struct is a simple public
        // aggregate on AudioEngine, so read it directly instead
        const auto& gp = engine.globalPatterns[(size_t) i];
        if (engine.isGlobalPatternUsed (i))
        {
            for (int v = 0; v < numVoices; ++v)
                obj->setProperty (legacyVoiceKey (v), gp.patternIndex[(size_t) v]);
        }
        for (int v = 0; v < numVoices; ++v)
            obj->setProperty (legacyVoiceKey (v) + "Overrides", overrideMapToVar (gp.overrides[(size_t) v], v));
        obj->setProperty ("delayOverrides", overrideMapToVar (gp.delayOverrides, noVoice));
        globalPatternsArr.add (juce::var (obj));
    }
    root->setProperty ("globalPatterns", globalPatternsArr);

    // Song Mode - see project_raw_dub_song_architecture memory. Just an
    // ordered list of {which Global Pattern, how many times, label} -
    // only the section list is saved, never the transient "currently
    // engaged/which section is playing" playback state, same as
    // playing/stopped itself is never persisted.
    juce::Array<juce::var> songArr;
    for (int i = 0; i < engine.getSongLength(); ++i)
    {
        const auto& section = engine.songSectionAt (i);
        auto* obj = new juce::DynamicObject();
        obj->setProperty ("globalPattern", section.globalPatternSlot.load());
        obj->setProperty ("repeat", section.repeatCount.load());
        obj->setProperty ("label", section.label);
        songArr.add (juce::var (obj));
    }
    root->setProperty ("song", songArr);

    juce::var rootVar (root);
    return file.replaceWithText (juce::JSON::toString (rootVar));
}

bool ProjectIO::load (AudioEngine& engine, const juce::File& file)
{
    if (! file.existsAsFile())
        return false;

    auto rootVar = juce::JSON::parse (file.loadFileAsString());
    if (! rootVar.isObject())
        return false;

    engine.setTempoBpm ((double) rootVar.getProperty ("tempo", engine.getTempoBpm()));

    // set while reading "kick" below, acted on at the very end - the
    // migration also rewrites Global Pattern overrides, which load later
    bool legacyKick = false;

    // absent "delay" on older project files is just "no delay saved
    // yet," not an error - every property below already falls back to
    // the engine's current (shipped-default) value
    auto delayVar = rootVar.getProperty ("delay", juce::var());
    if (delayVar.isObject())
    {
        engine.delay.timeMs.store   ((float) (double) delayVar.getProperty ("timeMs",   (double) engine.delay.timeMs.load()));
        // absent = saved before tempo sync existed: those projects used the Time knob, so Free (0)
        engine.delay.syncDivision.store (juce::jlimit (0, DubDelay::numSyncDivisions - 1, (int) delayVar.getProperty ("sync", 0)));
        engine.delay.feedback.store ((float) (double) delayVar.getProperty ("feedback", (double) engine.delay.feedback.load()));
        engine.delay.toneHz.store   ((float) (double) delayVar.getProperty ("toneHz",   (double) engine.delay.toneHz.load()));
        engine.delay.drive.store    ((float) (double) delayVar.getProperty ("drive",    (double) engine.delay.drive.load()));
        engine.delay.wet.store      ((float) (double) delayVar.getProperty ("wet",      (double) engine.delay.wet.load()));
        engine.delay.bypass.store   ((bool) delayVar.getProperty ("bypass", engine.delay.bypass.load()));
    }
    // a loaded project's delay buffer should never carry over old audio
    // energy from whatever was playing before Open was clicked
    engine.delay.clearBuffer();
    // absent entirely = legacy save from before Delay curves existed -
    // patternFromVar leaves activeLength/curves at their defaults
    patternFromVar (rootVar.getProperty ("delayPattern", juce::var()), engine.delayPattern, noVoice);

    auto kickVar = rootVar.getProperty ("kick", juce::var());
    if (kickVar.isObject())
    {
        auto p = kickVar.getProperty ("params", juce::var());
        for (const auto& [key, id] : kickParamKeys)
        {
            auto* param = engine.kick.getParam (id);
            param->store ((float) (double) p.getProperty (key, (double) param->load()));
        }
        engine.mix[(size_t) RawDub::VoiceId::Kick].sends[0].store ((float) (double) p.getProperty ("delaySend", (double) engine.mix[(size_t) RawDub::VoiceId::Kick].sends[0].load()));
        engine.mix[(size_t) RawDub::VoiceId::Kick].level.store  ((float) (double) p.getProperty ("volume", (double) engine.mix[(size_t) RawDub::VoiceId::Kick].level.load()));
        engine.mix[(size_t) RawDub::VoiceId::Kick].mute.store  ((bool) p.getProperty ("muted", engine.mix[(size_t) RawDub::VoiceId::Kick].mute.load()));
        legacyKick = (int) kickVar.getProperty ("version", 1) < kickFormatVersion;
        loadLayers (p, kickVar, engine.kick.layers, engine.samples, file, false); // its knobs are in kickParamKeys

        auto* bankArr = kickVar.getProperty ("patternBank", juce::var()).getArray();
        if (bankArr != nullptr)
        {
            for (int i = 0; i < AudioEngine::bankSize && i < bankArr->size(); ++i)
                patternFromVar ((*bankArr)[i], engine.bank<VoiceId::Kick>()[(size_t) i], (int) VoiceId::Kick);
            engine.setCurrentKickPatternIndex ((int) kickVar.getProperty ("currentPatternIndex", 0));
        }
        else
        {
            // legacy single-pattern save, from before pattern banks existed
            patternFromVar (kickVar.getProperty ("pattern", juce::var()), engine.bank<VoiceId::Kick>()[0], (int) VoiceId::Kick);
            engine.setCurrentKickPatternIndex (0);
        }
    }

    auto bassVar = rootVar.getProperty ("bass", juce::var());
    if (bassVar.isObject())
    {
        auto p = bassVar.getProperty ("params", juce::var());
        engine.bass.tuneHz.store    ((float) (double) p.getProperty ("tune",      (double) engine.bass.tuneHz.load()));
        engine.bass.drive.store     ((float) (double) p.getProperty ("drive",     (double) engine.bass.drive.load()));
        engine.bass.cutoffHz.store  ((float) (double) p.getProperty ("cutoff",    (double) engine.bass.cutoffHz.load()));
        engine.bass.resonance.store ((float) (double) p.getProperty ("resonance", (double) engine.bass.resonance.load()));
        engine.bass.decayMs.store   ((float) (double) p.getProperty ("length",    (double) engine.bass.decayMs.load()));
        engine.mix[(size_t) RawDub::VoiceId::Bass].level.store   ((float) (double) p.getProperty ("volume",    (double) engine.mix[(size_t) RawDub::VoiceId::Bass].level.load()));
        engine.mix[(size_t) RawDub::VoiceId::Bass].mute.store   ((bool) p.getProperty ("muted", engine.mix[(size_t) RawDub::VoiceId::Bass].mute.load()));
        engine.mix[(size_t) RawDub::VoiceId::Bass].sends[0].store ((float) (double) p.getProperty ("delaySend", (double) engine.mix[(size_t) RawDub::VoiceId::Bass].sends[0].load()));
        engine.bass.useAMMode.store ((bool) p.getProperty ("useAM", engine.bass.useAMMode.load()));
        engine.bass.amRatio.store  ((float) (double) p.getProperty ("amRatio",   (double) engine.bass.amRatio.load()));
        engine.bass.amDepth.store  ((float) (double) p.getProperty ("amDepth",   (double) engine.bass.amDepth.load()));
        engine.bass.pitchEnvAmount.store ((float) (double) p.getProperty ("pitchEnvAmount", (double) engine.bass.pitchEnvAmount.load()));
        engine.bass.pitchEnvDecayMs.store ((float) (double) p.getProperty ("pitchEnvDecayMs", (double) engine.bass.pitchEnvDecayMs.load()));
        engine.bass.filterEnvAmount.store ((float) (double) p.getProperty ("filterEnvAmount", (double) engine.bass.filterEnvAmount.load()));
        engine.bass.filterEnvDecayMs.store ((float) (double) p.getProperty ("filterEnvDecayMs", (double) engine.bass.filterEnvDecayMs.load()));
        engine.bass.driveTransientAmount.store ((float) (double) p.getProperty ("driveTransientAmount", (double) engine.bass.driveTransientAmount.load()));
        // engines (Phase 4): absent = saved before they existed -> Classic
        // with the old fixed values (Warmth 0.12 etc.), never whatever the
        // previous project had
        engine.bass.engine.store (juce::jlimit (0, (int) BassEngine::Count - 1, (int) p.getProperty ("engine", (int) BassEngine::Classic)));
        engine.bass.legato.store ((bool) p.getProperty ("legato", false));
        for (const auto& [key, id, fallback] : bassEngineKeys)
            engine.bass.getParam (id)->store ((float) (double) p.getProperty (key, (double) fallback));

        auto* bankArr = bassVar.getProperty ("patternBank", juce::var()).getArray();
        if (bankArr != nullptr)
        {
            for (int i = 0; i < AudioEngine::bankSize && i < bankArr->size(); ++i)
                patternFromVar ((*bankArr)[i], engine.bank<VoiceId::Bass>()[(size_t) i], (int) VoiceId::Bass);
            engine.setCurrentBassPatternIndex ((int) bassVar.getProperty ("currentPatternIndex", 0));
        }
        else
        {
            patternFromVar (bassVar.getProperty ("pattern", juce::var()), engine.bank<VoiceId::Bass>()[0], (int) VoiceId::Bass);
            engine.setCurrentBassPatternIndex (0);
        }
    }

    auto skankVar = rootVar.getProperty ("skank", juce::var());
    if (skankVar.isObject())
    {
        auto p = skankVar.getProperty ("params", juce::var());
        engine.skank.tuneHz.store    ((float) (double) p.getProperty ("tune",   (double) engine.skank.tuneHz.load()));
        engine.skank.sawMix.store    ((float) (double) p.getProperty ("sawMix", (double) engine.skank.sawMix.load()));
        engine.skank.decayMs.store   ((float) (double) p.getProperty ("decay",  (double) engine.skank.decayMs.load()));
        engine.skank.drive.store     ((float) (double) p.getProperty ("drive",  (double) engine.skank.drive.load()));
        engine.skank.minorChord.store ((bool) p.getProperty ("minor", engine.skank.minorChord.load()));
        engine.mix[(size_t) RawDub::VoiceId::Skank].level.store    ((float) (double) p.getProperty ("volume", (double) engine.mix[(size_t) RawDub::VoiceId::Skank].level.load()));
        engine.mix[(size_t) RawDub::VoiceId::Skank].mute.store    ((bool) p.getProperty ("muted", engine.mix[(size_t) RawDub::VoiceId::Skank].mute.load()));
        engine.mix[(size_t) RawDub::VoiceId::Skank].sends[0].store ((float) (double) p.getProperty ("delaySend", (double) engine.mix[(size_t) RawDub::VoiceId::Skank].sends[0].load()));
        // engines (Phase 5): absent = saved before them -> Classic, close
        // voicing, filter off (the original sound)
        engine.skank.engine.store (juce::jlimit (0, (int) SkankEngine::Count - 1, (int) p.getProperty ("engine", (int) SkankEngine::Classic)));
        engine.skank.openVoicing.store ((bool) p.getProperty ("openVoicing", false));
        engine.skank.cutoffHz.store ((float) (double) p.getProperty ("cutoff", 20000.0));
        engine.skank.resonance.store ((float) (double) p.getProperty ("resonance", 0.1));
        engine.skank.color.store ((float) (double) p.getProperty ("color", 0.5));
        if (auto sampleFile = sampleRefFile (skankVar, file); sampleFile != juce::File())
            engine.skank.sample.load (engine.samples, sampleFile);
        else
            engine.skank.sample.clear();

        auto* bankArr = skankVar.getProperty ("patternBank", juce::var()).getArray();
        if (bankArr != nullptr)
        {
            for (int i = 0; i < AudioEngine::bankSize && i < bankArr->size(); ++i)
            {
                auto slotVar = (*bankArr)[i];
                patternFromVar (slotVar.getProperty ("pattern", juce::var()), engine.bank<VoiceId::Skank>()[(size_t) i].steps, (int) VoiceId::Skank);
                migrateLegacySawMixCurve (slotVar, engine.bank<VoiceId::Skank>()[(size_t) i].steps);

                // absent entirely = legacy save from before per-step chord
                // quality existed - every step defaults to major (false),
                // already correct from construction
                auto* chordArr = slotVar.getProperty ("chordIsMinor", juce::var()).getArray();
                if (chordArr != nullptr)
                    for (int step = 0; step < StepPattern::maxLength && step < chordArr->size(); ++step)
                        engine.bank<VoiceId::Skank>()[(size_t) i].setChordIsMinor (step, (bool) (*chordArr)[step]);
            }
            engine.setCurrentSkankPatternIndex ((int) skankVar.getProperty ("currentPatternIndex", 0));
        }
        else
        {
            // legacy single-pattern save
            patternFromVar (skankVar.getProperty ("pattern", juce::var()), engine.bank<VoiceId::Skank>()[0].steps, (int) VoiceId::Skank);
            migrateLegacySawMixCurve (skankVar, engine.bank<VoiceId::Skank>()[0].steps);
            engine.setCurrentSkankPatternIndex (0);
        }
    }

    auto snareVar = rootVar.getProperty ("snare", juce::var());
    if (snareVar.isObject())
    {
        auto p = snareVar.getProperty ("params", juce::var());
        engine.snare.tuneHz.store    ((float) (double) p.getProperty ("tune",      (double) engine.snare.tuneHz.load()));
        engine.snare.noiseMix.store  ((float) (double) p.getProperty ("noiseMix",  (double) engine.snare.noiseMix.load()));
        engine.snare.cutoffHz.store  ((float) (double) p.getProperty ("cutoff",    (double) engine.snare.cutoffHz.load()));
        engine.snare.resonance.store ((float) (double) p.getProperty ("resonance", (double) engine.snare.resonance.load()));
        engine.snare.decayMs.store   ((float) (double) p.getProperty ("decay",     (double) engine.snare.decayMs.load()));
        engine.snare.drive.store     ((float) (double) p.getProperty ("drive",     (double) engine.snare.drive.load()));
        engine.mix[(size_t) RawDub::VoiceId::Snare].level.store    ((float) (double) p.getProperty ("volume",    (double) engine.mix[(size_t) RawDub::VoiceId::Snare].level.load()));
        engine.mix[(size_t) RawDub::VoiceId::Snare].mute.store    ((bool) p.getProperty ("muted", engine.mix[(size_t) RawDub::VoiceId::Snare].mute.load()));
        engine.mix[(size_t) RawDub::VoiceId::Snare].sends[0].store ((float) (double) p.getProperty ("delaySend", (double) engine.mix[(size_t) RawDub::VoiceId::Snare].sends[0].load()));
        loadLayers (p, snareVar, engine.snare.layers, engine.samples, file, true);
        // Modal engine (Phase 6): absent = saved before it -> Classic
        engine.snare.engine.store (juce::jlimit (0, 1, (int) p.getProperty ("engine", 0)));
        engine.snare.modeSet.store (juce::jlimit (0, numModeSets - 1, (int) p.getProperty ("modeSet", 0)));
        engine.snare.ringMs.store ((float) (double) p.getProperty ("ring", 150.0));
        engine.snare.crack.store ((float) (double) p.getProperty ("crack", 0.3));

        auto* bankArr = snareVar.getProperty ("patternBank", juce::var()).getArray();
        if (bankArr != nullptr)
        {
            for (int i = 0; i < AudioEngine::bankSize && i < bankArr->size(); ++i)
                patternFromVar ((*bankArr)[i], engine.bank<VoiceId::Snare>()[(size_t) i], (int) VoiceId::Snare);
            engine.setCurrentSnarePatternIndex ((int) snareVar.getProperty ("currentPatternIndex", 0));
        }
    }

    auto hihatVar = rootVar.getProperty ("hihat", juce::var());
    if (hihatVar.isObject())
    {
        auto p = hihatVar.getProperty ("params", juce::var());
        engine.hihat.cutoffHz.store  ((float) (double) p.getProperty ("cutoff",    (double) engine.hihat.cutoffHz.load()));
        engine.hihat.resonance.store ((float) (double) p.getProperty ("resonance", (double) engine.hihat.resonance.load()));
        engine.hihat.decayMs.store   ((float) (double) p.getProperty ("decay",     (double) engine.hihat.decayMs.load()));
        engine.hihat.drive.store     ((float) (double) p.getProperty ("drive",     (double) engine.hihat.drive.load()));
        engine.mix[(size_t) RawDub::VoiceId::HiHat].level.store    ((float) (double) p.getProperty ("volume",    (double) engine.mix[(size_t) RawDub::VoiceId::HiHat].level.load()));
        engine.mix[(size_t) RawDub::VoiceId::HiHat].mute.store    ((bool) p.getProperty ("muted", engine.mix[(size_t) RawDub::VoiceId::HiHat].mute.load()));
        engine.mix[(size_t) RawDub::VoiceId::HiHat].sends[0].store ((float) (double) p.getProperty ("delaySend", (double) engine.mix[(size_t) RawDub::VoiceId::HiHat].sends[0].load()));
        loadLayers (p, hihatVar, engine.hihat.layers, engine.samples, file, true);

        auto* bankArr = hihatVar.getProperty ("patternBank", juce::var()).getArray();
        if (bankArr != nullptr)
        {
            for (int i = 0; i < AudioEngine::bankSize && i < bankArr->size(); ++i)
                patternFromVar ((*bankArr)[i], engine.bank<VoiceId::HiHat>()[(size_t) i], (int) VoiceId::HiHat);
            engine.setCurrentHiHatPatternIndex ((int) hihatVar.getProperty ("currentPatternIndex", 0));
        }
    }

    // Perc (Phase 6) - absent = saved before it existed: an empty, default
    // Perc, never whatever the previously open project had
    auto percVar = rootVar.getProperty ("perc", juce::var());
    engine.perc.resetToDefaults();
    engine.mix[(size_t) VoiceId::Perc].setShippedDefaults (VoiceId::Perc); // fader, mute, send: part of the synth's reset before S4
    for (auto& pattern : engine.bank<VoiceId::Perc>())
    {
        pattern.clearAll();
        pattern.setActiveLength (numSteps);
    }
    engine.setCurrentPercPatternIndex (0);
    if (percVar.isObject())
    {
        auto p = percVar.getProperty ("params", juce::var());
        for (const auto& [key, id] : percParamKeys)
        {
            auto* param = engine.perc.getParam (id);
            param->store ((float) (double) p.getProperty (key, (double) param->load()));
        }
        engine.perc.modeSet.store (juce::jlimit (0, numModeSets - 1, (int) p.getProperty ("modeSet", engine.perc.modeSet.load())));
        engine.mix[(size_t) RawDub::VoiceId::Perc].sends[0].store ((float) (double) p.getProperty ("delaySend", (double) engine.mix[(size_t) RawDub::VoiceId::Perc].sends[0].load()));
        engine.mix[(size_t) RawDub::VoiceId::Perc].level.store ((float) (double) p.getProperty ("volume", (double) engine.mix[(size_t) RawDub::VoiceId::Perc].level.load()));
        engine.mix[(size_t) RawDub::VoiceId::Perc].mute.store ((bool) p.getProperty ("muted", false));
        loadLayers (p, percVar, engine.perc.layers, engine.samples, file, true);

        if (auto* bankArr = percVar.getProperty ("patternBank", juce::var()).getArray())
        {
            for (int i = 0; i < AudioEngine::bankSize && i < bankArr->size(); ++i)
                patternFromVar ((*bankArr)[i], engine.bank<VoiceId::Perc>()[(size_t) i], (int) VoiceId::Perc);
            engine.setCurrentPercPatternIndex ((int) percVar.getProperty ("currentPatternIndex", 0));
        }
    }

    // Lead (Phase 7) - absent = saved before it existed: an empty, default Lead
    auto leadVar = rootVar.getProperty ("lead", juce::var());
    engine.lead.resetToDefaults();
    engine.mix[(size_t) VoiceId::Lead].setShippedDefaults (VoiceId::Lead); // fader, mute, send: part of the synth's reset before S4
    for (auto& pattern : engine.bank<VoiceId::Lead>())
    {
        pattern.clearAll();
        pattern.setActiveLength (numSteps);
    }
    engine.setCurrentLeadPatternIndex (0);
    if (leadVar.isObject())
    {
        auto p = leadVar.getProperty ("params", juce::var());
        for (const auto& [key, id] : leadParamKeys)
        {
            auto* param = engine.lead.getParam (id);
            param->store ((float) (double) p.getProperty (key, (double) param->load()));
        }
        engine.lead.engine.store (juce::jlimit (0, (int) LeadEngine::Count - 1, (int) p.getProperty ("engine", 0)));
        engine.lead.legato.store ((bool) p.getProperty ("legato", true));
        engine.mix[(size_t) RawDub::VoiceId::Lead].sends[0].store ((float) (double) p.getProperty ("delaySend", (double) engine.mix[(size_t) RawDub::VoiceId::Lead].sends[0].load()));
        engine.mix[(size_t) RawDub::VoiceId::Lead].level.store ((float) (double) p.getProperty ("volume", (double) engine.mix[(size_t) RawDub::VoiceId::Lead].level.load()));
        engine.mix[(size_t) RawDub::VoiceId::Lead].mute.store ((bool) p.getProperty ("muted", false));
        if (auto sampleFile = sampleRefFile (leadVar, file); sampleFile != juce::File())
            engine.lead.sample.load (engine.samples, sampleFile);

        if (auto* bankArr = leadVar.getProperty ("patternBank", juce::var()).getArray())
        {
            for (int i = 0; i < AudioEngine::bankSize && i < bankArr->size(); ++i)
                patternFromVar ((*bankArr)[i], engine.bank<VoiceId::Lead>()[(size_t) i], (int) VoiceId::Lead);
            engine.setCurrentLeadPatternIndex ((int) leadVar.getProperty ("currentPatternIndex", 0));
        }
    }

    auto* globalPatternsArr = rootVar.getProperty ("globalPatterns", juce::var()).getArray();
    if (globalPatternsArr != nullptr)
    {
        for (int i = 0; i < AudioEngine::globalPatternBankSize && i < globalPatternsArr->size(); ++i)
        {
            auto slotVar = (*globalPatternsArr)[i];
            auto& gp = engine.globalPatterns[(size_t) i];
            gp.used = (bool) slotVar.getProperty ("used", false);
            for (int v = 0; v < numVoices; ++v)
                gp.patternIndex[(size_t) v] = (int) slotVar.getProperty (legacyVoiceKey (v), 0);
            // absent entirely = legacy save from before overrides existed
            // (or before they covered this instrument) - empty map is
            // already correct (no overrides configured)
            for (int v = 0; v < numVoices; ++v)
                overrideMapFromVar (slotVar.getProperty (legacyVoiceKey (v) + "Overrides", juce::var()), gp.overrides[(size_t) v], v);
            overrideMapFromVar (slotVar.getProperty ("delayOverrides", juce::var()), gp.delayOverrides, noVoice);
        }
    }
    // absent entirely = legacy save from before Global Patterns existed - leave all slots unused, nothing to migrate

    // Song Mode - absent entirely = legacy save from before it existed,
    // an empty song (already the default) is the correct migration.
    auto* songArr = rootVar.getProperty ("song", juce::var()).getArray();
    if (songArr != nullptr)
    {
        int count = juce::jmin (songArr->size(), AudioEngine::maxSongSections);
        for (int i = 0; i < count; ++i)
        {
            auto sectionVar = (*songArr)[i];
            auto& section = engine.songSectionAt (i);
            section.globalPatternSlot.store ((int) sectionVar.getProperty ("globalPattern", 0));
            section.repeatCount.store (juce::jmax (1, (int) sectionVar.getProperty ("repeat", 1)));
            section.label = sectionVar.getProperty ("label", juce::String()).toString();
        }
        engine.setSongLength (count);
    }

    if (legacyKick)
        migrateLegacyKick (engine);

    // the loaded project becomes what the audio thread plays at its next step
    engine.publishAllPatterns();
    return true;
}
}
