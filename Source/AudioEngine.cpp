#include "AudioEngine.h"
#include "ParamID.h"
#include "ParamInfo.h"
#include <algorithm>
#include <cmath>

namespace RawDub
{
namespace
{
// Resolution order for any continuous parameter, on any instrument,
// regardless of which one: section override (if active) wins outright -
// as either its own shaped curve or a flat value, see AudioEngine::
// ParamOverride - else pattern curve (if present, sampled at this step's
// phrase position and denormalized into the param's real range); else -1
// ("use my own knob" sentinel, same convention every synth's trigger()
// uses). An active override fully takes over for this section, curve or
// not - that's what lets a section hold its own curve variant while the
// pattern's own curve stays untouched for every other section/pattern
// that still reads it directly. See project_raw_dub_song_architecture
// memory, "any continuous parameter can become curve-capable" - this one
// function is what makes that true for every param on every instrument
// without special-casing per parameter or per instrument; only the id/
// range/override/pattern differ per call. ov may be null for params with
// no override mechanism wired at all (falls straight through to the
// pattern-curve/base check) - none currently, every in-scope param has
// one, but the null path is kept since it costs nothing and matches
// findOverride's own nullable return.
float resolveParam (const StepPattern& pattern, int paramId, float stepFraction,
                     float rangeMin, float rangeMax, const AudioEngine::ParamOverride* ov)
{
    if (ov != nullptr && ov->active.load())
    {
        if (ov->hasCurve.load())
            return rangeMin + ov->curve.sample (stepFraction) * (rangeMax - rangeMin);
        return ov->value.load();
    }
    if (const auto* curve = pattern.findCurve (paramId))
        return rangeMin + curve->sample (stepFraction) * (rangeMax - rangeMin);
    return unsetParam;
}

// One convenience overload per instrument, so call sites read `resolve
// (pattern, BassParamID::Drive, ...)` instead of casting to int at every
// call - paramId still just becomes a bare int the moment it reaches
// resolveParam/the override map, per-instrument enums exist only for
// call-site readability, not type safety across instruments (see
// ParamID.h).
float resolve (const StepPattern& p, BassParamID id, float f, const AudioEngine::ParamOverride* ov)   { return resolveParam (p, (int) id, f, info (id).min, info (id).max, ov); }
float resolve (const StepPattern& p, KickParamID id, float f, const AudioEngine::ParamOverride* ov)   { return resolveParam (p, (int) id, f, info (id).min, info (id).max, ov); }
float resolve (const StepPattern& p, SkankParamID id, float f, const AudioEngine::ParamOverride* ov)  { return resolveParam (p, (int) id, f, info (id).min, info (id).max, ov); }
float resolve (const StepPattern& p, SnareParamID id, float f, const AudioEngine::ParamOverride* ov)  { return resolveParam (p, (int) id, f, info (id).min, info (id).max, ov); }
float resolve (const StepPattern& p, HiHatParamID id, float f, const AudioEngine::ParamOverride* ov)  { return resolveParam (p, (int) id, f, info (id).min, info (id).max, ov); }
float resolve (const StepPattern& p, PercParamID id, float f, const AudioEngine::ParamOverride* ov)   { return resolveParam (p, (int) id, f, info (id).min, info (id).max, ov); }
float resolve (const StepPattern& p, ShakerParamID id, float f, const AudioEngine::ParamOverride* ov)  { return resolveParam (p, (int) id, f, info (id).min, info (id).max, ov); }
float resolve (const StepPattern& p, HatParamID id, float f, const AudioEngine::ParamOverride* ov)  { return resolveParam (p, (int) id, f, info (id).min, info (id).max, ov); }
float resolve (const StepPattern& p, CymbalParamID id, float f, const AudioEngine::ParamOverride* ov)  { return resolveParam (p, (int) id, f, info (id).min, info (id).max, ov); }
float resolve (const StepPattern& p, BlockParamID id, float f, const AudioEngine::ParamOverride* ov)   { return resolveParam (p, (int) id, f, info (id).min, info (id).max, ov); }
float resolve (const StepPattern& p, ClapParamID id, float f, const AudioEngine::ParamOverride* ov)   { return resolveParam (p, (int) id, f, info (id).min, info (id).max, ov); }
float resolve (const StepPattern& p, LeadParamID id, float f, const AudioEngine::ParamOverride* ov)   { return resolveParam (p, (int) id, f, info (id).min, info (id).max, ov); }

// The sample layer and Machine stage are voice scope: the same ids and ranges
// whichever engine the drum slot runs.
template <typename Overrides>
void resolveLayerOverrides (Overrides& o, const StepPattern& pattern, const AudioEngine::GlobalPattern& gp, VoiceId slot, float f)
{
    auto layer = [&] (VoiceParamID id)
    {
        return resolveParam (pattern, voiceParamId (id), f, info (id).min, info (id).max,
                             AudioEngine::findOverride (gp.overrides[(size_t) slot], voiceParamId (id)));
    };
    o.sampleLevel = layer (VoiceParamID::SampleLevel);
    o.sampleTune  = layer (VoiceParamID::SampleTune);
    o.synthLevel  = layer (VoiceParamID::SynthLevel);
    o.bits        = layer (VoiceParamID::Bits);
    o.crushHz     = layer (VoiceParamID::Crush);
}

// Builds the full set of resolved overrides for one trigger, per
// instrument. Ranges here must match the sliders' ranges in
// MainComponent.cpp exactly - it's what a curve's normalized 0-1 points
// actually mean for this parameter. stepFraction is the position within
// the pattern (0-1); manual/preview triggers that have no real step
// position pass 0.0 (start of the curve).
BassVoicingOverrides resolveBassVoicingOverrides (const StepPattern& pattern, const AudioEngine::GlobalPattern& gp, float stepFraction)
{
    using AE = AudioEngine;
    BassVoicingOverrides overrides;
    for (int i = 0; i < (int) BassParamID::Count; ++i)
    {
        const auto id = (BassParamID) i;
        overrides[id] = resolve (pattern, id, stepFraction, AE::findOverride (gp.overrides[(size_t) VoiceId::Bass], i));
    }
    return overrides;
}

KickVoicingOverrides resolveKickVoicingOverrides (const StepPattern& pattern, const AudioEngine::GlobalPattern& gp, float stepFraction, VoiceId slot = VoiceId::Kick)
{
    using AE = AudioEngine;
    KickVoicingOverrides overrides;
    auto kick = [&] (KickParamID id) { return resolve (pattern, id, stepFraction, AE::findOverride (gp.overrides[(size_t) slot], (int) id)); };
    // Tune/Decay ranges changed with the layered kick (was 30-150 / 50-800)
    // - ProjectIO's legacy-kick migration rescales old curves to these.
    overrides.tuneHz         = kick (KickParamID::Tune);
    overrides.punchMs        = kick (KickParamID::Punch);
    overrides.decayMs        = kick (KickParamID::Decay);
    overrides.drive          = kick (KickParamID::Drive);
    overrides.cutoffHz       = kick (KickParamID::Cutoff);
    overrides.resonance      = kick (KickParamID::Resonance);
    overrides.sweepSemitones = kick (KickParamID::Sweep);
    overrides.attackMs       = kick (KickParamID::Attack);
    overrides.holdMs         = kick (KickParamID::Hold);
    overrides.knockLevel     = kick (KickParamID::KnockLevel);
    overrides.knockHz        = kick (KickParamID::KnockTune);
    overrides.knockDecayMs   = kick (KickParamID::KnockDecay);
    overrides.clickLevel     = kick (KickParamID::Click);
    overrides.asym           = kick (KickParamID::Asym);
    overrides.sweepPitchHz   = kick (KickParamID::SweepPitch);
    overrides.sweepNoise     = kick (KickParamID::SweepNoise);
    overrides.sweepNoiseDecayMs = kick (KickParamID::SweepNoiseDecay);
    overrides.sweepTail      = kick (KickParamID::SweepTail);
    overrides.sweepOvertone  = kick (KickParamID::SweepOvertone);
    overrides.sweepOvertoneLevel = kick (KickParamID::SweepOvertoneLevel);
    overrides.sweepBodyShape = kick (KickParamID::SweepBodyShape);
    overrides.sweepOvertoneDecay = kick (KickParamID::SweepOvertoneDecay);
    overrides.sweepHarmonics = kick (KickParamID::SweepHarmonics);
    overrides.sweepSub = kick (KickParamID::SweepSub);
    resolveLayerOverrides (overrides, pattern, gp, slot, stepFraction);
    return overrides;
}

SkankVoicingOverrides resolveSkankVoicingOverrides (const StepPattern& pattern, const AudioEngine::GlobalPattern& gp, float stepFraction)
{
    using AE = AudioEngine;
    SkankVoicingOverrides overrides;
    overrides.tuneHz  = resolve (pattern, SkankParamID::Tune,  stepFraction, AE::findOverride (gp.overrides[(size_t) VoiceId::Skank], (int) SkankParamID::Tune));
    overrides.decayMs = resolve (pattern, SkankParamID::Decay, stepFraction, AE::findOverride (gp.overrides[(size_t) VoiceId::Skank], (int) SkankParamID::Decay));
    overrides.drive   = resolve (pattern, SkankParamID::Drive, stepFraction,   AE::findOverride (gp.overrides[(size_t) VoiceId::Skank], (int) SkankParamID::Drive));
    overrides.cutoffHz  = resolve (pattern, SkankParamID::Cutoff,    stepFraction, AE::findOverride (gp.overrides[(size_t) VoiceId::Skank], (int) SkankParamID::Cutoff));
    overrides.resonance = resolve (pattern, SkankParamID::Resonance, stepFraction,    AE::findOverride (gp.overrides[(size_t) VoiceId::Skank], (int) SkankParamID::Resonance));
    overrides.color     = resolve (pattern, SkankParamID::Color,     stepFraction,     AE::findOverride (gp.overrides[(size_t) VoiceId::Skank], (int) SkankParamID::Color));
    return overrides;
}

SnareVoicingOverrides resolveSnareVoicingOverrides (const StepPattern& pattern, const AudioEngine::GlobalPattern& gp, float stepFraction, VoiceId slot = VoiceId::Snare)
{
    using AE = AudioEngine;
    SnareVoicingOverrides overrides;
    overrides.tuneHz    = resolve (pattern, SnareParamID::Tune,      stepFraction,  AE::findOverride (gp.overrides[(size_t) slot], (int) SnareParamID::Tune));
    overrides.noiseMix  = resolve (pattern, SnareParamID::NoiseMix,  stepFraction,    AE::findOverride (gp.overrides[(size_t) slot], (int) SnareParamID::NoiseMix));
    overrides.cutoffHz  = resolve (pattern, SnareParamID::Cutoff,    stepFraction, AE::findOverride (gp.overrides[(size_t) slot], (int) SnareParamID::Cutoff));
    overrides.resonance = resolve (pattern, SnareParamID::Resonance, stepFraction,   AE::findOverride (gp.overrides[(size_t) slot], (int) SnareParamID::Resonance));
    overrides.decayMs   = resolve (pattern, SnareParamID::Decay,     stepFraction,  AE::findOverride (gp.overrides[(size_t) slot], (int) SnareParamID::Decay));
    overrides.drive     = resolve (pattern, SnareParamID::Drive,     stepFraction,    AE::findOverride (gp.overrides[(size_t) slot], (int) SnareParamID::Drive));
    overrides.ringMs    = resolve (pattern, SnareParamID::Ring,      stepFraction, AE::findOverride (gp.overrides[(size_t) slot], (int) SnareParamID::Ring));
    overrides.dropSt    = resolve (pattern, SnareParamID::Drop,      stepFraction,    AE::findOverride (gp.overrides[(size_t) slot], (int) SnareParamID::Drop));
    overrides.dropMs    = resolve (pattern, SnareParamID::DropTime,  stepFraction,    AE::findOverride (gp.overrides[(size_t) slot], (int) SnareParamID::DropTime));
    overrides.crack     = resolve (pattern, SnareParamID::Crack,     stepFraction,    AE::findOverride (gp.overrides[(size_t) slot], (int) SnareParamID::Crack));
    resolveLayerOverrides (overrides, pattern, gp, slot, stepFraction);
    return overrides;
}

HiHatVoicingOverrides resolveHiHatVoicingOverrides (const StepPattern& pattern, const AudioEngine::GlobalPattern& gp, float stepFraction, VoiceId slot = VoiceId::HiHat)
{
    using AE = AudioEngine;
    HiHatVoicingOverrides overrides;
    overrides.cutoffHz  = resolve (pattern, HiHatParamID::Cutoff,    stepFraction, AE::findOverride (gp.overrides[(size_t) slot], (int) HiHatParamID::Cutoff));
    overrides.resonance = resolve (pattern, HiHatParamID::Resonance, stepFraction,    AE::findOverride (gp.overrides[(size_t) slot], (int) HiHatParamID::Resonance));
    overrides.decayMs   = resolve (pattern, HiHatParamID::Decay,     stepFraction,   AE::findOverride (gp.overrides[(size_t) slot], (int) HiHatParamID::Decay));
    overrides.drive     = resolve (pattern, HiHatParamID::Drive,     stepFraction,     AE::findOverride (gp.overrides[(size_t) slot], (int) HiHatParamID::Drive));
    resolveLayerOverrides (overrides, pattern, gp, slot, stepFraction);
    return overrides;
}

ClapVoicingOverrides resolveClapVoicingOverrides (const StepPattern& pattern, const AudioEngine::GlobalPattern& gp, float stepFraction, VoiceId slot)
{
    using AE = AudioEngine;
    ClapVoicingOverrides o;
    auto clap = [&] (ClapParamID id) { return resolve (pattern, id, stepFraction, AE::findOverride (gp.overrides[(size_t) slot], (int) id)); };
    // ranges must match the Clap rows of the Perc tab (MainComponent.cpp)
    o.color     = clap (ClapParamID::Color);
    o.hands     = clap (ClapParamID::Hands);
    o.spreadMs  = clap (ClapParamID::Spread);
    o.bodyMs    = clap (ClapParamID::Body);
    o.tail      = clap (ClapParamID::Tail);
    o.tailLenMs = clap (ClapParamID::TailLen);
    o.gateMs    = clap (ClapParamID::Gate);
    o.drive     = clap (ClapParamID::Drive);
    resolveLayerOverrides (o, pattern, gp, slot, stepFraction);
    return o;
}

BlockVoicingOverrides resolveBlockVoicingOverrides (const StepPattern& pattern, const AudioEngine::GlobalPattern& gp, float stepFraction, VoiceId slot)
{
    using AE = AudioEngine;
    BlockVoicingOverrides o;
    auto block = [&] (BlockParamID id) { return resolve (pattern, id, stepFraction, AE::findOverride (gp.overrides[(size_t) slot], (int) id)); };
    // ranges must match the Block rows of the Perc tab (MainComponent.cpp)
    o.pitch = block (BlockParamID::Pitch);
    o.decay = block (BlockParamID::Decay);
    o.click = block (BlockParamID::Click);
    o.noise = block (BlockParamID::Noise);
    o.drive = block (BlockParamID::Drive);
    resolveLayerOverrides (o, pattern, gp, slot, stepFraction);
    return o;
}

ShakerVoicingOverrides resolveShakerVoicingOverrides (const StepPattern& pattern, const AudioEngine::GlobalPattern& gp, float stepFraction, VoiceId slot)
{
    using AE = AudioEngine;
    ShakerVoicingOverrides o;
    auto shaker = [&] (ShakerParamID id) { return resolve (pattern, id, stepFraction, AE::findOverride (gp.overrides[(size_t) slot], (int) id)); };
    // ranges must match the Shaker rows of the Perc tab (MainComponent.cpp)
    o.color  = shaker (ShakerParamID::Color);
    o.attack = shaker (ShakerParamID::Attack);
    o.decay  = shaker (ShakerParamID::Decay);
    o.drive  = shaker (ShakerParamID::Drive);
    resolveLayerOverrides (o, pattern, gp, slot, stepFraction);
    return o;
}

HatVoicingOverrides resolveHatVoicingOverrides (const StepPattern& pattern, const AudioEngine::GlobalPattern& gp, float stepFraction, VoiceId slot)
{
    using AE = AudioEngine;
    HatVoicingOverrides o;
    auto hat = [&] (HatParamID id) { return resolve (pattern, id, stepFraction, AE::findOverride (gp.overrides[(size_t) slot], (int) id)); };
    // ranges must match the Hat rows of the Perc tab (MainComponent.cpp)
    o.color  = hat (HatParamID::Color);
    o.attack = hat (HatParamID::Attack);
    o.decay  = hat (HatParamID::Decay);
    o.drive  = hat (HatParamID::Drive);
    resolveLayerOverrides (o, pattern, gp, slot, stepFraction);
    return o;
}

CymbalVoicingOverrides resolveCymbalVoicingOverrides (const StepPattern& pattern, const AudioEngine::GlobalPattern& gp, float stepFraction, VoiceId slot)
{
    using AE = AudioEngine;
    CymbalVoicingOverrides o;
    auto cym = [&] (CymbalParamID id) { return resolve (pattern, id, stepFraction, AE::findOverride (gp.overrides[(size_t) slot], (int) id)); };
    // ranges must match the Cymbal rows of the Perc tab (MainComponent.cpp)
    o.color  = cym (CymbalParamID::Color);
    o.attack = cym (CymbalParamID::Attack);
    o.decay  = cym (CymbalParamID::Decay);
    o.drive  = cym (CymbalParamID::Drive);
    resolveLayerOverrides (o, pattern, gp, slot, stepFraction);
    return o;
}

LeadVoicingOverrides resolveLeadVoicingOverrides (const StepPattern& pattern, const AudioEngine::GlobalPattern& gp, float stepFraction)
{
    using AE = AudioEngine;
    LeadVoicingOverrides o;
    auto lead = [&] (LeadParamID id) { return resolve (pattern, id, stepFraction, AE::findOverride (gp.overrides[(size_t) VoiceId::Lead], (int) id)); };
    // ranges must match the Lead tab's sliders (MainComponent.cpp)
    o.tuneHz       = lead (LeadParamID::Tune);
    o.color        = lead (LeadParamID::Color);
    o.colorEnv     = lead (LeadParamID::ColorEnv);
    o.ratio        = lead (LeadParamID::Ratio);
    o.cutoffHz     = lead (LeadParamID::Cutoff);
    o.resonance    = lead (LeadParamID::Resonance);
    o.filterEnv    = lead (LeadParamID::FilterEnv);
    o.attackMs     = lead (LeadParamID::Attack);
    o.lengthMs     = lead (LeadParamID::Length);
    o.releaseMs    = lead (LeadParamID::Release);
    o.glideMs      = lead (LeadParamID::Glide);
    o.vibratoCents = lead (LeadParamID::VibratoDepth);
    o.vibratoHz    = lead (LeadParamID::VibratoRate);
    o.drive        = lead (LeadParamID::Drive);
    return o;
}

PercVoicingOverrides resolvePercVoicingOverrides (const StepPattern& pattern, const AudioEngine::GlobalPattern& gp, float stepFraction, VoiceId slot = VoiceId::Perc)
{
    using AE = AudioEngine;
    PercVoicingOverrides overrides;
    auto perc = [&] (PercParamID id) { return resolve (pattern, id, stepFraction, AE::findOverride (gp.overrides[(size_t) slot], (int) id)); };
    // ranges must match the Perc tab's sliders (MainComponent.cpp)
    overrides.tuneHz      = perc (PercParamID::Tune);
    overrides.ringMs      = perc (PercParamID::Ring);
    overrides.crack       = perc (PercParamID::Crack);
    overrides.noiseMix    = perc (PercParamID::NoiseMix);
    overrides.decayMs     = perc (PercParamID::Decay);
    overrides.drive       = perc (PercParamID::Drive);
    overrides.cutoffHz    = perc (PercParamID::Cutoff);
    resolveLayerOverrides (overrides, pattern, gp, slot, stepFraction);
    return overrides;
}
}
AudioEngine::AudioEngine()
    : banks (BankSpec { bankSize, numSteps,               numSteps },               // Kick
             BankSpec { bankSize, StepPattern::maxLength, StepPattern::maxLength }, // Bass
             BankSpec { bankSize, StepPattern::maxLength, StepPattern::maxLength }, // Skank
             BankSpec { bankSize, numSteps,               numSteps },               // Snare
             BankSpec { bankSize, numSteps,               numSteps },               // HiHat
             BankSpec { bankSize, numSteps,               numSteps },               // Perc
             BankSpec { bankSize, numSteps,               StepPattern::maxLength }, // Lead
             BankSpec { bankSize, numSteps,               numSteps },
             BankSpec { bankSize, numSteps,               numSteps },
             BankSpec { bankSize, numSteps,               numSteps },
             BankSpec { bankSize, numSteps,               numSteps },
             BankSpec { bankSize, numSteps,               numSteps },
             BankSpec { bankSize, numSteps,               numSteps },
             BankSpec { bankSize, numSteps,               numSteps },
             BankSpec { bankSize, numSteps,               numSteps },
             BankSpec { bankSize, numSteps,               numSteps },
             BankSpec { bankSize, numSteps,               numSteps },
             BankSpec { bankSize, numSteps,               numSteps },
             BankSpec { bankSize, numSteps,               numSteps })
{
    for (int v = 0; v < numVoices; ++v)
        mix[(size_t) v].setShippedDefaults ((VoiceId) v);
    for (int i = 0; i < numDrumSlots; ++i)
    {
        drumSlots[(size_t) i].engine.store (drumSlots[(size_t) i].sounding = (int) originalDrumEngine (drumSlotVoice (i)));
        resetDrumMeta (drumSlotVoice (i));
    }
    loadAllPlayingFromModel();   // single-threaded here: the audio thread starts with the model's patterns
    // P4: every continuous-rate Bass row is a control-grid lane (the six timbre parameters, DRAW curves are read continuously)
    for (int i = 0; i < (int) BassParamID::Count; ++i)
        if (kBassParams[(size_t) i].rate == ParamRate::continuous)
            addContinuousParam (VoiceId::Bass, i);
}

void AudioEngine::prepare (double newSampleRate, int blockSizeHint)
{
    sampleRate = newSampleRate;
    for (auto& slot : drumSlots)
        slot.prepare (sampleRate);
    bass.prepare (sampleRate);
    skank.prepare (sampleRate);
    lead.prepare (sampleRate);
    delay.prepare (sampleRate);

    // Pre-size the scratch buffers here, on the message thread, before
    // playback starts - renderInstrumentsAndDelay's own lazy-grow path
    // still exists as a fallback (JUCE doesn't guarantee every callback
    // matches blockSizeHint), but the common case should never allocate
    // on the audio thread. Some headroom (2x) absorbs the occasional
    // larger-than-announced callback some hosts/devices issue without
    // ever falling back.
    int scratchSize = juce::jmax (blockSizeHint, 512) * 2;
    for (auto& scratch : voiceScratch)
        scratch.assign ((size_t) scratchSize, 0.0f);
    sendScratch.assign ((size_t) scratchSize, 0.0f);
    for (auto& scratch : returnScratch)
        scratch.assign ((size_t) scratchSize, 0.0f);
    dummyRight.assign ((size_t) scratchSize, 0.0f);
    ensureLaneCapacity (scratchSize);
}

void AudioEngine::play() { pendingCommand.store (TransportCmd::Play); }
// Stopping fully exits Song Mode too - a subsequent plain Play should
// never silently still be song-driven without the user asking for that
// again via requestPlaySong(), same "manual action always wins, live"
// precedent as every other transport control here.
void AudioEngine::stop() { pendingCommand.store (TransportCmd::Stop); songModeEngaged.store (false); }

void AudioEngine::resetToDefaults()
{
    stop();
    tempoBpm.store (120.0);

    forEachVoice ([this] (auto id) { bank<decltype (id)::value>().resetToDefaults(); });
    delayPattern.clearAll();
    delayPattern.setActiveLength (numSteps);

    currentGlobalPatternSlot.store (0);

    for (auto& gp : globalPatterns)
        gp.reset();

    for (auto& section : song)
    {
        section.globalPatternSlot.store (0);
        section.repeatCount.store (1);
        section.label.clear();
    }
    songLength.store (0);
    songModeEngaged.store (false);
    currentSongSectionIndex.store (0);
    songSectionRepeatsSoFar.store (0);
    songStepsSinceSectionStart = 0;

    for (int i = 0; i < numDrumSlots; ++i)
    {
        drumSlots[(size_t) i].resetAllToDefaults();
        drumSlots[(size_t) i].engine.store ((int) originalDrumEngine (drumSlotVoice (i)));
        resetDrumMeta (drumSlotVoice (i));
    }
    bass.resetToDefaults();
    skank.resetToDefaults();
    lead.resetToDefaults();
    for (int v = 0; v < numVoices; ++v)
        mix[(size_t) v].setShippedDefaults ((VoiceId) v);
    delay.resetToDefaults();
    // old audio energy must never linger into a freshly reset/loaded
    // project - see DubDelay::clearBuffer's comment
    delay.clearBuffer();
    publishAllPatterns();   // the audio thread takes the reset patterns at its next step boundary
}

void AudioEngine::setTempoBpm (double bpm)
{
    tempoBpm.store (juce::jlimit (40.0, 220.0, bpm));
}

double AudioEngine::samplesPerStep() const
{
    const double stepsPerBeat = 4.0; // 16th notes
    const double stepsPerSecond = (tempoBpm.load() / 60.0) * stepsPerBeat;
    return sampleRate / stepsPerSecond;
}

// Reuses setCurrentGlobalPatternSlot + recallGlobalPattern verbatim -
// both are already nothing but jlimit-clamped atomic stores, so this
// was already safe to call from the audio thread before Song Mode
// existed; only the CALLER (advanceStep, or renderNextBlock consuming
// a requestPlaySong) is new. If the referenced Global Pattern was never
// actually saved (recallGlobalPattern returns false), the section index
// still advances - the audible patterns just don't change, same as
// clicking an empty Global Pattern button today already is a no-op.
void AudioEngine::switchToSongSection (int index)
{
    currentSongSectionIndex.store (index);
    songSectionRepeatsSoFar.store (0);
    songStepsSinceSectionStart = 0;
    int slot = songSectionAt (index).globalPatternSlot.load();
    setCurrentGlobalPatternSlot (slot);
    recallGlobalPattern (slot);
    // the audio thread changed which patterns play: it re-syncs its copies
    // from the model itself (no message-thread publication exists for this)
    loadAllPlayingFromModel();
}

namespace
{
const ParamInfo* paramInfoOf (VoiceId v, int id, DrumEngine drumEngine)
{
    auto t = engineParamTable ((int) v, drumEngine);
    return id >= 0 && id < t.count ? &t.rows[id] : nullptr;
}
}

std::atomic<float>* AudioEngine::baseParamOf (VoiceId v, int id)
{
    switch (v)
    {
        case VoiceId::Bass:  return bass.getParam ((BassParamID) id);
        case VoiceId::Skank: return skank.getParam ((SkankParamID) id);
        case VoiceId::Lead:  return lead.getParam ((LeadParamID) id);
        default: break;
    }
    return drumEngineParam (v, (DrumEngine) drumSlot (v).engine.load(), id);
}

std::atomic<float>* AudioEngine::drumEngineParam (VoiceId v, DrumEngine e, int id)
{
    if (! isDrumVoice (v))
        return nullptr;
    auto& slot = drumSlot (v);
    switch (e)
    {
        case DrumEngine::Kick:  return slot.kick.getParam ((KickParamID) id);
        case DrumEngine::Snare: return slot.snare.getParam ((SnareParamID) id);
        case DrumEngine::HiHat: return slot.hihat.getParam ((HiHatParamID) id);
        case DrumEngine::Perc:  return slot.perc.getParam ((PercParamID) id);
        case DrumEngine::Clap:  return slot.clap.getParam ((ClapParamID) id);
        case DrumEngine::Block: return slot.block.getParam ((BlockParamID) id);
        case DrumEngine::Shaker: return slot.shaker.getParam ((ShakerParamID) id);
        case DrumEngine::Hat: return slot.hat.getParam ((HatParamID) id);
        case DrumEngine::Cymbal: return slot.cymbal.getParam ((CymbalParamID) id);
        case DrumEngine::Count: break;
    }
    return nullptr;
}

std::vector<float> AudioEngine::drumEngineDefaults (DrumEngine e)
{
    DrumVoice fresh;
    std::vector<float> out;
    const auto table = drumEngineTable (e);
    for (int id = 0; id < table.count; ++id)
    {
        std::atomic<float>* p = nullptr;
        switch (e)
        {
            case DrumEngine::Kick:  p = fresh.kick.getParam ((KickParamID) id); break;
            case DrumEngine::Snare: p = fresh.snare.getParam ((SnareParamID) id); break;
            case DrumEngine::HiHat: p = fresh.hihat.getParam ((HiHatParamID) id); break;
            case DrumEngine::Perc:  p = fresh.perc.getParam ((PercParamID) id); break;
            case DrumEngine::Clap:  p = fresh.clap.getParam ((ClapParamID) id); break;
            case DrumEngine::Block: p = fresh.block.getParam ((BlockParamID) id); break;
            case DrumEngine::Shaker: p = fresh.shaker.getParam ((ShakerParamID) id); break;
            case DrumEngine::Hat: p = fresh.hat.getParam ((HatParamID) id); break;
            case DrumEngine::Cymbal: p = fresh.cymbal.getParam ((CymbalParamID) id); break;
            case DrumEngine::Count: break;
        }
        out.push_back (p != nullptr ? p->load() : 0.0f);
    }
    return out;
}

std::atomic<float>* AudioEngine::voiceParamOf (VoiceId v, VoiceParamID id)
{
    switch (id)
    {
        case VoiceParamID::Send0: return &mix[(size_t) v].sends[0];
        case VoiceParamID::Send1: return &mix[(size_t) v].sends[1];
        default: break;
    }
    if (! isDrumVoice (v))
        return nullptr;
    auto& l = drumSlot (v).layers;
    switch (id)
    {
        case VoiceParamID::SampleLevel: return &l.sampleLevel;
        case VoiceParamID::SampleTune:  return &l.sampleTune;
        case VoiceParamID::SynthLevel:  return &l.synthLevel;
        case VoiceParamID::Bits:        return &l.bits;
        case VoiceParamID::Crush:       return &l.crushHz;
        default: break;
    }
    return nullptr;
}

void AudioEngine::ensureLaneCapacity (int numSamples)
{
    // message thread (prepare) normally; the audio thread only if a host sends a call larger than announced, like the scratch buffers
    if (numSamples <= laneCapacity)
        return;
    laneCapacity = numSamples;
    for (auto& lane : lanes)
        lane.out.assign ((size_t) laneCapacity, 0.0f);
}

bool AudioEngine::addContinuousParam (VoiceId v, int paramId)
{
    const int n = laneCount.load();
    if (n >= maxContinuousLanes || paramInfoOf (v, paramId, getDrumEngine (v)) == nullptr || baseParamOf (v, paramId) == nullptr)
        return false;
    lanes[(size_t) n] = ContinuousLane {};
    lanes[(size_t) n].voice = v;
    lanes[(size_t) n].paramId = paramId;
    lanes[(size_t) n].out.assign ((size_t) laneCapacity, 0.0f);
    laneCount.store (n + 1);
    return true;
}

// The lane targets at a grid point: the value the curve (or section override)
// gives at the musical position, the fraction of the pattern played so far.
void AudioEngine::evaluateLanes (double spStep, int offset)
{
    const auto& gp = globalPatterns[(size_t) currentGlobalPatternSlot.load()];
    const double intoStep = spStep > 0.0 ? juce::jlimit (0.0, 0.999999, (double) (transportSample + offset - stepStartSample) / spStep) : 0.0;
    const int n = laneCount.load();
    for (int i = 0; i < n; ++i)
    {
        auto& lane = lanes[(size_t) i];
        const auto& pattern = playingStepsOf (lane.voice);
        const int len = juce::jmax (1, pattern.getActiveLength());
        const float position = (float) (((double) (globalStep % len) + intoStep) / (double) len);
        const auto* range = paramInfoOf (lane.voice, lane.paramId, getDrumEngine (lane.voice));
        float value = resolveParam (pattern, lane.paramId, position, range->min, range->max,
                                    AudioEngine::findOverride (gp.overrides[(size_t) lane.voice], lane.paramId));
        if (! isSetParam (value))
        {
            value = baseParamOf (lane.voice, lane.paramId)->load();   // no curve, no override: the knob
            const float ms = lane.voice == VoiceId::Bass ? bassv2::kKnobSmoothMs : 0.0f;
            if (ms > 0.0f)   // the live Bass knobs only (a hand on a slider); curves and overrides keep their programmed edges
            {
                if (! lane.knobPrimed) lane.knobState = value;
                else lane.knobState += (1.0f - std::exp (-(float) controlGridSize / ((float) sampleRate * ms * 0.001f))) * (value - lane.knobState);
                lane.knobPrimed = true;
                value = lane.knobState;
            }
        }
        else
            lane.knobPrimed = false;
        lane.setTarget (value);
    }
}

// A drum slot plays one of four engines. The curves and section overrides of
// the slot are the active engine's (they are cleared when the engine changes).
void AudioEngine::triggerDrum (VoiceId v, float levelGain, int semitoneOffset, float fraction, const GlobalPattern& gp, float decayScale)
{
    if (! chokeBeforeHit (v))
        return;
    auto& slot = drumSlot (v);
    // a pending engine change is carried out BEFORE the new engine starts a note;
    // the engine index is read once, so the note and the render agree on it
    const int engineNow = syncDrumEngine (slot);
    const auto& pattern = playingStepsOf (v);
    auto scaled = [decayScale] (float& field, const std::atomic<float>& base)
    {
        if (decayScale != 1.0f)
            field = decayScale * (field >= 0.0f ? field : base.load());
    };
    switch ((DrumEngine) engineNow)
    {
        case DrumEngine::Kick:  { auto ov = resolveKickVoicingOverrides (pattern, gp, fraction, v);  scaled (ov.decayMs, slot.kick.decayMs);  slot.kick.trigger (semitoneOffset, levelGain, ov); break; }
        case DrumEngine::Snare: { auto ov = resolveSnareVoicingOverrides (pattern, gp, fraction, v); scaled (ov.decayMs, slot.snare.decayMs); slot.snare.trigger (levelGain, ov, semitoneOffset); break; }
        case DrumEngine::HiHat: { auto ov = resolveHiHatVoicingOverrides (pattern, gp, fraction, v); scaled (ov.decayMs, slot.hihat.decayMs); slot.hihat.trigger (levelGain, ov); break; }
        case DrumEngine::Perc:  { auto ov = resolvePercVoicingOverrides (pattern, gp, fraction, v);  scaled (ov.decayMs, slot.perc.decayMs);  slot.perc.trigger (levelGain, ov, semitoneOffset); break; }
        case DrumEngine::Clap:  { auto ov = resolveClapVoicingOverrides (pattern, gp, fraction, v); scaled (ov.tailLenMs, slot.clap.tailLenMs); slot.clap.trigger (levelGain, ov); break; }
        case DrumEngine::Block: { auto ov = resolveBlockVoicingOverrides (pattern, gp, fraction, v); scaled (ov.decay, slot.block.decay); slot.block.trigger (levelGain, ov, semitoneOffset); break; }
        case DrumEngine::Shaker: { auto ov = resolveShakerVoicingOverrides (pattern, gp, fraction, v); scaled (ov.decay, slot.shaker.decay); slot.shaker.trigger (levelGain, ov); break; }
        case DrumEngine::Hat: { auto ov = resolveHatVoicingOverrides (pattern, gp, fraction, v); scaled (ov.decay, slot.hat.decay); slot.hat.trigger (levelGain, ov); break; }
        case DrumEngine::Cymbal: { auto ov = resolveCymbalVoicingOverrides (pattern, gp, fraction, v); scaled (ov.decay, slot.cymbal.decay); slot.cymbal.trigger (levelGain, ov); break; }
        case DrumEngine::Count: break;
    }
}

// A hit chokes every other voice of its group that is sounding (the 128-sample fade of an engine change),
// unless this voice is muted (a muted voice neither sounds nor chokes). Two hits of one group in the same
// sample: the lower slot sounds and the other is not started, whichever was processed first.
bool AudioEngine::chokeBeforeHit (VoiceId v)
{
    auto& me = drumSlot (v);
    const int group = me.chokeGroup.load();
    if (group <= 0 || group > 2 || mix[(size_t) v].mute.load())
        return true;
    const int mySlot = drumSlotIndex (v);
    const bool sameSample = chokeLastTime[(size_t) group] == chokeNow && chokeLastSlot[(size_t) group] >= 0;
    if (sameSample && chokeLastSlot[(size_t) group] < mySlot)
        return false;
    for (int j = 0; j < numDrumSlots; ++j)
    {
        if (j == mySlot)
            continue;
        auto& other = drumSlots[(size_t) j];
        if (! other.used.load() || other.chokeGroup.load() != group)
            continue;
        const bool startedNow = sameSample && chokeLastSlot[(size_t) group] == j;
        other.silenceAll();
        if (! startedNow)                       // a hit that started this very sample has nothing to fade
        {
            other.fadeFrom = other.lastOut;
            other.fadeLeft = DrumVoice::fadeSamples;
        }
        else
            other.fadeLeft = 0;
    }
    chokeLastTime[(size_t) group] = chokeNow;
    chokeLastSlot[(size_t) group] = mySlot;
    return true;
}

// Carries out an engine change the message thread has requested: every engine
// is silenced and the cut is covered by a short decay of the last output sample.
// Runs before a trigger as well as before a render, so a note started in the
// same moment as the change is never the one that gets silenced.
int AudioEngine::syncDrumEngine (DrumVoice& slot)
{
    const int engineNow = slot.engine.load();
    if (engineNow == slot.sounding)
        return engineNow;
    slot.silenceAll();
    slot.fadeFrom = slot.lastOut;
    slot.fadeLeft = DrumVoice::fadeSamples;
    slot.sounding = engineNow;
    return engineNow;
}

// Renders the slot's active engine into `out`. When the engine index has
// changed since the last chunk, every engine is silenced and the cut is covered
// by a short linear decay of the last output sample, so nothing clicks and the
// new engine starts clean.
void AudioEngine::renderDrum (VoiceId v, float* out, int numSamples, double gain)
{
    auto& slot = drumSlot (v);
    const int engineNow = syncDrumEngine (slot);
    switch ((DrumEngine) engineNow)
    {
        case DrumEngine::Kick:  slot.kick.renderAdd (out, numSamples, gain); break;
        case DrumEngine::Snare: slot.snare.renderAdd (out, numSamples, gain); break;
        case DrumEngine::HiHat: slot.hihat.renderAdd (out, numSamples, gain); break;
        case DrumEngine::Perc:  slot.perc.renderAdd (out, numSamples, gain); break;
        case DrumEngine::Clap:  slot.clap.renderAdd (out, numSamples, gain); break;
        case DrumEngine::Block: slot.block.renderAdd (out, numSamples, gain); break;
        case DrumEngine::Shaker: slot.shaker.renderAdd (out, numSamples, gain); break;
        case DrumEngine::Hat: slot.hat.renderAdd (out, numSamples, gain); break;
        case DrumEngine::Cymbal: slot.cymbal.renderAdd (out, numSamples, gain); break;
        case DrumEngine::Count: break;
    }
    for (int i = 0; i < numSamples && slot.fadeLeft > 0; ++i, --slot.fadeLeft)
        out[i] += (float) (slot.fadeFrom * (double) slot.fadeLeft / (double) DrumVoice::fadeSamples);
    if (numSamples > 0)
        slot.lastOut = (double) out[numSamples - 1];
}

void AudioEngine::advanceStep()
{
    stepStartSample = transportSample;
    // D11 class 2: edits published since the last step become audible here,
    // all at once
    takePendingPatterns();

    // D4: the section's own length. 0 (the default) = the longest pattern
    // playing, so a section with no explicit length behaves as it always did.
    // Every voice loops its own length from the section start (globalStep %
    // length) and all of them restart when the section does.
    // The automatic cycle (no explicit section length) is the longest pattern among
    // Bass, Skank and Lead (always) and the DRUM slots that hold a note. An empty drum
    // pattern never sets it, whatever its length, and neither does mute: the cycle
    // depends on the patterns only. An explicit section length is used as it is.
    auto sectionCycleLength = [this]
    {
        const int explicitLength = globalPatterns[(size_t) currentGlobalPatternSlot.load()].sectionLength.load();
        if (explicitLength > 0)
            return explicitLength;
        int cycle = juce::jmax (playingSteps<VoiceId::Bass>().getActiveLength(),
                                juce::jmax (playingSteps<VoiceId::Skank>().getActiveLength(), playingSteps<VoiceId::Lead>().getActiveLength()));
        for (int slot = 0; slot < numDrumSlots; ++slot)
        {
            const auto& p = playingStepsOf (drumSlotVoice (slot));
            if (! p.isEmpty())
                cycle = juce::jmax (cycle, p.getActiveLength());
        }
        return cycle;
    };
    int cycleLength = sectionCycleLength();

    // Song Mode advancement - quantized to a full-cycle boundary, never
    // mid-pattern. It is decided BEFORE this step is played: songStepsSinceSectionStart
    // counts the steps of the section already played, so when it has reached the
    // section's length this step is step 0 of whatever comes next, and it must
    // already sound the next section's patterns (the old order switched during the
    // section's last step, which therefore played the next section's step N-1).
    // songStepsSinceSectionStart (not globalStep itself) is what is compared:
    // globalStep also reads as 0 on the very first step right after
    // switchToSongSection runs (the Play command's "-1 then +1" trick).
    if (songModeEngaged.load() && songStepsSinceSectionStart >= cycleLength)
    {
        songStepsSinceSectionStart = 0;
        int len = songLength.load();
        if (len > 0)
        {
            int idx = juce::jlimit (0, len - 1, currentSongSectionIndex.load());
            int repeatsSoFar = songSectionRepeatsSoFar.load() + 1;
            int target = juce::jmax (1, songSectionAt (idx).repeatCount.load());
            if (repeatsSoFar < target)
                songSectionRepeatsSoFar.store (repeatsSoFar);
            else
            {
                switchToSongSection ((idx + 1) % len); // loops back to the top at the end of the song
                sectionRestart = true;   // every section starts at its step 0
                cycleLength = sectionCycleLength();
            }
        }
    }

    // after a song switch the new section starts at step 0, whatever length
    // the old one had
    globalStep = sectionRestart ? 0 : (globalStep + 1) % cycleLength;
    sectionRestart = false;
    globalStepAtomic.store (globalStep);
    if (songModeEngaged.load())
        ++songStepsSinceSectionStart;

    if (stepObserver != nullptr)
        for (int v = 0; v < numVoices; ++v)
        {
            const auto& p = playingStepsOf ((VoiceId) v);
            stepObserver (stepObserverContext, (VoiceId) v, p, globalStep % p.getActiveLength());
        }

    const auto& gp = globalPatterns[(size_t) currentGlobalPatternSlot.load()];

    for (int v = 0; v < numVoices; ++v)
    {
        const auto id = (VoiceId) v;
        const auto& pattern = playingStepsOf (id);
        const int step = globalStep % pattern.getActiveLength();
        if (! pattern.isOn (step))
            continue;
        triggerStepHit (id, step, gp);
        // D3: the other hits of a roll, at exact sample offsets inside the step
        const int roll = pattern.getRoll (step);
        const double spStep = samplesPerStep();
        const long long lastInStep = stepStartSample + (long long) std::ceil (spStep) - 1;
        for (int k = 1; k < roll; ++k)
        {
            const long long due = juce::jmin (lastInStep, stepStartSample + (long long) std::llround ((double) k * spStep / (double) roll));
            rolls.push ({ due, id, step });
        }
    }
}

// One hit of a step: resolves the step's pitch, level, curves and overrides
// at the step's position and starts the voice. A roll calls this again for
// each of its later hits (nothing it reads changes inside a step).
void AudioEngine::triggerStepHit (VoiceId v, int step, const GlobalPattern& gp)
{
    if (hitObserver != nullptr)
        hitObserver (hitObserverContext, v, step, transportSample);
    const auto& pattern = playingStepsOf (v);
    const int len = pattern.getActiveLength();
    const float fraction = len > 1 ? (float) step / (float) (len - 1) : 0.0f;
    const float gain = stepLevelGain (pattern.getLevel (step));
    const int semitones = pattern.getSemitoneOffset (step);
    const float scale = pattern.getDecayScale (step);
    // 1.0 is the voice's own decay: left alone, bit for bit
    auto scaled = [scale] (float& field, const std::atomic<float>& base)
    {
        if (scale != 1.0f)
            field = scale * (field >= 0.0f ? field : base.load());
    };
    switch (v)
    {
        default:   // the drum slots
            triggerDrum (v, gain, semitones, fraction, gp, scale);
            break;
        case VoiceId::Lead:
        {
            auto ov = resolveLeadVoicingOverrides (pattern, gp, fraction);
            scaled (ov.lengthMs, lead.lengthMs);
            lead.trigger (semitones, gain, ov);
            break;
        }
        case VoiceId::Bass:
        {
            auto ov = resolveBassVoicingOverrides (pattern, gp, fraction);
            if (scale != 1.0f)
            {
                float& len = ov[BassParamID::Length];
                len = scale * (len > unsetParam * 0.5f ? len : bass.getParam (BassParamID::Length)->load());
            }
            bass.trigger (semitones, gain, ov, pattern.getLevel (step) == StepLevel::Accent);
            break;
        }
        case VoiceId::Skank:
        {
            auto ov = resolveSkankVoicingOverrides (pattern, gp, fraction);
            scaled (ov.decayMs, skank.decayMs);
            // per-step chord quality - always explicit for sequenced notes,
            // never falls back to the global knob (see SkankPatternSlot::chordIsMinor)
            const int minorOverride = playingSkank().getChordIsMinor (step) ? 1 : 0;
            const float sawMix = resolve (pattern, SkankParamID::SawMix, fraction,
                                          AudioEngine::findOverride (gp.overrides[(size_t) VoiceId::Skank], (int) SkankParamID::SawMix));
            skank.triggerChord (semitones, gain, sawMix, ov, minorOverride);
            break;
        }
    }
}

// Delay Send - resolved fresh every render block regardless of play
// state (not just on-steps, not snapshotted per-note - a continuous
// mix-routing scalar, same granularity Volume already has), so it's
// always current even before Play has ever been pressed (manual Trigger
// preview must respect a just-moved Delay Send slider immediately, not
// only after the first sequencer step) - see ParamID.h's comment on why
// this is still curve/override-capable despite that.
void AudioEngine::resolveDelaySends()
{
    const auto& gp = globalPatterns[(size_t) currentGlobalPatternSlot.load()];
    int step = globalStepAtomic.load();

    auto resolveSend = [step] (const StepPattern& pattern, const ParamInfo& pi, int paramId, int len, const ParamOverride* ov, float baseValue) -> float
    {
        float fraction = len > 1 ? (float) (step % len) / (float) (len - 1) : 0.0f;
        float send = resolveParam (pattern, paramId, fraction, pi.min, pi.max, ov);
        return send >= 0.0f ? send : baseValue;
    };

    // Send0 of every voice (Send1 feeds the inert return 1: stored, never resolved).
    const int send0 = voiceParamId (VoiceParamID::Send0);
    const auto& send0Info = info (VoiceParamID::Send0);
    mix[(size_t) VoiceId::Kick].resolvedSends[0].store (resolveSend (playingSteps<VoiceId::Kick>(), send0Info, send0, playingSteps<VoiceId::Kick>().getActiveLength(),
                                          findOverride (gp.overrides[(size_t) VoiceId::Kick], send0), mix[(size_t) VoiceId::Kick].sends[0].load()));
    mix[(size_t) VoiceId::Bass].resolvedSends[0].store (resolveSend (playingSteps<VoiceId::Bass>(), send0Info, send0, playingSteps<VoiceId::Bass>().getActiveLength(),
                                          findOverride (gp.overrides[(size_t) VoiceId::Bass], send0), mix[(size_t) VoiceId::Bass].sends[0].load()));
    mix[(size_t) VoiceId::Skank].resolvedSends[0].store (resolveSend (playingSteps<VoiceId::Skank>(), send0Info, send0, playingSteps<VoiceId::Skank>().getActiveLength(),
                                           findOverride (gp.overrides[(size_t) VoiceId::Skank], send0), mix[(size_t) VoiceId::Skank].sends[0].load()));
    mix[(size_t) VoiceId::Snare].resolvedSends[0].store (resolveSend (playingSteps<VoiceId::Snare>(), send0Info, send0, playingSteps<VoiceId::Snare>().getActiveLength(),
                                           findOverride (gp.overrides[(size_t) VoiceId::Snare], send0), mix[(size_t) VoiceId::Snare].sends[0].load()));
    mix[(size_t) VoiceId::HiHat].resolvedSends[0].store (resolveSend (playingSteps<VoiceId::HiHat>(), send0Info, send0, playingSteps<VoiceId::HiHat>().getActiveLength(),
                                           findOverride (gp.overrides[(size_t) VoiceId::HiHat], send0), mix[(size_t) VoiceId::HiHat].sends[0].load()));
    mix[(size_t) VoiceId::Perc].resolvedSends[0].store (resolveSend (playingSteps<VoiceId::Perc>(), send0Info, send0, playingSteps<VoiceId::Perc>().getActiveLength(),
                                          findOverride (gp.overrides[(size_t) VoiceId::Perc], send0), mix[(size_t) VoiceId::Perc].sends[0].load()));
    mix[(size_t) VoiceId::Lead].resolvedSends[0].store (resolveSend (playingSteps<VoiceId::Lead>(), send0Info, send0, playingSteps<VoiceId::Lead>().getActiveLength(),
                                          findOverride (gp.overrides[(size_t) VoiceId::Lead], send0), mix[(size_t) VoiceId::Lead].sends[0].load()));
    for (int v = numLegacyVoices; v < numVoices; ++v)
        mix[(size_t) v].resolvedSends[0].store (resolveSend (playingStepsOf ((VoiceId) v), send0Info, send0, playingStepsOf ((VoiceId) v).getActiveLength(),
                                                findOverride (gp.overrides[(size_t) v], send0), mix[(size_t) v].sends[0].load()));
}

// Feedback/Tone/Drive/Wet, resolved fresh every render block against
// delayPattern's own Length, sampled by the GLOBAL step counter (Delay
// has no step position of its own - see delayPattern's comment in
// AudioEngine.h). Time is deliberately absent - see ParamID.h's
// DelayParamID comment.
void AudioEngine::resolveDelayParams (float& feedbackOut, float& toneOut, float& driveOut, float& wetOut)
{
    const auto& gp = globalPatterns[(size_t) currentGlobalPatternSlot.load()];
    int len = playingDelayLane().getActiveLength();
    int step = globalStepAtomic.load();
    float fraction = len > 1 ? (float) (step % len) / (float) (len - 1) : 0.0f;

    auto resolve1 = [&] (DelayParamID id, const ParamOverride* ov, float baseValue) -> float
    {
        float v = resolveParam (playingDelayLane(), (int) id, fraction, info (id).min, info (id).max, ov);
        return v >= 0.0f ? v : baseValue;
    };

    feedbackOut = resolve1 (DelayParamID::Feedback, findOverride (gp.delayOverrides, (int) DelayParamID::Feedback), delay.feedback.load());
    toneOut     = resolve1 (DelayParamID::Tone, findOverride (gp.delayOverrides, (int) DelayParamID::Tone),     delay.toneHz.load());
    driveOut    = resolve1 (DelayParamID::Drive, findOverride (gp.delayOverrides, (int) DelayParamID::Drive),    delay.drive.load());
    wetOut      = resolve1 (DelayParamID::Wet, findOverride (gp.delayOverrides, (int) DelayParamID::Wet),      delay.wet.load());
}

// Voices render mono into their own scratch buffers (gain = the voice's
// MixStrip level, 0 when muted) and are summed, in the fixed order kick,
// bass, skank, snare, hihat, perc, lead, onto a stereo bus. Today every
// voice is centred, so L and R receive the identical sum.
//
// FX returns: each voice feeds return r with sends[r]. Return 0 is the
// DubDelay (mono in, its output is placed on both L and R). Return 1 is
// reserved and inert: no processing, zero output. Returns are processed in
// index order; a future return-to-return send may only target a HIGHER
// index (so a send chain can never loop). Comment only: there is no
// routing code.
void AudioEngine::renderInstrumentsAndDelay (float* outL, float* outR, int numSamples)
{
    auto& kickScratch  = voiceScratch[(size_t) VoiceId::Kick];
    auto& bassScratch  = voiceScratch[(size_t) VoiceId::Bass];
    auto& skankScratch = voiceScratch[(size_t) VoiceId::Skank];
    auto& snareScratch = voiceScratch[(size_t) VoiceId::Snare];
    auto& hihatScratch = voiceScratch[(size_t) VoiceId::HiHat];
    auto& percScratch  = voiceScratch[(size_t) VoiceId::Perc];
    auto& leadScratch  = voiceScratch[(size_t) VoiceId::Lead];

    // Fallback only - prepare() already pre-sizes these with headroom on
    // the message thread (see its own comment), so this should rarely if
    // ever trigger in practice. Kept because JUCE doesn't strictly
    // guarantee every callback matches the size announced up front, and
    // silently corrupting memory on the rare callback that's bigger
    // would be worse than an occasional audio-thread allocation.
    if ((int) kickScratch.size() < numSamples)
    {
        for (auto& scratch : voiceScratch)
            scratch.assign ((size_t) numSamples, 0.0f);
        sendScratch.assign ((size_t) numSamples, 0.0f);
        for (auto& scratch : returnScratch)
            scratch.assign ((size_t) numSamples, 0.0f);
    }
    else
    {
        for (auto& scratch : voiceScratch)
            std::fill (scratch.begin(), scratch.begin() + numSamples, 0.0f);
    }

    // each instrument renders into its OWN buffer first, rather than
    // straight into the shared mix, so the send weighting below
    // never leaks into the dry mix itself
    renderDrum (VoiceId::Kick, kickScratch.data(), numSamples, mix[(size_t) VoiceId::Kick].gain());
    {
        // P4: the Bass lanes' per-sample values for this chunk (only while the transport runs the grid)
        BassLaneView view;
        if (lanesLive)
            for (int l = 0; l < laneCount.load(); ++l)
                if (lanes[(size_t) l].voice == VoiceId::Bass)
                    view.v[(size_t) lanes[(size_t) l].paramId] = lanes[(size_t) l].out.data();
        bass.renderAdd (bassScratch.data(), numSamples, mix[(size_t) VoiceId::Bass].gain(), lanesLive ? &view : nullptr);
    }
    skank.renderAdd (skankScratch.data(), numSamples, mix[(size_t) VoiceId::Skank].gain());
    renderDrum (VoiceId::Snare, snareScratch.data(), numSamples, mix[(size_t) VoiceId::Snare].gain());
    renderDrum (VoiceId::HiHat, hihatScratch.data(), numSamples, mix[(size_t) VoiceId::HiHat].gain());
    renderDrum (VoiceId::Perc, percScratch.data(), numSamples, mix[(size_t) VoiceId::Perc].gain());
    lead.renderAdd (leadScratch.data(), numSamples, mix[(size_t) VoiceId::Lead].gain());
    // drum slots 4..15, summed after the seven above in slot order. A slot that
    // rendered exact silence is skipped, so a project that does not use them
    // mixes bit for bit what it mixed before they existed.
    int liveExtras[numDrumSlots - 4];
    int liveExtraCount = 0;
    for (int v = numLegacyVoices; v < numVoices; ++v)
    {
        auto& scratch = voiceScratch[(size_t) v];
        renderDrum ((VoiceId) v, scratch.data(), numSamples, mix[(size_t) v].gain());
        bool any = false;
        for (int i = 0; i < numSamples && ! any; ++i)
            any = scratch[(size_t) i] != 0.0f;
        if (any)
            liveExtras[liveExtraCount++] = v;
    }

    // sends to return 0 (the delay) - "which instruments feed the delay,"
    // see DELAY_FEEDBACK_LOOP_ANALYSIS.txt. Curve/override-capable (see
    // ParamID.h's comment on Delay Send) - resolvedSends[0] is kept fresh
    // every STEP by resolveDelaySends(), read once per block here, not
    // per sample, matching every other instrument's snapshot convention.
    float kickSend  = mix[(size_t) VoiceId::Kick].resolvedSends[0].load();
    float bassSend  = mix[(size_t) VoiceId::Bass].resolvedSends[0].load();
    float skankSend = mix[(size_t) VoiceId::Skank].resolvedSends[0].load();
    float snareSend = mix[(size_t) VoiceId::Snare].resolvedSends[0].load();
    float hihatSend = mix[(size_t) VoiceId::HiHat].resolvedSends[0].load();
    float percSend  = mix[(size_t) VoiceId::Perc].resolvedSends[0].load();
    float leadSend  = mix[(size_t) VoiceId::Lead].resolvedSends[0].load();

    for (int i = 0; i < numSamples; ++i)
    {
        const float dry = kickScratch[(size_t) i] + bassScratch[(size_t) i] + skankScratch[(size_t) i]
                        + snareScratch[(size_t) i] + hihatScratch[(size_t) i] + percScratch[(size_t) i] + leadScratch[(size_t) i];
        float dryAll = dry;
        for (int k = 0; k < liveExtraCount; ++k)
            dryAll += voiceScratch[(size_t) liveExtras[k]][(size_t) i];
        outL[i] += dryAll;
        outR[i] += dryAll;
        sendScratch[(size_t) i] = kickScratch[(size_t) i] * kickSend
                                 + bassScratch[(size_t) i] * bassSend
                                 + skankScratch[(size_t) i] * skankSend
                                 + snareScratch[(size_t) i] * snareSend
                                 + hihatScratch[(size_t) i] * hihatSend
                                 + percScratch[(size_t) i] * percSend
                                 + leadScratch[(size_t) i] * leadSend;
        for (int k = 0; k < liveExtraCount; ++k)
            sendScratch[(size_t) i] += voiceScratch[(size_t) liveExtras[k]][(size_t) i] * mix[(size_t) liveExtras[k]].resolvedSends[0].load();
    }

    // Return 0: DubDelay. process() adds its wet signal onto the buffer it
    // is given, so give it a silent one and put the result on L and R.
    std::fill (returnScratch[0].begin(), returnScratch[0].begin() + numSamples, 0.0f);
    float delayFeedback, delayTone, delayDrive, delayWet;
    resolveDelayParams (delayFeedback, delayTone, delayDrive, delayWet);
    delay.process (returnScratch[0].data(), sendScratch.data(), numSamples, delayFeedback, delayTone, delayDrive, delayWet, resolveDelayTimeMs());
    for (int i = 0; i < numSamples; ++i)
    {
        outL[i] += returnScratch[0][(size_t) i];
        outR[i] += returnScratch[0][(size_t) i];
    }

    // Return 1: reserved, inert. Its output is exactly zero by construction
    // (never processed, never added to the bus), whatever sends[1] holds.
}

// Free = the Time knob; otherwise the division's length in 16ths at the
// current tempo (DubDelay::process clamps to its own max).
float AudioEngine::resolveDelayTimeMs() const
{
    int division = juce::jlimit (0, DubDelay::numSyncDivisions - 1, delay.syncDivision.load());
    if (division == 0)
        return delay.timeMs.load();
    double sixteenthMs = 60000.0 / tempoBpm.load() / 4.0;
    return (float) (DubDelay::syncDivisionSteps[division] * sixteenthMs);
}

// Manual Trigger buttons should sound like the sequenced note would - same
// curve/override resolution as advanceStep, sampled at fraction 0.0 (start
// of the curve) since a manual trigger has no real step position.
void AudioEngine::applyLiveEvent (const LiveEvent& e)
{
    if (e.type == LiveEventType::Mute)
    {
        mix[(size_t) e.voice].mute.store (e.value != 0.0f);
        return;
    }

    const auto& manualGp = globalPatterns[(size_t) currentGlobalPatternSlot.load()];
    if (e.type == LiveEventType::Audition)
    {
        // an audition is a short sample of the note, not the whole of it: holds and releases are capped (the instrument's own values when they are shorter)
        const auto level = (StepLevel) juce::jlimit (0, 2, (int) e.level);
        const float gain = stepLevelGain (level);
        const int semitones = (int) e.value;
        switch (e.voice)
        {
            case VoiceId::Bass:
            {
                auto ov = resolveBassVoicingOverrides (playingSteps<VoiceId::Bass>(), manualGp, 0.0f);
                for (auto [id, cap] : { std::pair { BassParamID::Length, kAuditionLengthMs }, std::pair { BassParamID::Release, kAuditionReleaseMs } })
                    ov[id] = std::min (cap, ov[id] > unsetParam * 0.5f ? ov[id] : bass.getParam (id)->load());
                bass.trigger (semitones, gain, ov, level == StepLevel::Accent);
                break;
            }
            case VoiceId::Skank:
            {
                auto ov = resolveSkankVoicingOverrides (playingSteps<VoiceId::Skank>(), manualGp, 0.0f);
                ov.decayMs = std::min (kAuditionSkankDecayMs, ov.decayMs >= 0.0f ? ov.decayMs : skank.decayMs.load());
                const float sawMix = resolve (playingSteps<VoiceId::Skank>(), SkankParamID::SawMix, 0.0f,
                                              AudioEngine::findOverride (manualGp.overrides[(size_t) VoiceId::Skank], (int) SkankParamID::SawMix));
                skank.triggerChord (semitones, gain, sawMix, ov, (int) e.extra);
                break;
            }
            case VoiceId::Lead:
            {
                auto ov = resolveLeadVoicingOverrides (playingSteps<VoiceId::Lead>(), manualGp, 0.0f);
                ov.lengthMs = std::min (kAuditionLeadLengthMs, ov.lengthMs >= 0.0f ? ov.lengthMs : lead.lengthMs.load());
                lead.trigger (semitones, gain, ov);
                break;
            }
            default:   // the drum slots: the hit as the sequencer would play it
                triggerDrum (e.voice, gain, semitones, 0.0f, manualGp);
                break;
        }
        return;
    }
    switch (e.voice)
    {
        case VoiceId::Bass:
            bass.trigger (0, stepLevelGain (StepLevel::Normal), resolveBassVoicingOverrides (playingSteps<VoiceId::Bass>(), manualGp, 0.0f));
            break;
        case VoiceId::Skank:
        {
            auto skankOverrides = resolveSkankVoicingOverrides (playingSteps<VoiceId::Skank>(), manualGp, 0.0f);
            float sawMix = resolve (playingSteps<VoiceId::Skank>(), SkankParamID::SawMix, 0.0f,
                                     AudioEngine::findOverride (manualGp.overrides[(size_t) VoiceId::Skank], (int) SkankParamID::SawMix));
            skank.triggerChord (0, stepLevelGain (StepLevel::Normal), sawMix, skankOverrides);
            break;
        }
        case VoiceId::Lead:
            lead.trigger (0, stepLevelGain (StepLevel::Normal), resolveLeadVoicingOverrides (playingSteps<VoiceId::Lead>(), manualGp, 0.0f));
            break;
        default:   // the other drum slots
            triggerDrum (e.voice, stepLevelGain (StepLevel::Normal), 0, 0.0f, manualGp);
            break;
    }
}

void AudioEngine::renderNextBlock (juce::AudioBuffer<float>& buffer, int numSamples)
{
    buffer.clear();
    ensureLaneCapacity (numSamples);

    // Transport start re-syncs the audio thread's pattern copies from the
    // model (whatever was set up before Play is what plays); while stopped
    // there are no step boundaries, so published edits are taken per block.
    if (pendingCommand.load() == TransportCmd::Play || songPlayRequested.load())
        loadAllPlayingFromModel();
    else if (! playing.load())
        takePendingPatterns();

    // always current, whether playing, stopped, or freshly launched -
    // see resolveDelaySends' own comment.
    resolveDelaySends();

    // requestPlaySong() sets this flag AND calls play() (which sets
    // pendingCommand separately) - both are consumed together here, in
    // the same block, so the section-0 switch always lands before
    // advanceStep() below picks up the resulting patterns. A genuinely
    // separate flag rather than a new TransportCmd value because it
    // answers a different question ("which section to start from," not
    // "start/stop") - collapsing them would mean Play alone could no
    // longer mean "just resume the transport, whatever's already
    // selected," which is still the default (Song Mode off) behavior.
    if (songPlayRequested.exchange (false))
    {
        songModeEngaged.store (true);
        switchToSongSection (0);
    }

    // Transport start/stop is only ever applied here, on the audio thread,
    // so globalStep / samplePositionInStep never need cross-thread locking.
    auto cmd = pendingCommand.exchange (TransportCmd::None);
    if (cmd == TransportCmd::Play)
    {
        globalStep = -1;
        rolls.clear();
        sectionRestart = false;
        samplePositionInStep = 0.0;
        transportSample = 0;
        for (auto& lane : lanes)
        {
            lane.primed = false;
            lane.knobPrimed = false;
        }
        playing.store (true);
        advanceStep();
    }
    else if (cmd == TransportCmd::Stop)
    {
        playing.store (false);
        rolls.clear();
        globalStep = 0;
        globalStepAtomic.store (0);
        samplePositionInStep = 0.0;
        transportSample = 0;
    }

    // Live events (manual triggers, mute): drain the queue into the batch,
    // oldest first, then order by sample offset (stable insertion sort: no
    // allocation). Offsets are clamped to this block.
    int liveCount = 0;
    {
        LiveEvent e;
        while (liveCount < (int) liveBatch.size() && liveEvents.pop (e))
        {
            e.sampleOffset = juce::jlimit (0, juce::jmax (0, numSamples - 1), e.sampleOffset);
            int j = liveCount++;
            while (j > 0 && liveBatch[(size_t) j - 1].sampleOffset > e.sampleOffset)
            {
                liveBatch[(size_t) j] = liveBatch[(size_t) j - 1];
                --j;
            }
            liveBatch[(size_t) j] = e;
        }
    }
    int liveNext = 0;
    // applies every event due at or before `pos`; returns samples until the
    // next pending one (or `remaining` if none falls inside it)
    auto applyDueEvents = [&] (int pos, int remaining)
    {
        while (liveNext < liveCount && liveBatch[(size_t) liveNext].sampleOffset <= pos)
            applyLiveEvent (liveBatch[(size_t) liveNext++]);
        return liveNext < liveCount ? juce::jmin (remaining, liveBatch[(size_t) liveNext].sampleOffset - pos) : remaining;
    };

    auto* outL = buffer.getWritePointer (0);
    if ((int) dummyRight.size() < numSamples)
        dummyRight.assign ((size_t) numSamples, 0.0f);
    float* outR = buffer.getNumChannels() > 1 ? buffer.getWritePointer (1) : dummyRight.data();
    if (buffer.getNumChannels() <= 1)
        std::fill (dummyRight.begin(), dummyRight.begin() + numSamples, 0.0f);

    if (playing.load())
    {
        int offset = 0;
        int remaining = numSamples;
        const double spStep = samplesPerStep();

        while (remaining > 0)
        {
            chokeNow = blockClock + offset;
            int samplesUntilNextStep = juce::jmax (1, (int) std::ceil (spStep - samplePositionInStep));
            // D3: roll hits due now start before this chunk renders; the chunk
            // ends where the next one is due
            rolls.fireDue (transportSample, [this] (VoiceId v, int step) { triggerStepHit (v, step, globalPatterns[(size_t) currentGlobalPatternSlot.load()]); });
            int chunk = juce::jmin (applyDueEvents (offset, remaining), samplesUntilNextStep);
            if (rolls.pending())
                chunk = juce::jmin ((long long) chunk, juce::jmax (1LL, rolls.nextDue() - transportSample));

            // D5: with continuous lanes, each lane is evaluated at every control grid point
            // inside the chunk (counted from the transport start) and its per-sample values
            // for the whole chunk are written. The chunk itself is NOT cut at grid points,
            // so voices that do not read a lane render exactly as they would without lanes.
            const int laneN = laneCount.load();
            lanesLive = laneN > 0;
            if (laneN > 0)
            {
                for (int pos = 0; pos < chunk;)
                {
                    const int intoPeriod = (int) ((transportSample + pos) % controlGridSize);
                    const int n = juce::jmin (chunk - pos, controlGridSize - intoPeriod);
                    if (intoPeriod == 0)
                        evaluateLanes (spStep, pos);
                    for (int i = 0; i < laneN; ++i)
                    {
                        float* dst = lanes[(size_t) i].out.data() + pos;
                        lanes[(size_t) i].fill (intoPeriod, n, dst);
                        if (laneObserver != nullptr)
                            laneObserver (laneObserverContext, i, transportSample + pos, dst, n);
                    }
                    pos += n;
                }
            }

            renderInstrumentsAndDelay (outL + offset, outR + offset, chunk);

            transportSample += chunk;
            samplePositionInStep += chunk;
            offset += chunk;
            remaining -= chunk;
            chokeNow = blockClock + offset;

            if (samplePositionInStep >= spStep - 0.0001)
            {
                samplePositionInStep -= spStep;
                if (samplePositionInStep < 0.0)
                    samplePositionInStep = 0.0;
                advanceStep();
            }
        }
    }
    else
    {
        // let a manually-triggered hit ring out even while the transport is stopped
        lanesLive = false;
        for (int pos = 0; pos < numSamples;)
        {
            chokeNow = blockClock + pos;
            int chunk = applyDueEvents (pos, numSamples - pos);
            renderInstrumentsAndDelay (outL + pos, outR + pos, chunk);
            pos += chunk;
        }
    }

    blockClock += numSamples;
    {
        const double sp = samplesPerStep();
        stepPhaseAtomic.store (playing.load() && sp > 0.0 ? (float) juce::jlimit (0.0, 1.0, samplePositionInStep / sp) : 0.0f);
    }

    // master limiter, per channel
    for (int i = 0; i < numSamples; ++i)
    {
        outL[i] = (float) std::tanh (outL[i] * 0.9);
        outR[i] = (float) std::tanh (outR[i] * 0.9);
    }

    // channels beyond the stereo pair repeat the left channel
    for (int ch = 2; ch < buffer.getNumChannels(); ++ch)
        buffer.copyFrom (ch, 0, buffer, 0, 0, numSamples);
}
}
