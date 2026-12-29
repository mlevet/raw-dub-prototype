#pragma once
#include <JuceHeader.h>
#include "DrumVoice.h"
#include "RollScheduler.h"
#include "KickSynth.h"
#include "BassVoice.h"
#include "SkankSynth.h"
#include "SnareSynth.h"
#include "HiHatSynth.h"
#include "PercSynth.h"
#include "LeadSynth.h"
#include "DubDelay.h"
#include "ParamID.h"
#include "PatternBank.h"
#include "PatternPublisher.h"
#include "MixStrip.h"
#include "ControlGrid.h"
#include "LiveEventQueue.h"
#include <tuple>
#include "StepPattern.h"
#include "SkankPatternSlot.h"
#include <atomic>
#include <vector>
#include <array>

namespace RawDub
{
// Instrument pattern banks - see project_raw_dub_song_architecture
// memory. Each instrument owns a bank of independently-saved patterns
// (Kick 1/2/3..., etc); AudioEngine tracks which slot is currently
// selected for live editing/playback per instrument. This is the
// foundational layer Global Patterns and Song mode will be built on
// top of later - neither exists yet. The musical material (steps,
// pitch, level, length, and any per-param curves - see StepPattern::
// curves) lives in these banks, never inside the synth objects, which
// only ever hold synthesis parameters.
class AudioEngine
{
public:
    AudioEngine();

    void prepare (double sampleRate, int blockSize);
    void renderNextBlock (juce::AudioBuffer<float>& buffer, int numSamples);

    void play();
    void stop();
    bool isPlaying() const { return playing.load(); }

    // Live performance events (D11 class 1). Called from the UI thread
    // (the queue's single producer); applied by the audio thread at the
    // event's sample offset. A refused event (queue full) is counted, never
    // dropped silently: see getLiveEventOverflowCount().
    bool requestTrigger (VoiceId v, int sampleOffset = 0) { return liveEvents.push ({ sampleOffset, v, LiveEventType::Trigger, 0.0f }); }
    // Audition: sounds one note of any voice at a semitone offset, with the step level, while a step is being placed (the same voice, preset and engine as the sequenced note;
    // it takes the voice over like any retrigger). Wait-free like the other live events.
    bool requestAudition (VoiceId v, int semitoneOffset, StepLevel level, int chordMinor = -1)
    {
        return liveEvents.push ({ 0, v, LiveEventType::Audition, (float) semitoneOffset, (std::int8_t) level, (std::int8_t) chordMinor });
    }
    bool requestBassAudition (int semitoneOffset, StepLevel level) { return requestAudition (VoiceId::Bass, semitoneOffset, level); }
    bool setMuted (VoiceId v, bool muted, int sampleOffset = 0) { return liveEvents.push ({ sampleOffset, v, LiveEventType::Mute, muted ? 1.0f : 0.0f }); }
    std::uint32_t getLiveEventOverflowCount() const { return liveEvents.getOverflowCount(); }

    void requestManualKickTrigger()  { requestTrigger (VoiceId::Kick); }
    void requestManualBassTrigger()  { requestTrigger (VoiceId::Bass); }
    void requestManualSkankTrigger() { requestTrigger (VoiceId::Skank); }
    void requestManualSnareTrigger() { requestTrigger (VoiceId::Snare); }
    void requestManualHiHatTrigger() { requestTrigger (VoiceId::HiHat); }
    void requestManualPercTrigger()  { requestTrigger (VoiceId::Perc); }
    void requestManualLeadTrigger()  { requestTrigger (VoiceId::Lead); }

    void setTempoBpm (double bpm);
    double getTempoBpm() const { return tempoBpm.load(); }
    // Delay length actually used - the Time knob, or the tempo-synced
    // division (see DubDelay::syncDivision).
    float resolveDelayTimeMs() const;

    // "New Project" - stops transport, resets tempo/patterns/synth params
    // to their shipped defaults. Mutates existing atomics in place, never
    // reconstructs the engine, so it's safe to call from the message
    // thread while the audio thread may be mid-callback.
    void resetToDefaults();

    // Kick and Bass share one clock but loop at their own (independently
    // user-selectable, 4/16/32/64) pattern length - e.g. a 4-bar bassline
    // can play against a 1-bar kick loop. Since all valid lengths are
    // powers of two within {4,16,32,64}, the shorter one always divides
    // evenly into the longer one, so they never drift out of phase.
    int getCurrentKickStep() const { return globalStepAtomic.load() % getPlayingLength (VoiceId::Kick); }
    int getCurrentBassStep() const { return globalStepAtomic.load() % getPlayingLength (VoiceId::Bass); }
    int getCurrentSkankStep() const { return globalStepAtomic.load() % getPlayingLength (VoiceId::Skank); }
    int getCurrentSnareStep() const { return globalStepAtomic.load() % getPlayingLength (VoiceId::Snare); }
    int getCurrentHiHatStep() const { return globalStepAtomic.load() % getPlayingLength (VoiceId::HiHat); }
    int getCurrentPercStep() const { return globalStepAtomic.load() % getPlayingLength (VoiceId::Perc); }
    int getCurrentLeadStep() const { return globalStepAtomic.load() % getPlayingLength (VoiceId::Lead); }
    int getCurrentStepOf (VoiceId v) const { return globalStepAtomic.load() % getPlayingLength (v); }
    // how far into the current step the transport is, 0..1 (updated once per audio block; for quantising live input)
    float getStepPhase() const { return stepPhaseAtomic.load(); }
    // Delay isn't triggered like an instrument, but delayPattern still
    // has its own Length and position within it, driven by the same
    // global step counter - see delayPattern's comment.
    int getCurrentDelayStep() const { return globalStepAtomic.load() % getPlayingDelayLength(); }

    // every sample loaded by any instrument - see SampleStore (Sampler.h)
    SampleStore samples;

    // Per-voice mix state (level, mute, sends to the FX returns), indexed
    // by VoiceId. The synths hold none. Delay Send is resolved fresh every
    // STEP into resolvedSends[0] (see resolveDelaySends); level and mute
    // are read live every block.
    std::array<MixStrip, numVoices> mix;

    // The four drum voices are slots (D2): each holds all four drum engines.
    // kick / snare / hihat / perc are the engine of the same name inside the
    // slot of the same name, i.e. what each slot runs when a project starts.
    std::array<DrumVoice, numDrumSlots> drumSlots;
    KickSynth& kick = drumSlots[0].kick;
    SnareSynth& snare = drumSlots[1].snare;
    HiHatSynth& hihat = drumSlots[2].hihat;
    // tuned percussion voice (Resonator.h) - SOUND_PLAN.txt Phase 6
    PercSynth& perc = drumSlots[3].perc;
    BassVoice bass;
    SkankSynth skank;
    // melody voice (leads / horns) - SOUND_PLAN.txt Phase 7
    LeadSynth lead;
    // Send effect, not a per-instrument voice - see DubDelay.h. Applies
    // to the whole mix bus, not sequenced/triggered like the three above.
    DubDelay delay;
    // Delay is not step-triggered - this StepPattern is used purely as
    // a curve + Length container (its step on/off/level/pitch data is
    // never touched) so Delay's Feedback/Tone/Drive/Wet can reuse the
    // exact same curve storage/serialization every instrument already
    // has (StepPattern::curves), sampled by the GLOBAL step counter
    // over this pattern's own adjustable Length instead of a per-
    // instrument step position - see ParamID.h's DelayParamID comment
    // and resolveDelayParams(). A single instance, not a bank: Delay
    // isn't recalled per Global Pattern like an instrument pattern is,
    // its curve applies globally regardless of which section is current
    // (only its section OVERRIDE varies per Global Pattern, same as
    // every other instrument's override).
    StepPattern delayPattern { numSteps };

    // Pattern banks: fixed size, matching StepPattern's own "always
    // allocate the max, only activeLength varies" philosophy - avoids
    // any dynamic growth complexity for a first pass. 1-indexed in the
    // UI, 0-indexed internally.
    static constexpr int bankSize = 16;

    // One bank per voice (slots, selected index, clipboard), indexed by VoiceId.
    // Order must match the VoiceId enum.
    using Banks = std::tuple<PatternBank<StepPattern>, PatternBank<StepPattern>, PatternBank<SkankPatternSlot>,
                             PatternBank<StepPattern>, PatternBank<StepPattern>, PatternBank<StepPattern>, PatternBank<StepPattern>,
                             // drum slots 4..15
                             PatternBank<StepPattern>, PatternBank<StepPattern>, PatternBank<StepPattern>, PatternBank<StepPattern>,
                             PatternBank<StepPattern>, PatternBank<StepPattern>, PatternBank<StepPattern>, PatternBank<StepPattern>,
                             PatternBank<StepPattern>, PatternBank<StepPattern>, PatternBank<StepPattern>, PatternBank<StepPattern>>;

    // Calls f (std::integral_constant<VoiceId, V>) for the voice chosen at run time
    // (every call must return the same type), or for every voice in order.
    template <std::size_t I = 0, typename F>
    static decltype (auto) visitVoice (VoiceId v, F&& f)
    {
        constexpr auto id = std::integral_constant<VoiceId, (VoiceId) I>{};
        if constexpr (I + 1 < (std::size_t) numVoices)
        {
            if ((std::size_t) v == I)
                return f (id);
            return visitVoice<I + 1> (v, f);
        }
        else
            return f (id);
    }
    template <typename F, std::size_t... I>
    static void forEachVoiceImpl (F&& f, std::index_sequence<I...>) { (f (std::integral_constant<VoiceId, (VoiceId) I>{}), ...); }
    template <typename F>
    static void forEachVoice (F&& f) { forEachVoiceImpl (f, std::make_index_sequence<(std::size_t) numVoices>{}); }
    Banks banks;

    template <VoiceId V> auto& bank() { return std::get<(size_t) V> (banks); }
    template <VoiceId V> const auto& bank() const { return std::get<(size_t) V> (banks); }

    // ---- D11 class 2: the audio thread's own copy of each playing pattern ----
    // The banks above (and delayPattern) are the message-thread MODEL. The
    // audio thread reads only these per-voice publishers' active buffers,
    // replaced at step boundaries (PatternPublisher.h). Every edit path that
    // changes a playing pattern publishes: the EditController after each
    // edit, ProjectIO::load and resetToDefaults for whole-project changes.
    // Transport start and a song section switch made by the audio thread
    // itself re-sync from the model directly.
    using Publishers = std::tuple<PatternPublisher<StepPattern>, PatternPublisher<StepPattern>, PatternPublisher<SkankPatternSlot>,
                                  PatternPublisher<StepPattern>, PatternPublisher<StepPattern>, PatternPublisher<StepPattern>,
                                  PatternPublisher<StepPattern>,
                                  PatternPublisher<StepPattern>, PatternPublisher<StepPattern>, PatternPublisher<StepPattern>, PatternPublisher<StepPattern>,
                                  PatternPublisher<StepPattern>, PatternPublisher<StepPattern>, PatternPublisher<StepPattern>, PatternPublisher<StepPattern>,
                                  PatternPublisher<StepPattern>, PatternPublisher<StepPattern>, PatternPublisher<StepPattern>, PatternPublisher<StepPattern>>;
    Publishers publishers { numSteps, StepPattern::maxLength, StepPattern::maxLength, numSteps, numSteps, numSteps, numSteps,
                            numSteps, numSteps, numSteps, numSteps, numSteps, numSteps, numSteps, numSteps, numSteps, numSteps, numSteps, numSteps };
    PatternPublisher<StepPattern> delayPublisher { numSteps };

    template <VoiceId V> auto& publisher() { return std::get<(size_t) V> (publishers); }
    template <VoiceId V> const auto& publisher() const { return std::get<(size_t) V> (publishers); }

    // message thread
    template <VoiceId V> void publishOne() { publisher<V>().publish (bank<V>().current()); }
    void publishPattern (VoiceId v)
    {
        visitVoice (v, [this] (auto id) { publishOne<decltype (id)::value>(); });
    }
    void publishDelayLane() { delayPublisher.publish (delayPattern); }
    void publishAllPatterns()
    {
        for (int v = 0; v < numVoices; ++v)
            publishPattern ((VoiceId) v);
        publishDelayLane();
    }

    // audio thread (or single-threaded setup)
    template <VoiceId V> const StepPattern& playingSteps() const { return stepsOf (publisher<V>().playing()); }
    const SkankPatternSlot& playingSkank() const { return publisher<VoiceId::Skank>().playing(); }
    const StepPattern& playingDelayLane() const { return delayPublisher.playing(); }
    const StepPattern& playingStepsOf (VoiceId v) const
    {
        return visitVoice (v, [this] (auto id) -> const StepPattern& { return playingSteps<decltype (id)::value>(); });
    }

    // Test seam: called on the audio thread at every step boundary, once per
    // voice, with the pattern the voice is playing and the step it is on.
    // Null in the app. Set before play(), never while rendering.
    using StepObserver = void (*) (void* context, VoiceId voice, const StepPattern& playing, int step);
    void setStepObserver (StepObserver f, void* context) { stepObserver = f; stepObserverContext = context; }

    // D5 control grid (ControlGrid.h). A lane is one continuous-rate engine
    // parameter of one voice. Message thread, transport stopped. Returns
    // false when the lane table is full or the id is not a parameter of the
    // voice. With no lane, rendering is exactly what it was before the grid.
    bool addContinuousParam (VoiceId v, int paramId);
    // the knob (base value) of an engine-scope parameter (of a drum slot's
    // ACTIVE engine), or nullptr
    std::atomic<float>* baseParamOf (VoiceId v, int paramId);
    // the knob of one engine of a drum slot, active or not
    std::atomic<float>* drumEngineParam (VoiceId v, DrumEngine e, int paramId);
    // what the engine's knobs are on a fresh start, by table id (a message-thread
    // call: it builds a throwaway synth)
    static std::vector<float> drumEngineDefaults (DrumEngine e);
    // a voice-scope parameter's value cell (the sends, the drum sample layer), or nullptr
    std::atomic<float>* voiceParamOf (VoiceId v, VoiceParamID id);

    // A drum slot back to what a new project has: its engines and sample layer,
    // mix strip, pattern bank (message thread; publish afterwards).
    void resetDrumVoice (VoiceId v)
    {
        drumSlot (v).resetAllToDefaults();
        setDrumEngine (v, originalDrumEngine (v));
        mix[(size_t) v].setShippedDefaults (v);
        visitVoice (v, [this] (auto id) { bank<decltype (id)::value>().resetToDefaults(); });
        resetDrumMeta (v);
    }
    // A new project has the first four slots as voices (Kick, Snare, Hi-Hat, Perc) and the other twelve free.
    void resetDrumMeta (VoiceId v)
    {
        auto& s = drumSlot (v);
        const bool first = drumSlotIndex (v) < 4;
        s.used.store (first);
        s.chokeGroup.store (0);
        s.sound.store (-1);
        s.name = first ? drumEngineName (originalDrumEngine (v)) : juce::String();
    }
    static juce::String drumEngineName (DrumEngine e)
    {
        static const char* const names[numDrumEngines] = { "Kick", "Snare", "Hi-Hat", "Perc", "Clap", "Block", "Shaker", "HR Hat", "Cymbal" };
        return names[(int) e];
    }
    bool isDrumUsed (VoiceId v) const { return isDrumVoice (v) && drumSlot (v).used.load(); }
    // the lowest free slot, or -1 when all sixteen are voices
    int firstFreeDrumSlot() const
    {
        for (int i = 0; i < numDrumSlots; ++i)
            if (! drumSlots[(size_t) i].used.load())
                return i;
        return -1;
    }
    // base, or base + " 2", " 3"... if another used voice already has that name (<= 10 characters)
    juce::String uniqueDrumName (const juce::String& base, int exceptSlot = -1) const
    {
        auto taken = [&] (const juce::String& n)
        {
            for (int i = 0; i < numDrumSlots; ++i)
                if (i != exceptSlot && drumSlots[(size_t) i].used.load() && drumSlots[(size_t) i].name == n)
                    return true;
            return false;
        };
        auto clean = base.trim().substring (0, DrumVoice::maxNameLength);
        if (clean.isEmpty())
            clean = "Drum";
        if (! taken (clean))
            return clean;
        for (int k = 2; k < 100; ++k)
        {
            const auto suffix = " " + juce::String (k);
            auto candidate = clean.substring (0, DrumVoice::maxNameLength - suffix.length()) + suffix;
            if (! taken (candidate))
                return candidate;
        }
        return clean;
    }

    DrumVoice& drumSlot (VoiceId v) { return drumSlots[(size_t) drumSlotIndex (v)]; }
    const DrumVoice& drumSlot (VoiceId v) const { return drumSlots[(size_t) drumSlotIndex (v)]; }
    DrumEngine getDrumEngine (VoiceId v) const
    {
        return isDrumVoice (v) ? (DrumEngine) drumSlot (v).engine.load() : DrumEngine::Kick;
    }
    // Raw switch: nothing is reset here. Use EditController::changeDrumEngine.
    void setDrumEngine (VoiceId v, DrumEngine e) { drumSlot (v).engine.store ((int) e); }
    void clearContinuousParams() { laneCount.store (0); }
    int getContinuousLaneCount() const { return laneCount.load(); }
    // The current chunk's per-sample values of a lane (the whole chunk, valid
    // while the chunk renders); how a synth reads them.
    const float* getLaneValues (int lane) const { return lanes[(size_t) lane].out.data(); }
    // Test seam, audio thread: once per lane per grid period inside a chunk (at most
    // controlGridSize values), with the transport sample of the first value.
    using LaneObserver = void (*) (void* context, int lane, std::int64_t firstTransportSample, const float* values, int n);
    void setLaneObserver (LaneObserver f, void* context) { laneObserver = f; laneObserverContext = context; }

    // D3: called on the audio thread for every step hit (the first of a step and
    // each roll hit) with the transport sample the hit starts on
    using HitObserver = void (*) (void* context, VoiceId voice, int step, long long transportSample);
    void setHitObserver (HitObserver f, void* context) { hitObserver = f; hitObserverContext = context; }
    double samplesPerStep() const;
    int getRollRefusedCount() const { return rolls.refusedCount(); }
    void takePendingPatterns()
    {
        bool any = false;
        forEachVoice ([&] (auto id) { any |= publisher<decltype (id)::value>().takePending(); });
        any |= delayPublisher.takePending();
        if (any)
            updatePlayingLengths();
    }
    void loadAllPlayingFromModel()
    {
        forEachVoice ([this] (auto id) { publisher<decltype (id)::value>().loadPlayingFromModel (bank<decltype (id)::value>().current()); });
        delayPublisher.loadPlayingFromModel (delayPattern);
        updatePlayingLengths();
    }
    // length of the pattern the audio thread is playing, readable from the UI
    int getPlayingLength (VoiceId v) const { return playingLengths[(size_t) v].load(); }
    int getPlayingDelayLength() const { return playingDelayLength.load(); }

    // Swaps and publications counted since construction (tests, diagnostics)
    int getPatternSwapCount() const
    {
        int n = delayPublisher.getSwapCount();
        forEachVoice ([&] (auto id) { n += publisher<decltype (id)::value>().getSwapCount(); });
        return n;
    }

    // Runs f on the bank of a runtime-chosen voice. f must return the same
    // type for every bank (use a generic lambda). Lets generic code (the
    // edit controller) reach any voice without a switch of its own.
    template <typename F>
    decltype (auto) withBank (VoiceId v, F&& f)
    {
        return visitVoice (v, [this, &f] (auto id) -> decltype (auto) { return f (bank<decltype (id)::value>()); });
    }

    // the StepPattern of a bank slot, by runtime voice
    StepPattern& stepsAt (VoiceId v, int slot)
    {
        return withBank (v, [slot] (auto& b) -> StepPattern& { return stepsOf (b[(size_t) slot]); });
    }

    // Runtime-VoiceId access to the selected pattern index.
    int getCurrentPatternIndex (VoiceId v) const
    {
        return visitVoice (v, [this] (auto id) { return bank<decltype (id)::value>().getCurrentIndex(); });
    }
    void setCurrentPatternIndex (VoiceId v, int index)
    {
        visitVoice (v, [this, index] (auto id) { bank<decltype (id)::value>().setCurrentIndex (index); });
    }

    int getCurrentKickPatternIndex() const { return bank<VoiceId::Kick>().getCurrentIndex(); }
    int getCurrentBassPatternIndex() const { return bank<VoiceId::Bass>().getCurrentIndex(); }
    int getCurrentSkankPatternIndex() const { return bank<VoiceId::Skank>().getCurrentIndex(); }
    int getCurrentSnarePatternIndex() const { return bank<VoiceId::Snare>().getCurrentIndex(); }
    int getCurrentHiHatPatternIndex() const { return bank<VoiceId::HiHat>().getCurrentIndex(); }
    int getCurrentPercPatternIndex() const { return bank<VoiceId::Perc>().getCurrentIndex(); }
    int getCurrentLeadPatternIndex() const { return bank<VoiceId::Lead>().getCurrentIndex(); }
    void setCurrentKickPatternIndex (int index) { bank<VoiceId::Kick>().setCurrentIndex (index); }
    void setCurrentBassPatternIndex (int index) { bank<VoiceId::Bass>().setCurrentIndex (index); }
    void setCurrentSkankPatternIndex (int index) { bank<VoiceId::Skank>().setCurrentIndex (index); }
    void setCurrentSnarePatternIndex (int index) { bank<VoiceId::Snare>().setCurrentIndex (index); }
    void setCurrentHiHatPatternIndex (int index) { bank<VoiceId::HiHat>().setCurrentIndex (index); }
    void setCurrentPercPatternIndex (int index) { bank<VoiceId::Perc>().setCurrentIndex (index); }
    void setCurrentLeadPatternIndex (int index) { bank<VoiceId::Lead>().setCurrentIndex (index); }

    // Always the currently selected slot of each bank (the "live" pattern).
    StepPattern& kickPattern() { return bank<VoiceId::Kick>().current(); }
    const StepPattern& kickPattern() const { return bank<VoiceId::Kick>().current(); }
    StepPattern& bassPattern() { return bank<VoiceId::Bass>().current(); }
    const StepPattern& bassPattern() const { return bank<VoiceId::Bass>().current(); }
    StepPattern& skankPattern() { return bank<VoiceId::Skank>().current().steps; }
    const StepPattern& skankPattern() const { return bank<VoiceId::Skank>().current().steps; }
    SkankPatternSlot& skankPatternSlot() { return bank<VoiceId::Skank>().current(); }
    const SkankPatternSlot& skankPatternSlot() const { return bank<VoiceId::Skank>().current(); }
    StepPattern& snarePattern() { return bank<VoiceId::Snare>().current(); }
    const StepPattern& snarePattern() const { return bank<VoiceId::Snare>().current(); }
    StepPattern& hihatPattern() { return bank<VoiceId::HiHat>().current(); }
    const StepPattern& hihatPattern() const { return bank<VoiceId::HiHat>().current(); }
    StepPattern& percPattern() { return bank<VoiceId::Perc>().current(); }
    const StepPattern& percPattern() const { return bank<VoiceId::Perc>().current(); }
    StepPattern& leadPattern() { return bank<VoiceId::Lead>().current(); }
    const StepPattern& leadPattern() const { return bank<VoiceId::Lead>().current(); }

    // Section-level voicing override (see project_raw_dub_song_architecture
    // memory: instrument params are the track's base identity, Global
    // Pattern overrides are section variations - "verse bass darker,
    // bridge bass more driven"). Read on the audio thread (advanceStep,
    // for whichever Global Pattern is current) and written from the UI
    // thread (toggling/dragging the override), so every field is atomic
    // - same reasoning as StepPattern's per-step atomics.
    // curve/hasCurve let a section override hold its own shaped curve
    // instead of just a flat value, for any curve-capable param - a
    // section-local variant of that param's phrase gesture, independent
    // of the pattern's own curve (see project_raw_dub_song_architecture
    // memory: pattern curve = phrase gesture, section override = voicing
    // choice; this lets a voicing choice BE a shaped gesture too,
    // without touching the pattern curve other sections/patterns still
    // see). PointCurve is already internally atomic (see its own
    // comment), so embedding it here needs no extra synchronisation -
    // same reasoning as StepPattern::curves.
    // everTouched is distinct from active: the value-box toggle
    // deliberately leaves a curve/value in place when switched off (see
    // MainComponent's onValueBoxClick - "toggling off doesn't discard
    // it, so toggling back on later picks up right where you left off"),
    // so a toggled-off-but-configured override still needs to round-trip
    // through save/load. everTouched is what ProjectIO checks to decide
    // whether a slot is worth serializing at all - it is NEVER consulted
    // during playback resolution, only `active` is (see resolveParam).
    struct ParamOverride
    {
        std::atomic<bool> everTouched { false };
        std::atomic<bool> active { false };
        std::atomic<float> value { 0.0f };
        std::atomic<bool> hasCurve { false };
        PointCurve curve;
    };

    // Sparse per-instrument override storage - every continuous,
    // trigger-time-resolved parameter on every instrument can have a
    // section override, keyed by that instrument's own ParamID enum
    // (cast to int; each instrument's array has its own id-space, no
    // collision risk between e.g. KickParamID::Tune and BassParamID::
    // Tune both being 0). A fixed std::array<ParamOverride,
    // maxParamsPerInstrument>, NOT a std::map - was a std::map until the
    // 2026-07-11 realtime-audio-safety fix, when it became clear that
    // getOrCreateOverride/removeOverride (called from the message thread,
    // e.g. a value-box click) structurally mutating a map while
    // resolveParam concurrently calls findOverride on the SAME map from
    // the audio thread (every render block, not just while playing - see
    // resolveDelaySends) is a genuine data race, not a hypothetical one.
    // A fixed array indexed directly by paramId never structurally
    // mutates - "does this section have an override for this param" is
    // just ParamOverride::active (itself atomic), toggled in place. This
    // was 4 individually-named ParamOverride fields (bassDriveOverride
    // etc) before generalizing past Bass/Skank's original 4 params to
    // every instrument's full param set; a fixed array avoids ~30
    // near-identical named fields (and their ~30 lines of reset/copy/
    // save/load boilerplate each) once every instrument has one. See
    // hasOverride/findOverride/getOrCreateOverride/removeOverride below -
    // the uniform way any code (UI or resolve-at-trigger-time) reads/
    // writes into one of these, regardless of which instrument's array
    // it's given. paramId is trusted/internal here (always a real enum
    // value - see ParamID.h); untrusted paramIds (parsed from a project
    // file) must be bounds-checked by the CALLER, see ProjectIO.cpp.
    //
    // Two arrays, one per parameter scope (D5): `engine` is indexed by the
    // instrument's own ParamID enum, `voice` by VoiceParamID (the sends),
    // reached through voiceParamId(). operator[] picks by id range, so every
    // helper below (and the UI, which carries one int id per row) works for
    // both scopes unchanged.
    struct OverrideSlots
    {
        std::array<ParamOverride, maxParamsPerInstrument> engine;
        std::array<ParamOverride, numVoiceParams> voice;

        ParamOverride& operator[] (size_t id)
        {
            return isVoiceParamId ((int) id) ? voice[id - (size_t) voiceParamIdBase] : engine[id];
        }
        const ParamOverride& operator[] (size_t id) const
        {
            return isVoiceParamId ((int) id) ? voice[id - (size_t) voiceParamIdBase] : engine[id];
        }
        // engine-scope slot count (what the save/load loops walk)
        size_t size() const { return engine.size(); }
    };

    static bool hasOverride (const OverrideSlots& m, int paramId) { return m[(size_t) paramId].active.load(); }
    static const ParamOverride* findOverride (const OverrideSlots& m, int paramId)
    {
        return m[(size_t) paramId].active.load() ? &m[(size_t) paramId] : nullptr;
    }
    static ParamOverride* findOverride (OverrideSlots& m, int paramId)
    {
        return m[(size_t) paramId].active.load() ? &m[(size_t) paramId] : nullptr;
    }
    // Every slot already exists - "creating" one just means marking it
    // touched (for serialization, see ParamOverride::everTouched) and
    // handing back the reference; no insertion, so no structural
    // mutation ever happens here.
    static ParamOverride& getOrCreateOverride (OverrideSlots& m, int paramId)
    {
        auto& ov = m[(size_t) paramId];
        ov.everTouched.store (true);
        return ov;
    }
    // Resets one slot fully back to its default state (not just
    // active=false) - matches what erasing a map entry used to mean:
    // the NEXT getOrCreateOverride sees a genuinely fresh override, not
    // stale value/curve content from before this slot was last removed.
    static void resetOverrideSlot (ParamOverride& ov)
    {
        ov.everTouched.store (false);
        ov.active.store (false);
        ov.value.store (0.0f);
        ov.hasCurve.store (false);
        ov.curve.resetToValue (0.5f);
    }
    static void removeOverride (OverrideSlots& m, int paramId) { resetOverrideSlot (m[(size_t) paramId]); }
    static void clearOverrides (OverrideSlots& m)
    {
        for (auto& ov : m.engine) resetOverrideSlot (ov);
        for (auto& ov : m.voice) resetOverrideSlot (ov);
    }
    // ParamOverride can't be copy-assigned via `=` (atomics aren't
    // copyable) - field-by-field, same reasoning as PointCurve::copyFrom.
    // Used by copySectionVoicingOverrides ("Duplicate" must carry every
    // section override along, not silently drop back to base). Copies
    // every slot unconditionally (touched or not) - simpler than
    // branching, and correct either way since an untouched slot is
    // already at its default on both sides.
    static void copyOverrideMap (OverrideSlots& dst, const OverrideSlots& src)
    {
        auto copyOne = [] (ParamOverride& d, const ParamOverride& o)
        {
            d.everTouched.store (o.everTouched.load());
            d.active.store (o.active.load());
            d.value.store (o.value.load());
            d.hasCurve.store (o.hasCurve.load());
            d.curve.copyFrom (o.curve);
        };
        for (size_t i = 0; i < dst.engine.size(); ++i)
            copyOne (dst.engine[i], src.engine[i]);
        for (size_t i = 0; i < dst.voice.size(); ++i)
            copyOne (dst.voice[i], src.voice[i]);
    }

    // Global Patterns - see project_raw_dub_song_architecture memory.
    // A Global Pattern otherwise has no musical data of its own; it's
    // just a saved combination of the five instruments' pattern-bank
    // indices, plus these optional voicing overrides. "used" distinguishes
    // an actual saved combination from an empty slot. kickIndex/bassIndex/
    // skankIndex/snareIndex/hihatIndex are only ever touched from the UI
    // thread (saving/recalling is a deliberate action; the audio thread
    // only ever reads the already-atomic currentXIndex setters they get
    // copied into) - but the override maps ARE read directly by the
    // audio thread, hence ParamOverride's atomics. Because ParamOverride
    // holds atomics, GlobalPattern can't be copy-assigned as a whole (see
    // saveCurrentAsGlobalPattern/reset() below, which mutate fields
    // individually instead).
    struct GlobalPattern
    {
        bool used = false;
        // Indexed by VoiceId: which pattern-bank slot each voice plays,
        // and each voice's section-voicing overrides.
        std::array<int, numVoices> patternIndex {};
        // D4: how many steps the section lasts before every voice cycle
        // resets (and a song section counts one repeat). 0 = the longest
        // pattern playing in it, which is what a section always was. Read
        // by the audio thread every step.
        std::atomic<int> sectionLength { 0 };
        std::array<OverrideSlots, numVoices> overrides;
        // Delay has no per-Global-Pattern index (its curve isn't
        // "recalled" like an instrument pattern is - see delayPattern's
        // comment), but its section OVERRIDE still varies per Global
        // Pattern exactly like every other instrument's, e.g. "this
        // breakdown section wants Feedback pinned higher."
        OverrideSlots delayOverrides;

        void reset()
        {
            used = false;
            patternIndex.fill (0);
            sectionLength.store (0);
            for (auto& o : overrides)
                clearOverrides (o);
            clearOverrides (delayOverrides);
        }
    };
    static constexpr int globalPatternBankSize = 16;
    std::array<GlobalPattern, globalPatternBankSize> globalPatterns;

    bool isGlobalPatternUsed (int slot) const { return globalPatterns[(size_t) slot].used; }

    int getCurrentGlobalPatternSlot() const { return currentGlobalPatternSlot.load(); }
    // UI-driven only - just tracks "what am I currently editing," but
    // also now determines which slot's overrides apply during playback,
    // so the audio thread needs to read it too (see advanceStep).
    void setCurrentGlobalPatternSlot (int slot) { currentGlobalPatternSlot.store (slot); }

    // Explicit action only - never created automatically from live
    // jamming. Captures whatever the three instruments' current pattern
    // indices are right now. Deliberately leaves any existing overrides
    // on this slot untouched - those are edited through their own
    // controls, not reset every time the pattern combination is saved.
    void saveCurrentAsGlobalPattern (int slot)
    {
        auto& gp = globalPatterns[(size_t) slot];
        gp.used = true;
        for (int v = 0; v < numVoices; ++v)
            gp.patternIndex[(size_t) v] = getCurrentPatternIndex ((VoiceId) v);
    }

    static constexpr int maxSectionLength = 256;
    int getSectionLength (int slot) const { return globalPatterns[(size_t) slot].sectionLength.load(); }
    void setSectionLength (int slot, int steps)
    {
        globalPatterns[(size_t) slot].sectionLength.store (juce::jlimit (0, maxSectionLength, steps));
    }

    // Erases this slot's saved combination and overrides (back to an
    // empty/unused slot) - doesn't touch the instruments' live state or
    // any instrument pattern's actual content, only this Global
    // Pattern's own saved reference. Stays "current" either way, same as
    // any other slot - clearing doesn't move you elsewhere.
    void clearGlobalPattern (int slot)
    {
        globalPatterns[(size_t) slot].reset();
    }

    // For "Duplicate" - an override IS part of what's currently live (the
    // slider shows it when active), so branching off the current pattern
    // must carry every section-voicing override along, not silently
    // drop back to the base sound in the new slot.
    void copySectionVoicingOverrides (int fromSlot, int toSlot)
    {
        auto& src = globalPatterns[(size_t) fromSlot];
        auto& dst = globalPatterns[(size_t) toSlot];
        for (int v = 0; v < numVoices; ++v)
            copyOverrideMap (dst.overrides[(size_t) v], src.overrides[(size_t) v]);
        copyOverrideMap (dst.delayOverrides, src.delayOverrides);
    }

    // For "Duplicate" - finds the next slot with no saved content, or
    // -1 if the whole bank is full. excludeSlot must never be returned:
    // duplicating the current pattern into itself (both empty, e.g. a
    // fresh project sitting on Pattern 1) would be a silent no-op -
    // nothing visibly changes because the "new" slot IS the current one.
    int findFirstEmptyGlobalPatternSlot (int excludeSlot) const
    {
        for (int i = 0; i < globalPatternBankSize; ++i)
            if (i != excludeSlot && ! globalPatterns[(size_t) i].used)
                return i;
        return -1;
    }

    // Switches all three instruments' current pattern index at once to
    // match the saved combination. Returns false (no-op) if the slot
    // was never saved.
    bool recallGlobalPattern (int slot)
    {
        auto& gp = globalPatterns[(size_t) slot];
        if (! gp.used)
            return false;

        for (int v = 0; v < numVoices; ++v)
            setCurrentPatternIndex ((VoiceId) v, gp.patternIndex[(size_t) v]);
        return true;
    }

    // "Make Unique" (see project_raw_dub_song_architecture memory,
    // shared instrument pattern lifecycle). Per-instrument granularity:
    // if the pattern you're about to edit is shared by more than one
    // Global Pattern, forking only THAT instrument's pattern - not all
    // three - lets you make this section's edit local without silently
    // changing every other section that happens to reuse the same
    // pattern. Sharing is normal/wanted (e.g. same Bass across two
    // sections, different Skank) - it's editing a SHARED pattern in
    // place that would be the surprise, not the sharing itself.

    // Which Global Patterns (1-indexed slot numbers, used ones only)
    // reference a given instrument pattern index right now.
    // Which Global Patterns (1-indexed, used ones only) point at a voice's pattern index.
    std::vector<int> globalPatternsReferencing (VoiceId v, int index) const
    {
        std::vector<int> result;
        for (int i = 0; i < globalPatternBankSize; ++i)
            if (globalPatterns[(size_t) i].used && globalPatterns[(size_t) i].patternIndex[(size_t) v] == index)
                result.push_back (i + 1);
        return result;
    }
    std::vector<int> globalPatternsReferencingKick (int index) const { return globalPatternsReferencing (VoiceId::Kick, index); }
    std::vector<int> globalPatternsReferencingBass (int index) const { return globalPatternsReferencing (VoiceId::Bass, index); }
    std::vector<int> globalPatternsReferencingSkank (int index) const { return globalPatternsReferencing (VoiceId::Skank, index); }
    std::vector<int> globalPatternsReferencingSnare (int index) const { return globalPatternsReferencing (VoiceId::Snare, index); }
    std::vector<int> globalPatternsReferencingHiHat (int index) const { return globalPatternsReferencing (VoiceId::HiHat, index); }
    std::vector<int> globalPatternsReferencingPerc (int index) const { return globalPatternsReferencing (VoiceId::Perc, index); }
    std::vector<int> globalPatternsReferencingLead (int index) const { return globalPatternsReferencing (VoiceId::Lead, index); }

    // Finds a bank slot with no notes on - safe to treat as an available
    // fork destination, since instrument pattern banks (unlike Global
    // Patterns) have no explicit "used" flag of their own to check instead.
    int findEmptyKickPatternSlot() const { return bank<VoiceId::Kick>().findEmptySlot(); }
    int findEmptyBassPatternSlot() const { return bank<VoiceId::Bass>().findEmptySlot(); }
    int findEmptySkankPatternSlot() const { return bank<VoiceId::Skank>().findEmptySlot(); }
    int findEmptySnarePatternSlot() const { return bank<VoiceId::Snare>().findEmptySlot(); }
    int findEmptyHiHatPatternSlot() const { return bank<VoiceId::HiHat>().findEmptySlot(); }
    int findEmptyPercPatternSlot() const { return bank<VoiceId::Perc>().findEmptySlot(); }
    int findEmptyLeadPatternSlot() const { return bank<VoiceId::Lead>().findEmptySlot(); }

    // Forks the CURRENT pattern into a free bank slot and rewires only
    // the current Global Pattern to it - other Global Patterns that
    // shared the old slot keep pointing at it, untouched. Returns the
    // new slot index (0-indexed), or -1 if the bank is full.
    template <VoiceId V>
    int makeUnique()
    {
        int freeSlot = bank<V>().forkCurrentIntoFreeSlot();
        if (freeSlot < 0)
            return -1;
        saveCurrentAsGlobalPattern (getCurrentGlobalPatternSlot());
        return freeSlot;
    }
    int makeKickPatternUnique() { return makeUnique<VoiceId::Kick>(); }
    int makeBassPatternUnique() { return makeUnique<VoiceId::Bass>(); }
    int makeSkankPatternUnique() { return makeUnique<VoiceId::Skank>(); }
    int makeSnarePatternUnique() { return makeUnique<VoiceId::Snare>(); }
    int makeHiHatPatternUnique() { return makeUnique<VoiceId::HiHat>(); }
    int makePercPatternUnique() { return makeUnique<VoiceId::Perc>(); }
    int makeLeadPatternUnique() { return makeUnique<VoiceId::Lead>(); }

    // Copy/Paste - a general-purpose way to move one pattern's content
    // into ANY other slot (not just the first empty one, like Make
    // Unique), always operating on "the current pattern" on both ends,
    // same mental model as every other current-pattern action in this
    // app (Save/Make Unique/etc - see project_raw_dub_song_architecture
    // memory). Workflow: select a source slot, Copy; select a
    // destination slot, Paste - the clipboard itself is plain UI-
    // adjacent scratch state, never saved to the project file, and
    // persists across Global Pattern/instrument-pattern switches until
    // overwritten by the next Copy, same as any normal clipboard.
    // Paste OVERWRITES the destination slot's content in place - unlike
    // Make Unique, it never changes which slot is selected, so no
    // Global Pattern reference needs rewiring.
    void copyCurrentKickPattern() { bank<VoiceId::Kick>().copyCurrentToClipboard(); }
    void copyCurrentBassPattern() { bank<VoiceId::Bass>().copyCurrentToClipboard(); }
    void copyCurrentSkankPattern() { bank<VoiceId::Skank>().copyCurrentToClipboard(); }
    void copyCurrentSnarePattern() { bank<VoiceId::Snare>().copyCurrentToClipboard(); }
    void copyCurrentHiHatPattern() { bank<VoiceId::HiHat>().copyCurrentToClipboard(); }
    void copyCurrentPercPattern() { bank<VoiceId::Perc>().copyCurrentToClipboard(); }
    void copyCurrentLeadPattern() { bank<VoiceId::Lead>().copyCurrentToClipboard(); }

    bool hasKickClipboard() const { return bank<VoiceId::Kick>().hasClipboard(); }
    bool hasBassClipboard() const { return bank<VoiceId::Bass>().hasClipboard(); }
    bool hasSkankClipboard() const { return bank<VoiceId::Skank>().hasClipboard(); }
    bool hasSnareClipboard() const { return bank<VoiceId::Snare>().hasClipboard(); }
    bool hasHiHatClipboard() const { return bank<VoiceId::HiHat>().hasClipboard(); }
    bool hasPercClipboard() const { return bank<VoiceId::Perc>().hasClipboard(); }
    bool hasLeadClipboard() const { return bank<VoiceId::Lead>().hasClipboard(); }

    void pasteToCurrentKickPattern() { bank<VoiceId::Kick>().pasteClipboardToCurrent(); }
    void pasteToCurrentBassPattern() { bank<VoiceId::Bass>().pasteClipboardToCurrent(); }
    void pasteToCurrentSkankPattern() { bank<VoiceId::Skank>().pasteClipboardToCurrent(); }
    void pasteToCurrentSnarePattern() { bank<VoiceId::Snare>().pasteClipboardToCurrent(); }
    void pasteToCurrentHiHatPattern() { bank<VoiceId::HiHat>().pasteClipboardToCurrent(); }
    void pasteToCurrentPercPattern() { bank<VoiceId::Perc>().pasteClipboardToCurrent(); }
    void pasteToCurrentLeadPattern() { bank<VoiceId::Lead>().pasteClipboardToCurrent(); }

    // Song Mode - see project_raw_dub_song_architecture memory, "Song:
    // deliberately stupid - just an ordered list of Global Pattern
    // numbers." A Section is nothing but a reference to an existing
    // Global Pattern plus how many times to repeat it before moving on -
    // it owns no musical data and no overrides of its own. Wanting two
    // sections that are almost-but-not-quite the same (e.g. "Verse 2
    // opens the filter a bit") is already solved by Duplicate + Make
    // Unique on the Global Pattern itself - Song Mode doesn't need a
    // second override layer to cover that, and deliberately doesn't have
    // one (see the architecture-review conversation this was designed
    // in - a third resolution tier on top of pattern-curve vs section-
    // override was explicitly rejected as the wrong kind of complexity).
    //
    // globalPatternSlot/repeatCount are atomic - edited from the UI
    // thread (the Song tab's rows) but read from the audio thread every
    // step while Song Mode is engaged (see advanceStep). label is plain
    // (never touched by the audio thread - purely cosmetic, shown in
    // the UI only).
    struct SongSection
    {
        std::atomic<int> globalPatternSlot { 0 };
        std::atomic<int> repeatCount { 1 };
        juce::String label;
    };
    // Generous fixed cap, same "always allocate the max" philosophy as
    // every other bank in this class - a song reuses Global Patterns
    // across many sections (a "Chorus" section might appear four times
    // pointing at the same Global Pattern), so this is deliberately
    // larger than globalPatternBankSize, not bound by it.
    static constexpr int maxSongSections = 32;
    std::array<SongSection, maxSongSections> song;

    int getSongLength() const { return songLength.load(); }
    // Bounds-checked read/write access for the UI's section rows -
    // returns a reference into the fixed array (never null; indices
    // beyond the current length are simply unused rows, still valid
    // memory, matching StepPattern's own "always allocate maxLength"
    // convention).
    SongSection& songSectionAt (int index) { return song[(size_t) juce::jlimit (0, maxSongSections - 1, index)]; }
    const SongSection& songSectionAt (int index) const { return song[(size_t) juce::jlimit (0, maxSongSections - 1, index)]; }
    // For ProjectIO::load only - every other caller should go through
    // addSongSection/removeSongSection so the array stays contiguous
    // (no gaps); load already writes sections in order starting at 0,
    // so it just needs to declare how many are valid afterward.
    void setSongLength (int length) { songLength.store (juce::jlimit (0, maxSongSections, length)); }

    // Structural edits below are UI-thread-only, exactly like every
    // other pattern-bank edit in this class - see the class-level
    // reasoning on why array shifts here are safe (no reallocation, no
    // crash risk; a section mid-shift being read by the audio thread at
    // the exact same instant is, at worst, one block of stale section
    // data, the same class of benign glitch already accepted for Paste
    // while playing).
    void addSongSection (int globalPatternSlot)
    {
        int len = songLength.load();
        if (len >= maxSongSections)
            return;
        song[(size_t) len].globalPatternSlot.store (globalPatternSlot);
        song[(size_t) len].repeatCount.store (1);
        song[(size_t) len].label.clear();
        songLength.store (len + 1);
    }
    void removeSongSection (int index)
    {
        int len = songLength.load();
        if (index < 0 || index >= len)
            return;
        for (int i = index; i < len - 1; ++i)
        {
            song[(size_t) i].globalPatternSlot.store (song[(size_t) (i + 1)].globalPatternSlot.load());
            song[(size_t) i].repeatCount.store (song[(size_t) (i + 1)].repeatCount.load());
            song[(size_t) i].label = song[(size_t) (i + 1)].label;
        }
        songLength.store (len - 1);
    }
    void moveSongSectionUp (int index)
    {
        if (index <= 0 || index >= songLength.load())
            return;
        swapSongSections (index, index - 1);
    }
    void moveSongSectionDown (int index)
    {
        if (index < 0 || index >= songLength.load() - 1)
            return;
        swapSongSections (index, index + 1);
    }

    // Playback - see AudioEngine.cpp's advanceStep/renderNextBlock for
    // the actual advancement logic. Engaging/disengaging never touches
    // the transport by itself except requestPlaySong (an explicit "play
    // from the top" action, same spirit as clicking a Global Pattern
    // button) - Stop and any manual Global Pattern click both disengage
    // Song Mode, so the transport never fights the user's hands, same
    // precedent as every other "manual always wins, live" control in
    // this app.
    void requestPlaySong() { if (songLength.load() > 0) songPlayRequested.store (true); }
    void disengageSongMode() { songModeEngaged.store (false); }
    bool isSongModeEngaged() const { return songModeEngaged.load(); }
    int getCurrentSongSectionIndex() const { return currentSongSectionIndex.load(); }
    int getCurrentSongSectionRepeats() const { return songSectionRepeatsSoFar.load(); }

private:
    void swapSongSections (int a, int b)
    {
        int gp = song[(size_t) a].globalPatternSlot.load();
        int rc = song[(size_t) a].repeatCount.load();
        juce::String lbl = song[(size_t) a].label;
        song[(size_t) a].globalPatternSlot.store (song[(size_t) b].globalPatternSlot.load());
        song[(size_t) a].repeatCount.store (song[(size_t) b].repeatCount.load());
        song[(size_t) a].label = song[(size_t) b].label;
        song[(size_t) b].globalPatternSlot.store (gp);
        song[(size_t) b].repeatCount.store (rc);
        song[(size_t) b].label = lbl;
    }
    std::atomic<int> songLength { 0 };

    // Bank, selected index and clipboard of every voice live in `banks`.

    enum class TransportCmd { None, Play, Stop };

    // Song Mode playback state - see the public API above.
    // songStepsSinceSectionStart is audio-thread-only (mirrors
    // globalStep's own "mutated exclusively inside renderNextBlock/
    // advanceStep" convention) - it's what distinguishes "a genuine
    // full-cycle wrap" from "the very first step right after switching
    // into this section," which would otherwise also compute to
    // globalStep==0 and misfire an immediate extra repeat/advance (see
    // the design conversation this was worked out in). Reset to 0 only
    // by switchToSongSection, incremented once per advanceStep() call
    // while Song Mode is engaged.
    void switchToSongSection (int index);
    std::atomic<bool> songModeEngaged { false };
    std::atomic<bool> songPlayRequested { false };
    std::atomic<int> currentSongSectionIndex { 0 };
    std::atomic<int> songSectionRepeatsSoFar { 0 };
    int songStepsSinceSectionStart = 0;
    bool sectionRestart = false;   // audio thread: the next step is step 0 of a section just switched to

    void advanceStep();
    void resolveDelaySends();
    void resolveDelayParams (float& feedbackOut, float& toneOut, float& driveOut, float& wetOut);
    // Renders Kick/Bass/Skank/Snare/HiHat into their own scratch buffers, sums them
    // into out (the dry mix, unchanged from before), builds the
    // separately-weighted DelaySend sum, and feeds that to delay.process
    // - shared by both renderNextBlock call sites (the chunked "playing"
    // loop and the "stopped but letting a manual hit ring out" branch).
    void renderInstrumentsAndDelay (float* outL, float* outR, int numSamples);
    void applyLiveEvent (const LiveEvent& e);
    static constexpr float kAuditionLengthMs = 200.0f, kAuditionReleaseMs = 100.0f;   // the longest a Bass audition rings (hold, release)
    static constexpr float kAuditionSkankDecayMs = 400.0f, kAuditionLeadLengthMs = 300.0f;   // and the Skank chord / Lead note

    std::atomic<int> currentGlobalPatternSlot { 0 }; // always valid, defaults to Pattern 1

    double sampleRate = 44100.0;
    std::atomic<double> tempoBpm { 120.0 };
    std::atomic<bool> playing { false };
    std::atomic<TransportCmd> pendingCommand { TransportCmd::None };

    // audio-thread-only transport state (mutated exclusively while
    // processing pendingCommand inside renderNextBlock)
    double samplePositionInStep = 0.0;
    std::atomic<float> stepPhaseAtomic { 0.0f };
    // transport position in samples since Play, and the sample at which the
    // current step began: the grid and the musical position use integers, so
    // they do not depend on how the buffer is cut
    std::int64_t transportSample = 0;
    std::int64_t stepStartSample = 0;
    std::array<ContinuousLane, maxContinuousLanes> lanes;
    std::atomic<int> laneCount { 0 };
    int laneCapacity = 0;
    bool lanesLive = false;   // audio thread: the lanes' out[] hold this chunk's values (transport running, lanes present)
    HitObserver hitObserver = nullptr;
    void* hitObserverContext = nullptr;
    LaneObserver laneObserver = nullptr;
    void* laneObserverContext = nullptr;
    void evaluateLanes (double samplesPerStepNow, int sampleOffsetInChunk);
    void ensureLaneCapacity (int numSamples);
    // drum slots: trigger / render whichever engine the slot runs
    int syncDrumEngine (DrumVoice& slot);   // returns the engine now sounding
    void triggerDrum (VoiceId v, float levelGain, int semitoneOffset, float fraction, const GlobalPattern& gp, float decayScale = 1.0f);
    // Choke groups (audio thread only). chokeNow is the absolute sample a hit starts at (rendered samples
    // before the block + the position in it); the last started hit of each group (1 = A, 2 = B) is
    // remembered so that two hits in the same sample resolve by slot, whatever order they are processed in.
    // Returns false when the hit must not start (a lower slot of the group already starts at this sample).
    bool chokeBeforeHit (VoiceId v);
    long long blockClock = 0, chokeNow = 0;
    std::array<long long, 3> chokeLastTime { { -1, -1, -1 } };
    std::array<int, 3> chokeLastSlot { { -1, -1, -1 } };
    void triggerStepHit (VoiceId v, int step, const GlobalPattern& gp);
    RollScheduler rolls;   // D3: later hits of rolled steps (audio thread only)
    void renderDrum (VoiceId v, float* out, int numSamples, double gain);
    int globalStep = 0;
    std::atomic<int> globalStepAtomic { 0 };
    StepObserver stepObserver = nullptr;
    void* stepObserverContext = nullptr;
    std::array<std::atomic<int>, numVoices> playingLengths {};
    std::atomic<int> playingDelayLength { numSteps };
    void updatePlayingLengths()
    {
        forEachVoice ([this] (auto id) { playingLengths[(size_t) decltype (id)::value].store (playingSteps<decltype (id)::value>().getActiveLength()); });
        playingDelayLength.store (playingDelayLane().getActiveLength());
    }

    // Scratch buffers for DubDelay's send - each instrument renders into
    // its OWN buffer first (instead of straight into the shared mix) so
    // AudioEngine can build a separately-weighted send sum
    // (kickOut*kickSend + bassOut*bassSend + skankOut*skankSend) without
    // that weighting leaking into the dry mix itself. Resized lazily in
    // renderNextBlock to whatever numSamples turns out to be, rather
    // than assumed from prepare()'s blockSize - JUCE doesn't guarantee
    // every callback matches the size it announced up front.
    // Live events: producer = UI thread, consumer = audio thread. Each block
    // drains the queue into liveBatch (audio-thread-only, preallocated) and
    // applies the events at their sample offsets.
    LiveEventQueue liveEvents;
    std::array<LiveEvent, LiveEventQueue::capacity> liveBatch {};

    std::array<std::vector<float>, numVoices> voiceScratch;
    std::vector<float> sendScratch;                          // weighted sum of the voices' sends to return 0
    std::array<std::vector<float>, numReturns> returnScratch; // each return's mono output
    std::vector<float> dummyRight;                            // right bus when the host buffer is mono

};
}
