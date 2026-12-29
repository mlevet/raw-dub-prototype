#pragma once

namespace RawDub
{
// "No curve, no override": what a resolved parameter value is when nothing
// supplies it, so the engine's own knob is used. Unipolar parameters (every
// range starts at 0 or above) have always tested `value >= 0`; that cannot
// work for a bipolar one (SampleTune, -24..24), whose negative values are real.
// This value lies below every parameter range, so `>= 0` still reads it as
// unset, and isSetParam() is the test that is also right for a bipolar parameter.
constexpr float unsetParam = -1.0e30f;
constexpr bool isSetParam (float v) noexcept { return v > -1.0e29f; }
constexpr float pickParam (float overrideValue, float knob) noexcept { return isSetParam (overrideValue) ? overrideValue : knob; }

// Shared fixed cap on how many distinct paramIds any ONE instrument's
// enum below can hold - sizes StepPattern::curves and AudioEngine::
// OverrideSlots (both fixed std::arrays indexed directly by paramId,
// not std::maps - see the 2026-07-11 realtime-audio-safety fix: a
// map's insert/erase can rebalance its tree while the audio thread
// concurrently reads it, which is a real data race, not a
// hypothetical one). Kick has the most params since its layered
// rebuild (15) - 24 leaves headroom for Bass/Lead to grow without
// revisiting this. Raising it only grows those arrays; saved projects
// key curves/overrides by id, so they're unaffected. Every enum below ends with a Count sentinel + a static_assert
// against this cap, so exceeding it fails at compile time instead of
// silently truncating/aliasing at runtime.
constexpr int maxParamsPerInstrument = 24;

// Identifies a continuous, curve-capable parameter for pattern-level
// curve storage (StepPattern::curves) - one enum per instrument, since
// each instrument's pattern owns its own curves map, so IDs only need to
// be unique WITHIN one instrument, never globally. See
// project_raw_dub_song_architecture memory: "any continuous parameter
// can become curve-capable" - the only real fork is continuous vs.
// discrete, decided once, when a parameter is given a slider instead of
// a button/mode-switch. Each list below is simply that instrument's
// continuous parameters, not a curated "these got picked" subset - a
// future continuous parameter joins its instrument's enum the moment it
// exists, with no separate decision required.
//
// Deliberately excludes Volume on every instrument - it's read
// continuously every audio block (a live mixing control, headed to a
// future mixer page), not resolved once at trigger time like every
// other parameter here, so it doesn't fit the trigger-time-snapshot
// curve mechanism every other param uses (same reason it never gets a
// section override either).
//
// Delay Send is DIFFERENT from Volume despite also being continuously
// read: it's still resolved fresh every STEP (not just on-steps, not
// snapshotted per-note like Tune/Drive/etc) via AudioEngine::advanceStep,
// stored into a per-instrument resolved-value atom AudioEngine reads
// every block - see AudioEngine.h's resolvedKickSend etc. This works
// without touching any synth's trigger()/renderAdd() because Delay Send
// was already a block-level mix-routing scalar applied entirely inside
// AudioEngine (kickScratch[i] * kickSend), never inside the synth - only
// WHERE that scalar comes from changed (resolved, not a raw knob read),
// not its granularity.
enum class DelayParamID
{
    Feedback,
    Tone,
    Drive,
    Wet,
    // Time is deliberately absent - DubDelay::process reads it as a
    // plain, non-interpolated integer buffer offset (see its own
    // comment), so changing it already causes an audible jump even from
    // the slider; animating it via a fast-moving curve would turn that
    // into a rhythmic glitch every step. Fixing that would mean an
    // interpolated/crossfaded delay-line read, a separate DSP change,
    // not something folded in silently here - Time stays a plain knob
    // until that's actually done.
    //
    // Delay has no StepPattern of its own (it's not step-triggered) -
    // AudioEngine::delayPattern is a StepPattern used purely as a curve
    // + Length container (its step on/off/level/pitch data is never
    // touched), sampled by the GLOBAL step counter over its own
    // adjustable Length, the same fixed-scale-loop model every
    // instrument's pattern already gives curves - see AudioEngine.h.
    Count,
};
// Bass V2 (production plan, Phase B), wired in P3; the old twenty-parameter table and BassSynth are retired (tag bass-engines-final has them).
// cut-over (P3). Slider-type parameters store a NORMALISED 0..1 value; the voice applies the fixed tapers of BassV2Mapping.h, so a mapping tuned later
// never changes what a stored value means in the project file.
enum class BassParamID
{
    Tune,
    Weight,          // continuous
    Grit,            // continuous
    Focus,           // continuous
    Fold,            // continuous
    Metal,           // continuous (index)
    MetalRatio,      // per note
    Instability,     // continuous
    Settle,          // per note, bipolar, provisional
    Speed,           // per note, provisional
    Length,
    Glide,
    Drift,           // retained provisionally, default 0 (D11)
    AccentMetalFold, // D1: amount of the G3-style push on Accent steps
    AccentFocus,     // D1: amount of the G4-style push
    AccentDecay,     // D1: decay time of both, ms
    Tone,            // continuous; post low-pass (Bass V3). 0..1 normalised, log taper to Hz in BassV2Mapping.h; >= kToneOpen = Open (filter out of the path)
    Engine,          // per note: which generator plays it (0 = A, the V2 shaped sine; engines that exist: bassv2::kEngineCount). Appended after Tone: saved projects keep their numbering; a project without the key is engine A
    Decay,           // per note, dB/s: the held level falls at this rate (frame, any engine); 0 = flat hold (V2)
    Release,         // per note, ms: the release time (frame, any engine); 100 = V2
    RegisterWeight,  // engine A: Weight slider change per octave above 43.65 Hz (-1..1, 0 = none = V2): the timbre follows the note
    RegisterGrit,    // engine A: Grit slider change per octave above 43.65 Hz (-1..1, 0 = none = V2)
    Count,
};

enum class KickParamID
{
    Tune,
    Punch,
    Decay,
    Drive,
    // Cutoff/Resonance were appended AFTER DelaySend (the send has since
    // moved to VoiceParamID, see below). New params go at the end, right
    // before Count; saved projects keep the old numbering, which ProjectIO
    // translates (legacyDelaySendId).
    Cutoff,
    Resonance,
    // Layered-kick params (SOUND_PLAN.txt Phase 1) - appended, same rule.
    // Tune and Decay above changed range/meaning at the same time; see
    // ProjectIO's legacy-kick migration.
    Sweep,
    Attack,
    Hold,
    KnockLevel,
    KnockTune,
    KnockDecay,
    Click,
    Asym,
    // Sweep engine (SweepCore.h) - appended. The shared rows keep their meaning in Sweep: Sweep = Drop (semitones),
    // Punch = Drop Time, Decay = Body, Cutoff = Noise Color; Tune/Attack/Hold/Knock/Click/Asym/Resonance do nothing there.
    SweepPitch,        // where the pitch lands, Hz (Tune stops at 120 Hz: toms need more)
    SweepNoise,        // noise level relative to the body
    SweepNoiseDecay,   // noise decay, ms
    SweepTail,         // share of the pitch fall that is slow (0 = one exponential)
    SweepOvertone,     // ratio of the second partial to the body (1.2-4)
    SweepOvertoneLevel, // its level relative to the body
    SweepBodyShape,     // 1 = exponential body, up to 3 = flatter then cut
    SweepOvertoneDecay, // how long the second partial lasts, as a multiple of Body
    SweepHarmonics,     // 2nd and 3rd harmonics of the body, gliding and decaying with it (a richer waveform)
    SweepSub,           // a short very low thump (33 Hz) under the body: both HR-16 toms have one
    Count,
};

enum class SkankParamID
{
    Tune,
    Decay,
    Drive,
    SawMix,
    // Skank engines (SOUND_PLAN.txt Phase 5) - appended.
    Cutoff,
    Resonance,
    Color,
    Count,
};

enum class SnareParamID
{
    Tune,
    NoiseMix,
    Cutoff,
    Resonance,
    Decay,
    Drive,
    // Modal engine (SOUND_PLAN.txt Phase 6) - appended.
    Ring,
    Crack,
    // Sweep engine (a falling-pitch body, SweepCore.h) - appended.
    Drop,       // how far the body's pitch falls, in semitones (Tune is where it lands)
    DropTime,   // how fast it falls: time constant, ms
    Count,
};

enum class HiHatParamID
{
    Cutoff,
    Resonance,
    Decay,
    Drive,
    Count,
};

// Voice-scope parameters (D5): they belong to the voice, not to the engine it
// runs, so they survive an engine change. They have their own curve and
// override storage beside the engine-scope arrays (StepPattern::voiceCurves,
// AudioEngine::OverrideSlots::voice) and their own metadata table
// (ParamInfo.h, scope = voice). Send0 feeds FX return 0 (the DubDelay);
// Send1 feeds return 1, which is reserved and inert, so it is stored but
// has no audible effect.
enum class VoiceParamID
{
    Send0,
    Send1,
    // The drum voices' sample layer and Machine stage (DrumLayers, Sampler.h):
    // shared by all of a drum slot's engines, so they are voice scope. Unused
    // by the pitched voices.
    SampleLevel,
    SampleTune,
    SynthLevel,
    Bits,
    Crush,
    Count,
};
constexpr int numVoiceParams = (int) VoiceParamID::Count;

// Curve and override lookups address both scopes through one int id: engine
// ids are the enums' raw values (< maxParamsPerInstrument), voice ids start
// at voiceParamIdBase. The two live in separate arrays; the id only picks one.
constexpr int voiceParamIdBase = maxParamsPerInstrument;
constexpr int voiceParamId (VoiceParamID p) { return voiceParamIdBase + (int) p; }
constexpr bool isVoiceParamId (int id) { return id >= voiceParamIdBase; }

static_assert ((int) DelayParamID::Count <= maxParamsPerInstrument, "DelayParamID exceeds maxParamsPerInstrument - bump the cap in this file");
static_assert ((int) BassParamID::Count  <= maxParamsPerInstrument, "BassParamID exceeds maxParamsPerInstrument - bump the cap in this file");
static_assert ((int) KickParamID::Count  <= maxParamsPerInstrument, "KickParamID exceeds maxParamsPerInstrument - bump the cap in this file");
static_assert ((int) SkankParamID::Count <= maxParamsPerInstrument, "SkankParamID exceeds maxParamsPerInstrument - bump the cap in this file");
static_assert ((int) SnareParamID::Count <= maxParamsPerInstrument, "SnareParamID exceeds maxParamsPerInstrument - bump the cap in this file");
enum class PercParamID
{
    Tune,
    Ring,
    Crack,
    NoiseMix,
    Decay,
    Drive,
    Cutoff,
    Count,
};

enum class LeadParamID
{
    Tune,
    Color,
    ColorEnv,
    Ratio,
    Cutoff,
    Resonance,
    FilterEnv,
    Attack,
    Length,
    Release,
    Glide,
    VibratoDepth,
    VibratoRate,
    Drive,
    Count,
};

// The Clap engine (ClapCore.h): hands, a noise body and a tail that a gate can cut. Character picks the clap itself (0 Clap, 1 Gated: the spectra and the
// burst pattern of the two HR-16 claps); it is a switch (ClapSynth::character), not a knob, so it is not in this list.
enum class ClapParamID
{
    Color,      // shifts the spectrum up or down, octaves
    Hands,      // how many hands (noise bursts), 1-6
    Spread,     // time between hands, ms
    Body,       // how long each burst lasts, ms
    Tail,       // level of the tail
    TailLen,    // how long the tail takes to die, ms
    Gate,       // where the tail is cut, ms (the top of the range = no cut)
    Drive,
    Count,
};

// The Block engine (BlockCore.h): a few damped resonances, a click and a little noise. Character picks the block (0 Loblock, 1 Hiblock, 2 Jam Block,
// 3 Synth Block: the four Alesis HR-16 blocks); it is a switch (BlockSynth::character), not a knob, so it is not in this list.
enum class BlockParamID
{
    Pitch,      // semitones
    Decay,      // length of the resonances and the noise, times the fitted one
    Click,      // level of the click, times the fitted one
    Noise,      // level of the body noise, times the fitted one
    Drive,
    Count,
};

// The Shaker engine (ShakerCore.h): a bright noise that swells and dies away. Character picks the shaker (0 Shaker: the Alesis HR-16 one); it is a switch
// (ShakerSynth::character), not a knob, so it is not in this list.
enum class ShakerParamID
{
    Color,      // shifts the spectrum up or down, octaves
    Attack,     // length of the swell, times the fitted one
    Decay,      // length of the fall, times the fitted one
    Drive,
    Count,
};

// The Hat engine (HatCore.h): one of the ten Alesis HR-16 hats rebuilt from noise, rings and a knock. Character picks the hat (HatSynth::character), a switch, not a knob.
enum class HatParamID
{
    Color,      // shifts the spectrum and the rings up or down, octaves
    Attack,     // length of the onset, times the fitted one
    Decay,      // length of the fall, times the fitted one
    Drive,
    Count,
};

// The Cymbal engine (CymbalCore.h): one of the five Alesis HR-16 cymbals (two crashes, three rides) rebuilt from noise bands and rings. Character picks the cymbal (CymbalSynth::character), a switch, not a knob.
enum class CymbalParamID
{
    Color,      // shifts the spectrum and the rings up or down, octaves
    Attack,     // length of the onset, times the fitted one
    Decay,      // length of the fall, times the fitted one
    Drive,
    Count,
};

static_assert ((int) HiHatParamID::Count <= maxParamsPerInstrument, "HiHatParamID exceeds maxParamsPerInstrument - bump the cap in this file");
static_assert ((int) PercParamID::Count  <= maxParamsPerInstrument, "PercParamID exceeds maxParamsPerInstrument - bump the cap in this file");
static_assert ((int) ShakerParamID::Count <= maxParamsPerInstrument, "ShakerParamID exceeds maxParamsPerInstrument - bump the cap in this file");
static_assert ((int) HatParamID::Count <= maxParamsPerInstrument, "HatParamID exceeds maxParamsPerInstrument - bump the cap in this file");
static_assert ((int) CymbalParamID::Count <= maxParamsPerInstrument, "CymbalParamID exceeds maxParamsPerInstrument - bump the cap in this file");
static_assert ((int) BlockParamID::Count <= maxParamsPerInstrument, "BlockParamID exceeds maxParamsPerInstrument - bump the cap in this file");
static_assert ((int) ClapParamID::Count  <= maxParamsPerInstrument, "ClapParamID exceeds maxParamsPerInstrument - bump the cap in this file");
static_assert ((int) LeadParamID::Count  <= maxParamsPerInstrument, "LeadParamID exceeds maxParamsPerInstrument - bump the cap in this file");
}
