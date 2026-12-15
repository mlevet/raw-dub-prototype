#include "AudioEngine.h"
#include "ParamID.h"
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
    return -1.0f;
}

// One convenience overload per instrument, so call sites read `resolve
// (pattern, BassParamID::Drive, ...)` instead of casting to int at every
// call - paramId still just becomes a bare int the moment it reaches
// resolveParam/the override map, per-instrument enums exist only for
// call-site readability, not type safety across instruments (see
// ParamID.h).
float resolve (const StepPattern& p, BassParamID id, float f, float lo, float hi, const AudioEngine::ParamOverride* ov)  { return resolveParam (p, (int) id, f, lo, hi, ov); }
float resolve (const StepPattern& p, KickParamID id, float f, float lo, float hi, const AudioEngine::ParamOverride* ov)  { return resolveParam (p, (int) id, f, lo, hi, ov); }
float resolve (const StepPattern& p, SkankParamID id, float f, float lo, float hi, const AudioEngine::ParamOverride* ov) { return resolveParam (p, (int) id, f, lo, hi, ov); }
float resolve (const StepPattern& p, SnareParamID id, float f, float lo, float hi, const AudioEngine::ParamOverride* ov) { return resolveParam (p, (int) id, f, lo, hi, ov); }
float resolve (const StepPattern& p, HiHatParamID id, float f, float lo, float hi, const AudioEngine::ParamOverride* ov) { return resolveParam (p, (int) id, f, lo, hi, ov); }
float resolve (const StepPattern& p, PercParamID id, float f, float lo, float hi, const AudioEngine::ParamOverride* ov)  { return resolveParam (p, (int) id, f, lo, hi, ov); }
float resolve (const StepPattern& p, LeadParamID id, float f, float lo, float hi, const AudioEngine::ParamOverride* ov)  { return resolveParam (p, (int) id, f, lo, hi, ov); }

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
    overrides.tuneHz               = resolve (pattern, BassParamID::Tune,               stepFraction, 30.0f,  120.0f,  AE::findOverride (gp.bassOverrides, (int) BassParamID::Tune));
    overrides.drive                = resolve (pattern, BassParamID::Drive,              stepFraction, 0.0f,   1.0f,    AE::findOverride (gp.bassOverrides, (int) BassParamID::Drive));
    overrides.cutoffHz             = resolve (pattern, BassParamID::Cutoff,             stepFraction, 100.0f, 4000.0f, AE::findOverride (gp.bassOverrides, (int) BassParamID::Cutoff));
    overrides.resonance            = resolve (pattern, BassParamID::Resonance,          stepFraction, 0.0f,   0.95f,   AE::findOverride (gp.bassOverrides, (int) BassParamID::Resonance));
    overrides.decayMs              = resolve (pattern, BassParamID::Length,             stepFraction, 50.0f,  4000.0f, AE::findOverride (gp.bassOverrides, (int) BassParamID::Length));
    overrides.amDepth              = resolve (pattern, BassParamID::AmDepth,            stepFraction, 0.0f,   1.0f,    AE::findOverride (gp.bassOverrides, (int) BassParamID::AmDepth));
    overrides.pitchEnvAmount       = resolve (pattern, BassParamID::PitchEnvAmount,     stepFraction, 0.0f,   12.0f,   AE::findOverride (gp.bassOverrides, (int) BassParamID::PitchEnvAmount));
    overrides.pitchEnvDecayMs      = resolve (pattern, BassParamID::PitchEnvDecay,      stepFraction, 10.0f,  300.0f,  AE::findOverride (gp.bassOverrides, (int) BassParamID::PitchEnvDecay));
    overrides.filterEnvAmount      = resolve (pattern, BassParamID::FilterEnvAmount,    stepFraction, 0.0f,   3000.0f, AE::findOverride (gp.bassOverrides, (int) BassParamID::FilterEnvAmount));
    overrides.filterEnvDecayMs     = resolve (pattern, BassParamID::FilterEnvDecay,     stepFraction, 10.0f,  300.0f,  AE::findOverride (gp.bassOverrides, (int) BassParamID::FilterEnvDecay));
    overrides.driveTransientAmount = resolve (pattern, BassParamID::DriveTransientAmount, stepFraction, 0.0f, 1.0f,    AE::findOverride (gp.bassOverrides, (int) BassParamID::DriveTransientAmount));
    auto bass = [&] (BassParamID id, float lo, float hi) { return resolve (pattern, id, stepFraction, lo, hi, AE::findOverride (gp.bassOverrides, (int) id)); };
    overrides.warmth       = bass (BassParamID::Warmth,     0.0f, 1.0f);
    overrides.color        = bass (BassParamID::Color,      0.0f, 1.0f);
    overrides.colorEnv     = bass (BassParamID::ColorEnv,   0.0f, 1.0f);
    overrides.colorDecayMs = bass (BassParamID::ColorDecay, 5.0f, 1000.0f);
    overrides.sub          = bass (BassParamID::Sub,        0.0f, 1.0f);
    overrides.ratio        = bass (BassParamID::Ratio,      0.5f, 8.0f);
    overrides.feedback     = bass (BassParamID::Feedback,   0.0f, 1.0f);
    overrides.glideMs      = bass (BassParamID::Glide,      0.0f, 300.0f);
    overrides.driftCents   = bass (BassParamID::Drift,      0.0f, 50.0f);
    return overrides;
}

KickVoicingOverrides resolveKickVoicingOverrides (const StepPattern& pattern, const AudioEngine::GlobalPattern& gp, float stepFraction)
{
    using AE = AudioEngine;
    KickVoicingOverrides overrides;
    auto kick = [&] (KickParamID id, float lo, float hi) { return resolve (pattern, id, stepFraction, lo, hi, AE::findOverride (gp.kickOverrides, (int) id)); };
    // Tune/Decay ranges changed with the layered kick (was 30-150 / 50-800)
    // - ProjectIO's legacy-kick migration rescales old curves to these.
    overrides.tuneHz         = kick (KickParamID::Tune,       15.0f,  120.0f);
    overrides.punchMs        = kick (KickParamID::Punch,      5.0f,   120.0f);
    overrides.decayMs        = kick (KickParamID::Decay,      10.0f,  800.0f);
    overrides.drive          = kick (KickParamID::Drive,      0.0f,   1.0f);
    overrides.cutoffHz       = kick (KickParamID::Cutoff,     40.0f,  10000.0f);
    overrides.resonance      = kick (KickParamID::Resonance,  0.0f,   0.95f);
    overrides.sweepSemitones = kick (KickParamID::Sweep,      0.0f,   36.0f);
    overrides.attackMs       = kick (KickParamID::Attack,     0.0f,   50.0f);
    overrides.holdMs         = kick (KickParamID::Hold,       0.0f,   300.0f);
    overrides.knockLevel     = kick (KickParamID::KnockLevel, 0.0f,   1.0f);
    overrides.knockHz        = kick (KickParamID::KnockTune,  100.0f, 800.0f);
    overrides.knockDecayMs   = kick (KickParamID::KnockDecay, 5.0f,   100.0f);
    overrides.clickLevel     = kick (KickParamID::Click,      0.0f,   1.0f);
    overrides.asym           = kick (KickParamID::Asym,       0.0f,   1.0f);
    overrides.sampleLevel    = kick (KickParamID::SampleLevel, 0.0f,  1.0f);
    overrides.sampleTune     = kick (KickParamID::SampleTune, -24.0f, 24.0f);
    overrides.synthLevel     = kick (KickParamID::SynthLevel, 0.0f,   1.0f);
    overrides.bits           = kick (KickParamID::Bits,       4.0f,   16.0f);
    overrides.crushHz        = kick (KickParamID::Crush,      2000.0f, 48000.0f);
    return overrides;
}

SkankVoicingOverrides resolveSkankVoicingOverrides (const StepPattern& pattern, const AudioEngine::GlobalPattern& gp, float stepFraction)
{
    using AE = AudioEngine;
    SkankVoicingOverrides overrides;
    overrides.tuneHz  = resolve (pattern, SkankParamID::Tune,  stepFraction, 200.0f, 800.0f, AE::findOverride (gp.skankOverrides, (int) SkankParamID::Tune));
    overrides.decayMs = resolve (pattern, SkankParamID::Decay, stepFraction, 30.0f,  500.0f, AE::findOverride (gp.skankOverrides, (int) SkankParamID::Decay));
    overrides.drive   = resolve (pattern, SkankParamID::Drive, stepFraction, 0.0f,   1.0f,   AE::findOverride (gp.skankOverrides, (int) SkankParamID::Drive));
    overrides.cutoffHz  = resolve (pattern, SkankParamID::Cutoff,    stepFraction, 200.0f, 20000.0f, AE::findOverride (gp.skankOverrides, (int) SkankParamID::Cutoff));
    overrides.resonance = resolve (pattern, SkankParamID::Resonance, stepFraction, 0.0f,   0.95f,    AE::findOverride (gp.skankOverrides, (int) SkankParamID::Resonance));
    overrides.color     = resolve (pattern, SkankParamID::Color,     stepFraction, 0.0f,   1.0f,     AE::findOverride (gp.skankOverrides, (int) SkankParamID::Color));
    return overrides;
}

SnareVoicingOverrides resolveSnareVoicingOverrides (const StepPattern& pattern, const AudioEngine::GlobalPattern& gp, float stepFraction)
{
    using AE = AudioEngine;
    SnareVoicingOverrides overrides;
    overrides.tuneHz    = resolve (pattern, SnareParamID::Tune,      stepFraction, 50.0f,  500.0f,  AE::findOverride (gp.snareOverrides, (int) SnareParamID::Tune));
    overrides.noiseMix  = resolve (pattern, SnareParamID::NoiseMix,  stepFraction, 0.0f,   1.0f,    AE::findOverride (gp.snareOverrides, (int) SnareParamID::NoiseMix));
    overrides.cutoffHz  = resolve (pattern, SnareParamID::Cutoff,    stepFraction, 200.0f, 8000.0f, AE::findOverride (gp.snareOverrides, (int) SnareParamID::Cutoff));
    overrides.resonance = resolve (pattern, SnareParamID::Resonance, stepFraction, 0.0f,   0.95f,   AE::findOverride (gp.snareOverrides, (int) SnareParamID::Resonance));
    overrides.decayMs   = resolve (pattern, SnareParamID::Decay,     stepFraction, 30.0f,  500.0f,  AE::findOverride (gp.snareOverrides, (int) SnareParamID::Decay));
    overrides.drive     = resolve (pattern, SnareParamID::Drive,     stepFraction, 0.0f,   1.0f,    AE::findOverride (gp.snareOverrides, (int) SnareParamID::Drive));
    overrides.ringMs    = resolve (pattern, SnareParamID::Ring,      stepFraction, 5.0f,   1500.0f, AE::findOverride (gp.snareOverrides, (int) SnareParamID::Ring));
    overrides.crack     = resolve (pattern, SnareParamID::Crack,     stepFraction, 0.0f,   1.0f,    AE::findOverride (gp.snareOverrides, (int) SnareParamID::Crack));
    overrides.sampleLevel = resolve (pattern, SnareParamID::SampleLevel, stepFraction, 0.0f,    1.0f,     AE::findOverride (gp.snareOverrides, (int) SnareParamID::SampleLevel));
    overrides.sampleTune  = resolve (pattern, SnareParamID::SampleTune,  stepFraction, -24.0f,  24.0f,    AE::findOverride (gp.snareOverrides, (int) SnareParamID::SampleTune));
    overrides.synthLevel  = resolve (pattern, SnareParamID::SynthLevel,  stepFraction, 0.0f,    1.0f,     AE::findOverride (gp.snareOverrides, (int) SnareParamID::SynthLevel));
    overrides.bits        = resolve (pattern, SnareParamID::Bits,        stepFraction, 4.0f,    16.0f,    AE::findOverride (gp.snareOverrides, (int) SnareParamID::Bits));
    overrides.crushHz     = resolve (pattern, SnareParamID::Crush,       stepFraction, 2000.0f, 48000.0f, AE::findOverride (gp.snareOverrides, (int) SnareParamID::Crush));
    return overrides;
}

HiHatVoicingOverrides resolveHiHatVoicingOverrides (const StepPattern& pattern, const AudioEngine::GlobalPattern& gp, float stepFraction)
{
    using AE = AudioEngine;
    HiHatVoicingOverrides overrides;
    overrides.cutoffHz  = resolve (pattern, HiHatParamID::Cutoff,    stepFraction, 2000.0f, 14000.0f, AE::findOverride (gp.hihatOverrides, (int) HiHatParamID::Cutoff));
    overrides.resonance = resolve (pattern, HiHatParamID::Resonance, stepFraction, 0.0f,    0.95f,    AE::findOverride (gp.hihatOverrides, (int) HiHatParamID::Resonance));
    overrides.decayMs   = resolve (pattern, HiHatParamID::Decay,     stepFraction, 20.0f,   400.0f,   AE::findOverride (gp.hihatOverrides, (int) HiHatParamID::Decay));
    overrides.drive     = resolve (pattern, HiHatParamID::Drive,     stepFraction, 0.0f,    1.0f,     AE::findOverride (gp.hihatOverrides, (int) HiHatParamID::Drive));
    overrides.sampleLevel = resolve (pattern, HiHatParamID::SampleLevel, stepFraction, 0.0f,    1.0f,     AE::findOverride (gp.hihatOverrides, (int) HiHatParamID::SampleLevel));
    overrides.sampleTune  = resolve (pattern, HiHatParamID::SampleTune,  stepFraction, -24.0f,  24.0f,    AE::findOverride (gp.hihatOverrides, (int) HiHatParamID::SampleTune));
    overrides.synthLevel  = resolve (pattern, HiHatParamID::SynthLevel,  stepFraction, 0.0f,    1.0f,     AE::findOverride (gp.hihatOverrides, (int) HiHatParamID::SynthLevel));
    overrides.bits        = resolve (pattern, HiHatParamID::Bits,        stepFraction, 4.0f,    16.0f,    AE::findOverride (gp.hihatOverrides, (int) HiHatParamID::Bits));
    overrides.crushHz     = resolve (pattern, HiHatParamID::Crush,       stepFraction, 2000.0f, 48000.0f, AE::findOverride (gp.hihatOverrides, (int) HiHatParamID::Crush));
    return overrides;
}

LeadVoicingOverrides resolveLeadVoicingOverrides (const StepPattern& pattern, const AudioEngine::GlobalPattern& gp, float stepFraction)
{
    using AE = AudioEngine;
    LeadVoicingOverrides o;
    auto lead = [&] (LeadParamID id, float lo, float hi) { return resolve (pattern, id, stepFraction, lo, hi, AE::findOverride (gp.leadOverrides, (int) id)); };
    // ranges must match the Lead tab's sliders (MainComponent.cpp)
    o.tuneHz       = lead (LeadParamID::Tune,         100.0f, 1000.0f);
    o.color        = lead (LeadParamID::Color,        0.0f,   1.0f);
    o.colorEnv     = lead (LeadParamID::ColorEnv,     0.0f,   1.0f);
    o.ratio        = lead (LeadParamID::Ratio,        0.5f,   8.0f);
    o.cutoffHz     = lead (LeadParamID::Cutoff,       100.0f, 20000.0f);
    o.resonance    = lead (LeadParamID::Resonance,    0.0f,   0.95f);
    o.filterEnv    = lead (LeadParamID::FilterEnv,    0.0f,   8000.0f);
    o.attackMs     = lead (LeadParamID::Attack,       1.0f,   500.0f);
    o.lengthMs     = lead (LeadParamID::Length,       10.0f,  3000.0f);
    o.releaseMs    = lead (LeadParamID::Release,      5.0f,   1000.0f);
    o.glideMs      = lead (LeadParamID::Glide,        0.0f,   300.0f);
    o.vibratoCents = lead (LeadParamID::VibratoDepth, 0.0f,   100.0f);
    o.vibratoHz    = lead (LeadParamID::VibratoRate,  0.5f,   10.0f);
    o.drive        = lead (LeadParamID::Drive,        0.0f,   1.0f);
    return o;
}

PercVoicingOverrides resolvePercVoicingOverrides (const StepPattern& pattern, const AudioEngine::GlobalPattern& gp, float stepFraction)
{
    using AE = AudioEngine;
    PercVoicingOverrides overrides;
    auto perc = [&] (PercParamID id, float lo, float hi) { return resolve (pattern, id, stepFraction, lo, hi, AE::findOverride (gp.percOverrides, (int) id)); };
    // ranges must match the Perc tab's sliders (MainComponent.cpp)
    overrides.tuneHz      = perc (PercParamID::Tune,        60.0f,   4000.0f);
    overrides.ringMs      = perc (PercParamID::Ring,        3.0f,    1500.0f);
    overrides.crack       = perc (PercParamID::Crack,       0.0f,    1.0f);
    overrides.noiseMix    = perc (PercParamID::NoiseMix,    0.0f,    1.0f);
    overrides.decayMs     = perc (PercParamID::Decay,       5.0f,    500.0f);
    overrides.drive       = perc (PercParamID::Drive,       0.0f,    1.0f);
    overrides.cutoffHz    = perc (PercParamID::Cutoff,      200.0f,  20000.0f);
    overrides.sampleLevel = perc (PercParamID::SampleLevel, 0.0f,    1.0f);
    overrides.sampleTune  = perc (PercParamID::SampleTune,  -24.0f,  24.0f);
    overrides.synthLevel  = perc (PercParamID::SynthLevel,  0.0f,    1.0f);
    overrides.bits        = perc (PercParamID::Bits,        4.0f,    16.0f);
    overrides.crushHz     = perc (PercParamID::Crush,       2000.0f, 48000.0f);
    return overrides;
}
}
AudioEngine::AudioEngine()
{
    kickBank.reserve ((size_t) bankSize);
    bassBank.reserve ((size_t) bankSize);
    skankBank.reserve ((size_t) bankSize);
    snareBank.reserve ((size_t) bankSize);
    hihatBank.reserve ((size_t) bankSize);
    percBank.reserve ((size_t) bankSize);
    leadBank.reserve ((size_t) bankSize);

    for (int i = 0; i < bankSize; ++i)
    {
        kickBank.emplace_back (numSteps);
        bassBank.emplace_back (StepPattern::maxLength);
        skankBank.emplace_back (StepPattern::maxLength);
        snareBank.emplace_back (numSteps);
        hihatBank.emplace_back (numSteps);
        percBank.emplace_back (numSteps);
        leadBank.emplace_back (numSteps);
    }
}

void AudioEngine::prepare (double newSampleRate, int blockSizeHint)
{
    sampleRate = newSampleRate;
    kick.prepare (sampleRate);
    bass.prepare (sampleRate);
    skank.prepare (sampleRate);
    snare.prepare (sampleRate);
    hihat.prepare (sampleRate);
    perc.prepare (sampleRate);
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
    kickScratch.assign ((size_t) scratchSize, 0.0f);
    bassScratch.assign ((size_t) scratchSize, 0.0f);
    skankScratch.assign ((size_t) scratchSize, 0.0f);
    snareScratch.assign ((size_t) scratchSize, 0.0f);
    hihatScratch.assign ((size_t) scratchSize, 0.0f);
    percScratch.assign ((size_t) scratchSize, 0.0f);
    leadScratch.assign ((size_t) scratchSize, 0.0f);
    sendScratch.assign ((size_t) scratchSize, 0.0f);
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

    for (auto& p : kickBank)
    {
        p.clearAll();
        p.setActiveLength (numSteps);
    }
    for (auto& p : bassBank)
    {
        p.clearAll();
        p.setActiveLength (StepPattern::maxLength);
    }
    for (auto& s : skankBank)
    {
        s.steps.clearAll();
        s.steps.setActiveLength (StepPattern::maxLength);
    }
    for (auto& p : snareBank)
    {
        p.clearAll();
        p.setActiveLength (numSteps);
    }
    for (auto& p : hihatBank)
    {
        p.clearAll();
        p.setActiveLength (numSteps);
    }
    for (auto& p : percBank)
    {
        p.clearAll();
        p.setActiveLength (numSteps);
    }
    for (auto& p : leadBank)
    {
        p.clearAll();
        p.setActiveLength (numSteps);
    }
    delayPattern.clearAll();
    delayPattern.setActiveLength (numSteps);

    currentKickIndex.store (0);
    currentBassIndex.store (0);
    currentSkankIndex.store (0);
    currentSnareIndex.store (0);
    currentHiHatIndex.store (0);
    currentPercIndex.store (0);
    currentLeadIndex.store (0);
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

    kick.resetToDefaults();
    bass.resetToDefaults();
    skank.resetToDefaults();
    snare.resetToDefaults();
    hihat.resetToDefaults();
    perc.resetToDefaults();
    lead.resetToDefaults();
    delay.resetToDefaults();
    // old audio energy must never linger into a freshly reset/loaded
    // project - see DubDelay::clearBuffer's comment
    delay.clearBuffer();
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
}

void AudioEngine::advanceStep()
{
    // cycle length is whichever pattern is currently longer; all lengths
    // are always powers of two from {4,16,32,64}, so the shortest ones
    // divide the longest exactly and they stay in phase
    int cycleLength = juce::jmax (kickPattern().getActiveLength(),
                                  juce::jmax (bassPattern().getActiveLength(),
                                  juce::jmax (skankPattern().getActiveLength(),
                                  juce::jmax (snarePattern().getActiveLength(),
                                  juce::jmax (hihatPattern().getActiveLength(),
                                  juce::jmax (percPattern().getActiveLength(), leadPattern().getActiveLength()))))));
    globalStep = (globalStep + 1) % cycleLength;
    globalStepAtomic.store (globalStep);

    // Song Mode advancement - quantized to a full-cycle boundary, never
    // mid-pattern, so a section change is always either seamless (lands
    // exactly on the new section's own step 0, since we're already at
    // globalStep 0 the instant a cycle completes) or simply doesn't
    // happen yet. songStepsSinceSectionStart (not globalStep itself) is
    // what's compared against cycleLength here - see its own comment on
    // why: globalStep also reads as 0 on the very first step right
    // after switchToSongSection runs (the Play command's "-1 then +1"
    // trick), which would otherwise misfire an extra repeat/advance
    // before the section has actually played once.
    if (songModeEngaged.load())
    {
        ++songStepsSinceSectionStart;
        if (songStepsSinceSectionStart >= cycleLength)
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
                    switchToSongSection ((idx + 1) % len); // loops back to the top at the end of the song
            }
        }
    }

    const auto& gp = globalPatterns[(size_t) currentGlobalPatternSlot.load()];

    int kickLen = kickPattern().getActiveLength();
    int kickStep = globalStep % kickLen;
    if (kickPattern().isOn (kickStep))
    {
        float kickFraction = kickLen > 1 ? (float) kickStep / (float) (kickLen - 1) : 0.0f;
        auto kickOverrides = resolveKickVoicingOverrides (kickPattern(), gp, kickFraction);
        kick.trigger (kickPattern().getSemitoneOffset (kickStep), stepLevelGain (kickPattern().getLevel (kickStep)), kickOverrides);
    }

    int snareLen = snarePattern().getActiveLength();
    int snareStep = globalStep % snareLen;
    if (snarePattern().isOn (snareStep))
    {
        float snareFraction = snareLen > 1 ? (float) snareStep / (float) (snareLen - 1) : 0.0f;
        auto snareOverrides = resolveSnareVoicingOverrides (snarePattern(), gp, snareFraction);
        snare.trigger (stepLevelGain (snarePattern().getLevel (snareStep)), snareOverrides);
    }

    int hihatLen = hihatPattern().getActiveLength();
    int hihatStep = globalStep % hihatLen;
    if (hihatPattern().isOn (hihatStep))
    {
        float hihatFraction = hihatLen > 1 ? (float) hihatStep / (float) (hihatLen - 1) : 0.0f;
        auto hihatOverrides = resolveHiHatVoicingOverrides (hihatPattern(), gp, hihatFraction);
        hihat.trigger (stepLevelGain (hihatPattern().getLevel (hihatStep)), hihatOverrides);
    }

    int percLen = percPattern().getActiveLength();
    int percStep = globalStep % percLen;
    if (percPattern().isOn (percStep))
    {
        float percFraction = percLen > 1 ? (float) percStep / (float) (percLen - 1) : 0.0f;
        perc.trigger (stepLevelGain (percPattern().getLevel (percStep)), resolvePercVoicingOverrides (percPattern(), gp, percFraction));
    }

    int leadLen = leadPattern().getActiveLength();
    int leadStep = globalStep % leadLen;
    if (leadPattern().isOn (leadStep))
    {
        float leadFraction = leadLen > 1 ? (float) leadStep / (float) (leadLen - 1) : 0.0f;
        lead.trigger (leadPattern().getSemitoneOffset (leadStep), stepLevelGain (leadPattern().getLevel (leadStep)),
                      resolveLeadVoicingOverrides (leadPattern(), gp, leadFraction));
    }

    int bassLen = bassPattern().getActiveLength();
    int bassStep = globalStep % bassLen;
    if (bassPattern().isOn (bassStep))
    {
        float bassFraction = bassLen > 1 ? (float) bassStep / (float) (bassLen - 1) : 0.0f;
        auto overrides = resolveBassVoicingOverrides (bassPattern(), gp, bassFraction);
        bass.trigger (bassPattern().getSemitoneOffset (bassStep), stepLevelGain (bassPattern().getLevel (bassStep)), overrides);
    }

    int skankLen = skankPattern().getActiveLength();
    int skankStep = globalStep % skankLen;
    if (skankPattern().isOn (skankStep))
    {
        float fraction = skankLen > 1 ? (float) skankStep / (float) (skankLen - 1) : 0.0f;
        auto skankOverrides = resolveSkankVoicingOverrides (skankPattern(), gp, fraction);
        // per-step chord quality - always explicit for sequenced notes,
        // never falls back to the global knob (see SkankPatternSlot::chordIsMinor)
        int minorOverride = skankPatternSlot().getChordIsMinor (skankStep) ? 1 : 0;
        float sawMix = resolve (skankPattern(), SkankParamID::SawMix, fraction, 0.0f, 1.0f,
                                 AudioEngine::findOverride (gp.skankOverrides, (int) SkankParamID::SawMix));
        skank.triggerChord (skankPattern().getSemitoneOffset (skankStep), stepLevelGain (skankPattern().getLevel (skankStep)),
                             sawMix, skankOverrides, minorOverride);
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

    auto resolveSend = [step] (const StepPattern& pattern, int paramId, int len, const ParamOverride* ov, float baseValue) -> float
    {
        float fraction = len > 1 ? (float) (step % len) / (float) (len - 1) : 0.0f;
        float send = resolveParam (pattern, paramId, fraction, 0.0f, 1.0f, ov);
        return send >= 0.0f ? send : baseValue;
    };

    resolvedKickSend.store (resolveSend (kickPattern(), (int) KickParamID::DelaySend, kickPattern().getActiveLength(),
                                          findOverride (gp.kickOverrides, (int) KickParamID::DelaySend), kick.delaySend.load()));
    resolvedBassSend.store (resolveSend (bassPattern(), (int) BassParamID::DelaySend, bassPattern().getActiveLength(),
                                          findOverride (gp.bassOverrides, (int) BassParamID::DelaySend), bass.delaySend.load()));
    resolvedSkankSend.store (resolveSend (skankPattern(), (int) SkankParamID::DelaySend, skankPattern().getActiveLength(),
                                           findOverride (gp.skankOverrides, (int) SkankParamID::DelaySend), skank.delaySend.load()));
    resolvedSnareSend.store (resolveSend (snarePattern(), (int) SnareParamID::DelaySend, snarePattern().getActiveLength(),
                                           findOverride (gp.snareOverrides, (int) SnareParamID::DelaySend), snare.delaySend.load()));
    resolvedHihatSend.store (resolveSend (hihatPattern(), (int) HiHatParamID::DelaySend, hihatPattern().getActiveLength(),
                                           findOverride (gp.hihatOverrides, (int) HiHatParamID::DelaySend), hihat.delaySend.load()));
    resolvedPercSend.store (resolveSend (percPattern(), (int) PercParamID::DelaySend, percPattern().getActiveLength(),
                                          findOverride (gp.percOverrides, (int) PercParamID::DelaySend), perc.delaySend.load()));
    resolvedLeadSend.store (resolveSend (leadPattern(), (int) LeadParamID::DelaySend, leadPattern().getActiveLength(),
                                          findOverride (gp.leadOverrides, (int) LeadParamID::DelaySend), lead.delaySend.load()));
}

// Feedback/Tone/Drive/Wet, resolved fresh every render block against
// delayPattern's own Length, sampled by the GLOBAL step counter (Delay
// has no step position of its own - see delayPattern's comment in
// AudioEngine.h). Time is deliberately absent - see ParamID.h's
// DelayParamID comment.
void AudioEngine::resolveDelayParams (float& feedbackOut, float& toneOut, float& driveOut, float& wetOut)
{
    const auto& gp = globalPatterns[(size_t) currentGlobalPatternSlot.load()];
    int len = delayPattern.getActiveLength();
    int step = globalStepAtomic.load();
    float fraction = len > 1 ? (float) (step % len) / (float) (len - 1) : 0.0f;

    auto resolve1 = [&] (DelayParamID id, float lo, float hi, const ParamOverride* ov, float baseValue) -> float
    {
        float v = resolveParam (delayPattern, (int) id, fraction, lo, hi, ov);
        return v >= 0.0f ? v : baseValue;
    };

    feedbackOut = resolve1 (DelayParamID::Feedback, 0.0f, DubDelay::maxFeedback, findOverride (gp.delayOverrides, (int) DelayParamID::Feedback), delay.feedback.load());
    toneOut     = resolve1 (DelayParamID::Tone,     200.0f, 8000.0f,             findOverride (gp.delayOverrides, (int) DelayParamID::Tone),     delay.toneHz.load());
    driveOut    = resolve1 (DelayParamID::Drive,    0.0f,   1.0f,                findOverride (gp.delayOverrides, (int) DelayParamID::Drive),    delay.drive.load());
    wetOut      = resolve1 (DelayParamID::Wet,      0.0f,   1.0f,                findOverride (gp.delayOverrides, (int) DelayParamID::Wet),      delay.wet.load());
}

void AudioEngine::renderInstrumentsAndDelay (float* out, int numSamples)
{
    // Fallback only - prepare() already pre-sizes these with headroom on
    // the message thread (see its own comment), so this should rarely if
    // ever trigger in practice. Kept because JUCE doesn't strictly
    // guarantee every callback matches the size announced up front, and
    // silently corrupting memory on the rare callback that's bigger
    // would be worse than an occasional audio-thread allocation.
    if ((int) kickScratch.size() < numSamples)
    {
        kickScratch.assign ((size_t) numSamples, 0.0f);
        bassScratch.assign ((size_t) numSamples, 0.0f);
        skankScratch.assign ((size_t) numSamples, 0.0f);
        snareScratch.assign ((size_t) numSamples, 0.0f);
        hihatScratch.assign ((size_t) numSamples, 0.0f);
        percScratch.assign ((size_t) numSamples, 0.0f);
        leadScratch.assign ((size_t) numSamples, 0.0f);
        sendScratch.assign ((size_t) numSamples, 0.0f);
    }
    else
    {
        std::fill (kickScratch.begin(), kickScratch.begin() + numSamples, 0.0f);
        std::fill (bassScratch.begin(), bassScratch.begin() + numSamples, 0.0f);
        std::fill (skankScratch.begin(), skankScratch.begin() + numSamples, 0.0f);
        std::fill (snareScratch.begin(), snareScratch.begin() + numSamples, 0.0f);
        std::fill (hihatScratch.begin(), hihatScratch.begin() + numSamples, 0.0f);
        std::fill (percScratch.begin(), percScratch.begin() + numSamples, 0.0f);
        std::fill (leadScratch.begin(), leadScratch.begin() + numSamples, 0.0f);
    }

    // each instrument renders into its OWN buffer first, rather than
    // straight into the shared mix, so the DelaySend weighting below
    // never leaks into the dry mix itself
    kick.renderAdd (kickScratch.data(), numSamples);
    bass.renderAdd (bassScratch.data(), numSamples);
    skank.renderAdd (skankScratch.data(), numSamples);
    snare.renderAdd (snareScratch.data(), numSamples);
    hihat.renderAdd (hihatScratch.data(), numSamples);
    perc.renderAdd (percScratch.data(), numSamples);
    lead.renderAdd (leadScratch.data(), numSamples);

    // instrument-level sends - "which instruments feed the delay," see
    // DELAY_FEEDBACK_LOOP_ANALYSIS.txt and each synth's delaySend field.
    // Curve/override-capable now (see ParamID.h's comment on Delay Send)
    // - resolvedXSend is kept fresh every STEP by advanceStep(), read
    // once per block here, not per sample, matching every other
    // instrument's snapshot convention.
    float kickSend = resolvedKickSend.load();
    float bassSend = resolvedBassSend.load();
    float skankSend = resolvedSkankSend.load();
    float snareSend = resolvedSnareSend.load();
    float hihatSend = resolvedHihatSend.load();
    float percSend = resolvedPercSend.load();
    float leadSend = resolvedLeadSend.load();

    for (int i = 0; i < numSamples; ++i)
    {
        out[i] += kickScratch[(size_t) i] + bassScratch[(size_t) i] + skankScratch[(size_t) i]
                + snareScratch[(size_t) i] + hihatScratch[(size_t) i] + percScratch[(size_t) i] + leadScratch[(size_t) i];
        sendScratch[(size_t) i] = kickScratch[(size_t) i] * kickSend
                                 + bassScratch[(size_t) i] * bassSend
                                 + skankScratch[(size_t) i] * skankSend
                                 + snareScratch[(size_t) i] * snareSend
                                 + hihatScratch[(size_t) i] * hihatSend
                                 + percScratch[(size_t) i] * percSend
                                 + leadScratch[(size_t) i] * leadSend;
    }

    float delayFeedback, delayTone, delayDrive, delayWet;
    resolveDelayParams (delayFeedback, delayTone, delayDrive, delayWet);
    delay.process (out, sendScratch.data(), numSamples, delayFeedback, delayTone, delayDrive, delayWet, resolveDelayTimeMs());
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

void AudioEngine::renderNextBlock (juce::AudioBuffer<float>& buffer, int numSamples)
{
    buffer.clear();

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
        samplePositionInStep = 0.0;
        playing.store (true);
        advanceStep();
    }
    else if (cmd == TransportCmd::Stop)
    {
        playing.store (false);
        globalStep = 0;
        globalStepAtomic.store (0);
        samplePositionInStep = 0.0;
    }

    // manual Trigger buttons should sound like the sequenced note would -
    // same curve/override resolution as advanceStep, sampled at fraction
    // 0.0 (start of the curve) since a manual trigger has no real step
    // position.
    const auto& manualGp = globalPatterns[(size_t) currentGlobalPatternSlot.load()];

    if (manualKickTriggerRequested.exchange (false))
    {
        auto kickOverrides = resolveKickVoicingOverrides (kickPattern(), manualGp, 0.0f);
        kick.trigger (0, stepLevelGain (StepLevel::Normal), kickOverrides);
    }

    if (manualBassTriggerRequested.exchange (false))
    {
        auto overrides = resolveBassVoicingOverrides (bassPattern(), manualGp, 0.0f);
        bass.trigger (0, stepLevelGain (StepLevel::Normal), overrides);
    }

    if (manualSkankTriggerRequested.exchange (false))
    {
        auto skankOverrides = resolveSkankVoicingOverrides (skankPattern(), manualGp, 0.0f);
        float sawMix = resolve (skankPattern(), SkankParamID::SawMix, 0.0f, 0.0f, 1.0f,
                                 AudioEngine::findOverride (manualGp.skankOverrides, (int) SkankParamID::SawMix));
        skank.triggerChord (0, stepLevelGain (StepLevel::Normal), sawMix, skankOverrides);
    }

    if (manualSnareTriggerRequested.exchange (false))
    {
        auto snareOverrides = resolveSnareVoicingOverrides (snarePattern(), manualGp, 0.0f);
        snare.trigger (stepLevelGain (StepLevel::Normal), snareOverrides);
    }

    if (manualHiHatTriggerRequested.exchange (false))
    {
        auto hihatOverrides = resolveHiHatVoicingOverrides (hihatPattern(), manualGp, 0.0f);
        hihat.trigger (stepLevelGain (StepLevel::Normal), hihatOverrides);
    }

    if (manualPercTriggerRequested.exchange (false))
        perc.trigger (stepLevelGain (StepLevel::Normal), resolvePercVoicingOverrides (percPattern(), manualGp, 0.0f));

    if (manualLeadTriggerRequested.exchange (false))
        lead.trigger (0, stepLevelGain (StepLevel::Normal), resolveLeadVoicingOverrides (leadPattern(), manualGp, 0.0f));

    auto* out = buffer.getWritePointer (0);

    if (playing.load())
    {
        int offset = 0;
        int remaining = numSamples;
        const double spStep = samplesPerStep();

        while (remaining > 0)
        {
            int samplesUntilNextStep = juce::jmax (1, (int) std::ceil (spStep - samplePositionInStep));
            int chunk = juce::jmin (remaining, samplesUntilNextStep);

            renderInstrumentsAndDelay (out + offset, chunk);

            samplePositionInStep += chunk;
            offset += chunk;
            remaining -= chunk;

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
        renderInstrumentsAndDelay (out, numSamples);
    }

    for (int i = 0; i < numSamples; ++i)
        out[i] = (float) std::tanh (out[i] * 0.9);

    for (int ch = 1; ch < buffer.getNumChannels(); ++ch)
        buffer.copyFrom (ch, 0, buffer, 0, 0, numSamples);
}
}
