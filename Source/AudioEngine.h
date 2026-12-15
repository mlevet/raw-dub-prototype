#pragma once
#include <JuceHeader.h>
#include "KickSynth.h"
#include "BassSynth.h"
#include "SkankSynth.h"
#include "SnareSynth.h"
#include "HiHatSynth.h"
#include "PercSynth.h"
#include "LeadSynth.h"
#include "DubDelay.h"
#include "ParamID.h"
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

    void requestManualKickTrigger() { manualKickTriggerRequested.store (true); }
    void requestManualBassTrigger() { manualBassTriggerRequested.store (true); }
    void requestManualSkankTrigger() { manualSkankTriggerRequested.store (true); }
    void requestManualSnareTrigger() { manualSnareTriggerRequested.store (true); }
    void requestManualHiHatTrigger() { manualHiHatTriggerRequested.store (true); }
    void requestManualPercTrigger() { manualPercTriggerRequested.store (true); }
    void requestManualLeadTrigger() { manualLeadTriggerRequested.store (true); }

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
    int getCurrentKickStep() const { return globalStepAtomic.load() % kickPattern().getActiveLength(); }
    int getCurrentBassStep() const { return globalStepAtomic.load() % bassPattern().getActiveLength(); }
    int getCurrentSkankStep() const { return globalStepAtomic.load() % skankPattern().getActiveLength(); }
    int getCurrentSnareStep() const { return globalStepAtomic.load() % snarePattern().getActiveLength(); }
    int getCurrentHiHatStep() const { return globalStepAtomic.load() % hihatPattern().getActiveLength(); }
    int getCurrentPercStep() const { return globalStepAtomic.load() % percPattern().getActiveLength(); }
    int getCurrentLeadStep() const { return globalStepAtomic.load() % leadPattern().getActiveLength(); }
    // Delay isn't triggered like an instrument, but delayPattern still
    // has its own Length and position within it, driven by the same
    // global step counter - see delayPattern's comment.
    int getCurrentDelayStep() const { return globalStepAtomic.load() % delayPattern.getActiveLength(); }

    // every sample loaded by any instrument - see SampleStore (Sampler.h)
    SampleStore samples;

    KickSynth kick;
    BassSynth bass;
    SkankSynth skank;
    SnareSynth snare;
    HiHatSynth hihat;
    // tuned percussion voice (Resonator.h) - SOUND_PLAN.txt Phase 6
    PercSynth perc;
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

    std::vector<StepPattern> kickBank;
    std::vector<StepPattern> bassBank;
    std::vector<SkankPatternSlot> skankBank;
    std::vector<StepPattern> snareBank;
    std::vector<StepPattern> hihatBank;
    std::vector<StepPattern> percBank;
    std::vector<StepPattern> leadBank;

    int getCurrentKickPatternIndex() const { return currentKickIndex.load(); }
    int getCurrentBassPatternIndex() const { return currentBassIndex.load(); }
    int getCurrentSkankPatternIndex() const { return currentSkankIndex.load(); }
    int getCurrentSnarePatternIndex() const { return currentSnareIndex.load(); }
    int getCurrentHiHatPatternIndex() const { return currentHiHatIndex.load(); }
    int getCurrentPercPatternIndex() const { return currentPercIndex.load(); }
    int getCurrentLeadPatternIndex() const { return currentLeadIndex.load(); }
    void setCurrentKickPatternIndex (int index) { currentKickIndex.store (juce::jlimit (0, bankSize - 1, index)); }
    void setCurrentBassPatternIndex (int index) { currentBassIndex.store (juce::jlimit (0, bankSize - 1, index)); }
    void setCurrentSkankPatternIndex (int index) { currentSkankIndex.store (juce::jlimit (0, bankSize - 1, index)); }
    void setCurrentSnarePatternIndex (int index) { currentSnareIndex.store (juce::jlimit (0, bankSize - 1, index)); }
    void setCurrentHiHatPatternIndex (int index) { currentHiHatIndex.store (juce::jlimit (0, bankSize - 1, index)); }
    void setCurrentPercPatternIndex (int index) { currentPercIndex.store (juce::jlimit (0, bankSize - 1, index)); }
    void setCurrentLeadPatternIndex (int index) { currentLeadIndex.store (juce::jlimit (0, bankSize - 1, index)); }

    // Always refers to whichever bank slot is currently selected - the
    // "live" pattern being edited/played, same mental model as before
    // pattern banks existed, just now backed by a bank instead of a
    // single instance. currentXIndex is atomic: selected from the UI
    // thread, read every step from the audio thread.
    StepPattern& kickPattern() { return kickBank[(size_t) currentKickIndex.load()]; }
    const StepPattern& kickPattern() const { return kickBank[(size_t) currentKickIndex.load()]; }
    StepPattern& bassPattern() { return bassBank[(size_t) currentBassIndex.load()]; }
    const StepPattern& bassPattern() const { return bassBank[(size_t) currentBassIndex.load()]; }
    StepPattern& skankPattern() { return skankBank[(size_t) currentSkankIndex.load()].steps; }
    const StepPattern& skankPattern() const { return skankBank[(size_t) currentSkankIndex.load()].steps; }
    // SawMix is a fully generic curve-capable param now, like every
    // other one - its curve lives in skankPattern().curves (keyed by
    // SkankParamID::SawMix), resolved via the standard resolveParam
    // (curve > override > base) exactly like Tune/Decay/Drive - see
    // advanceStep(). No dedicated accessor needed any more; the old
    // SkankPatternSlot::sawMixCurve field only still exists as a
    // one-time migration source for pre-existing saves (see
    // ProjectIO::load).
    SkankPatternSlot& skankPatternSlot() { return skankBank[(size_t) currentSkankIndex.load()]; }
    const SkankPatternSlot& skankPatternSlot() const { return skankBank[(size_t) currentSkankIndex.load()]; }
    StepPattern& snarePattern() { return snareBank[(size_t) currentSnareIndex.load()]; }
    const StepPattern& snarePattern() const { return snareBank[(size_t) currentSnareIndex.load()]; }
    StepPattern& hihatPattern() { return hihatBank[(size_t) currentHiHatIndex.load()]; }
    const StepPattern& hihatPattern() const { return hihatBank[(size_t) currentHiHatIndex.load()]; }
    StepPattern& percPattern() { return percBank[(size_t) currentPercIndex.load()]; }
    const StepPattern& percPattern() const { return percBank[(size_t) currentPercIndex.load()]; }
    StepPattern& leadPattern() { return leadBank[(size_t) currentLeadIndex.load()]; }
    const StepPattern& leadPattern() const { return leadBank[(size_t) currentLeadIndex.load()]; }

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
    using OverrideSlots = std::array<ParamOverride, maxParamsPerInstrument>;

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
    static void clearOverrides (OverrideSlots& m) { for (auto& ov : m) resetOverrideSlot (ov); }
    // ParamOverride can't be copy-assigned via `=` (atomics aren't
    // copyable) - field-by-field, same reasoning as PointCurve::copyFrom.
    // Used by copySectionVoicingOverrides ("Duplicate" must carry every
    // section override along, not silently drop back to base). Copies
    // every slot unconditionally (touched or not) - simpler than
    // branching, and correct either way since an untouched slot is
    // already at its default on both sides.
    static void copyOverrideMap (OverrideSlots& dst, const OverrideSlots& src)
    {
        for (size_t i = 0; i < dst.size(); ++i)
        {
            dst[i].everTouched.store (src[i].everTouched.load());
            dst[i].active.store (src[i].active.load());
            dst[i].value.store (src[i].value.load());
            dst[i].hasCurve.store (src[i].hasCurve.load());
            dst[i].curve.copyFrom (src[i].curve);
        }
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
        int kickIndex = 0;
        int bassIndex = 0;
        int skankIndex = 0;
        int snareIndex = 0;
        int hihatIndex = 0;
        int percIndex = 0;
        int leadIndex = 0;
        OverrideSlots bassOverrides;
        OverrideSlots kickOverrides;
        OverrideSlots skankOverrides;
        OverrideSlots snareOverrides;
        OverrideSlots hihatOverrides;
        OverrideSlots percOverrides;
        OverrideSlots leadOverrides;
        // Delay has no per-Global-Pattern index (its curve isn't
        // "recalled" like an instrument pattern is - see delayPattern's
        // comment), but its section OVERRIDE still varies per Global
        // Pattern exactly like every other instrument's, e.g. "this
        // breakdown section wants Feedback pinned higher."
        OverrideSlots delayOverrides;

        void reset()
        {
            used = false;
            kickIndex = bassIndex = skankIndex = snareIndex = hihatIndex = percIndex = leadIndex = 0;
            clearOverrides (bassOverrides);
            clearOverrides (kickOverrides);
            clearOverrides (skankOverrides);
            clearOverrides (snareOverrides);
            clearOverrides (hihatOverrides);
            clearOverrides (percOverrides);
            clearOverrides (leadOverrides);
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
        gp.kickIndex = getCurrentKickPatternIndex();
        gp.bassIndex = getCurrentBassPatternIndex();
        gp.skankIndex = getCurrentSkankPatternIndex();
        gp.snareIndex = getCurrentSnarePatternIndex();
        gp.hihatIndex = getCurrentHiHatPatternIndex();
        gp.percIndex = getCurrentPercPatternIndex();
        gp.leadIndex = getCurrentLeadPatternIndex();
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
        copyOverrideMap (dst.bassOverrides, src.bassOverrides);
        copyOverrideMap (dst.kickOverrides, src.kickOverrides);
        copyOverrideMap (dst.skankOverrides, src.skankOverrides);
        copyOverrideMap (dst.snareOverrides, src.snareOverrides);
        copyOverrideMap (dst.hihatOverrides, src.hihatOverrides);
        copyOverrideMap (dst.percOverrides, src.percOverrides);
        copyOverrideMap (dst.leadOverrides, src.leadOverrides);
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

        setCurrentKickPatternIndex (gp.kickIndex);
        setCurrentBassPatternIndex (gp.bassIndex);
        setCurrentSkankPatternIndex (gp.skankIndex);
        setCurrentSnarePatternIndex (gp.snareIndex);
        setCurrentHiHatPatternIndex (gp.hihatIndex);
        setCurrentPercPatternIndex (gp.percIndex);
        setCurrentLeadPatternIndex (gp.leadIndex);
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
    std::vector<int> globalPatternsReferencingKick (int kickIndex) const
    {
        std::vector<int> result;
        for (int i = 0; i < globalPatternBankSize; ++i)
            if (globalPatterns[(size_t) i].used && globalPatterns[(size_t) i].kickIndex == kickIndex)
                result.push_back (i + 1);
        return result;
    }
    std::vector<int> globalPatternsReferencingBass (int bassIndex) const
    {
        std::vector<int> result;
        for (int i = 0; i < globalPatternBankSize; ++i)
            if (globalPatterns[(size_t) i].used && globalPatterns[(size_t) i].bassIndex == bassIndex)
                result.push_back (i + 1);
        return result;
    }
    std::vector<int> globalPatternsReferencingSkank (int skankIndex) const
    {
        std::vector<int> result;
        for (int i = 0; i < globalPatternBankSize; ++i)
            if (globalPatterns[(size_t) i].used && globalPatterns[(size_t) i].skankIndex == skankIndex)
                result.push_back (i + 1);
        return result;
    }
    std::vector<int> globalPatternsReferencingSnare (int snareIndex) const
    {
        std::vector<int> result;
        for (int i = 0; i < globalPatternBankSize; ++i)
            if (globalPatterns[(size_t) i].used && globalPatterns[(size_t) i].snareIndex == snareIndex)
                result.push_back (i + 1);
        return result;
    }
    std::vector<int> globalPatternsReferencingHiHat (int hihatIndex) const
    {
        std::vector<int> result;
        for (int i = 0; i < globalPatternBankSize; ++i)
            if (globalPatterns[(size_t) i].used && globalPatterns[(size_t) i].hihatIndex == hihatIndex)
                result.push_back (i + 1);
        return result;
    }
    std::vector<int> globalPatternsReferencingLead (int leadIndex) const
    {
        std::vector<int> result;
        for (int i = 0; i < globalPatternBankSize; ++i)
            if (globalPatterns[(size_t) i].used && globalPatterns[(size_t) i].leadIndex == leadIndex)
                result.push_back (i + 1);
        return result;
    }
    std::vector<int> globalPatternsReferencingPerc (int percIndex) const
    {
        std::vector<int> result;
        for (int i = 0; i < globalPatternBankSize; ++i)
            if (globalPatterns[(size_t) i].used && globalPatterns[(size_t) i].percIndex == percIndex)
                result.push_back (i + 1);
        return result;
    }

    // Finds a bank slot with no notes on - safe to treat as an available
    // fork destination, since instrument pattern banks (unlike Global
    // Patterns) have no explicit "used" flag of their own to check instead.
    int findEmptyKickPatternSlot() const
    {
        for (int i = 0; i < bankSize; ++i)
            if (kickBank[(size_t) i].isEmpty())
                return i;
        return -1;
    }
    int findEmptyBassPatternSlot() const
    {
        for (int i = 0; i < bankSize; ++i)
            if (bassBank[(size_t) i].isEmpty())
                return i;
        return -1;
    }
    int findEmptySkankPatternSlot() const
    {
        for (int i = 0; i < bankSize; ++i)
            if (skankBank[(size_t) i].isEmpty())
                return i;
        return -1;
    }
    int findEmptySnarePatternSlot() const
    {
        for (int i = 0; i < bankSize; ++i)
            if (snareBank[(size_t) i].isEmpty())
                return i;
        return -1;
    }
    int findEmptyHiHatPatternSlot() const
    {
        for (int i = 0; i < bankSize; ++i)
            if (hihatBank[(size_t) i].isEmpty())
                return i;
        return -1;
    }
    int findEmptyLeadPatternSlot() const
    {
        for (int i = 0; i < bankSize; ++i)
            if (leadBank[(size_t) i].isEmpty())
                return i;
        return -1;
    }
    int findEmptyPercPatternSlot() const
    {
        for (int i = 0; i < bankSize; ++i)
            if (percBank[(size_t) i].isEmpty())
                return i;
        return -1;
    }

    // Forks the CURRENT pattern into a free bank slot and rewires only
    // the current Global Pattern to it - other Global Patterns that
    // shared the old slot keep pointing at it, untouched. Returns the
    // new slot index (0-indexed), or -1 if the bank is full.
    int makeKickPatternUnique()
    {
        int currentIdx = getCurrentKickPatternIndex();
        int freeSlot = findEmptyKickPatternSlot();
        if (freeSlot < 0)
            return -1;

        kickBank[(size_t) freeSlot].copyFrom (kickBank[(size_t) currentIdx]);
        setCurrentKickPatternIndex (freeSlot);
        saveCurrentAsGlobalPattern (getCurrentGlobalPatternSlot());
        return freeSlot;
    }
    int makeBassPatternUnique()
    {
        int currentIdx = getCurrentBassPatternIndex();
        int freeSlot = findEmptyBassPatternSlot();
        if (freeSlot < 0)
            return -1;

        bassBank[(size_t) freeSlot].copyFrom (bassBank[(size_t) currentIdx]);
        setCurrentBassPatternIndex (freeSlot);
        saveCurrentAsGlobalPattern (getCurrentGlobalPatternSlot());
        return freeSlot;
    }
    int makeSkankPatternUnique()
    {
        int currentIdx = getCurrentSkankPatternIndex();
        int freeSlot = findEmptySkankPatternSlot();
        if (freeSlot < 0)
            return -1;

        skankBank[(size_t) freeSlot].copyFrom (skankBank[(size_t) currentIdx]);
        setCurrentSkankPatternIndex (freeSlot);
        saveCurrentAsGlobalPattern (getCurrentGlobalPatternSlot());
        return freeSlot;
    }
    int makeSnarePatternUnique()
    {
        int currentIdx = getCurrentSnarePatternIndex();
        int freeSlot = findEmptySnarePatternSlot();
        if (freeSlot < 0)
            return -1;

        snareBank[(size_t) freeSlot].copyFrom (snareBank[(size_t) currentIdx]);
        setCurrentSnarePatternIndex (freeSlot);
        saveCurrentAsGlobalPattern (getCurrentGlobalPatternSlot());
        return freeSlot;
    }
    int makeLeadPatternUnique()
    {
        int currentIdx = getCurrentLeadPatternIndex();
        int freeSlot = findEmptyLeadPatternSlot();
        if (freeSlot < 0)
            return -1;

        leadBank[(size_t) freeSlot].copyFrom (leadBank[(size_t) currentIdx]);
        setCurrentLeadPatternIndex (freeSlot);
        saveCurrentAsGlobalPattern (getCurrentGlobalPatternSlot());
        return freeSlot;
    }
    int makePercPatternUnique()
    {
        int currentIdx = getCurrentPercPatternIndex();
        int freeSlot = findEmptyPercPatternSlot();
        if (freeSlot < 0)
            return -1;

        percBank[(size_t) freeSlot].copyFrom (percBank[(size_t) currentIdx]);
        setCurrentPercPatternIndex (freeSlot);
        saveCurrentAsGlobalPattern (getCurrentGlobalPatternSlot());
        return freeSlot;
    }
    int makeHiHatPatternUnique()
    {
        int currentIdx = getCurrentHiHatPatternIndex();
        int freeSlot = findEmptyHiHatPatternSlot();
        if (freeSlot < 0)
            return -1;

        hihatBank[(size_t) freeSlot].copyFrom (hihatBank[(size_t) currentIdx]);
        setCurrentHiHatPatternIndex (freeSlot);
        saveCurrentAsGlobalPattern (getCurrentGlobalPatternSlot());
        return freeSlot;
    }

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
    void copyCurrentKickPattern() { kickClipboard.copyFrom (kickPattern()); kickClipboardHasContent = true; }
    void copyCurrentBassPattern() { bassClipboard.copyFrom (bassPattern()); bassClipboardHasContent = true; }
    void copyCurrentSkankPattern() { skankClipboard.copyFrom (skankPatternSlot()); skankClipboardHasContent = true; }
    void copyCurrentSnarePattern() { snareClipboard.copyFrom (snarePattern()); snareClipboardHasContent = true; }
    void copyCurrentHiHatPattern() { hihatClipboard.copyFrom (hihatPattern()); hihatClipboardHasContent = true; }
    void copyCurrentPercPattern() { percClipboard.copyFrom (percPattern()); percClipboardHasContent = true; }
    void copyCurrentLeadPattern() { leadClipboard.copyFrom (leadPattern()); leadClipboardHasContent = true; }

    bool hasKickClipboard() const { return kickClipboardHasContent; }
    bool hasBassClipboard() const { return bassClipboardHasContent; }
    bool hasSkankClipboard() const { return skankClipboardHasContent; }
    bool hasSnareClipboard() const { return snareClipboardHasContent; }
    bool hasHiHatClipboard() const { return hihatClipboardHasContent; }
    bool hasPercClipboard() const { return percClipboardHasContent; }
    bool hasLeadClipboard() const { return leadClipboardHasContent; }

    // No-ops if nothing has been copied yet for this instrument - see
    // hasXClipboard above, checked by the UI to grey out Paste until
    // then rather than silently pasting an empty pattern.
    void pasteToCurrentKickPattern()  { if (kickClipboardHasContent)  kickPattern().copyFrom (kickClipboard); }
    void pasteToCurrentBassPattern()  { if (bassClipboardHasContent)  bassPattern().copyFrom (bassClipboard); }
    void pasteToCurrentSkankPattern() { if (skankClipboardHasContent) skankPatternSlot().copyFrom (skankClipboard); }
    void pasteToCurrentSnarePattern() { if (snareClipboardHasContent) snarePattern().copyFrom (snareClipboard); }
    void pasteToCurrentHiHatPattern() { if (hihatClipboardHasContent) hihatPattern().copyFrom (hihatClipboard); }
    void pasteToCurrentPercPattern() { if (percClipboardHasContent) percPattern().copyFrom (percClipboard); }
    void pasteToCurrentLeadPattern() { if (leadClipboardHasContent) leadPattern().copyFrom (leadClipboard); }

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

    // Copy/Paste clipboards - see the public methods above. Sized the
    // same as a normal bank slot; content is meaningless until
    // xClipboardHasContent is true (mirrors PointCurve/StepPattern's own
    // "flat/empty is a valid default, not a special case" convention).
    StepPattern kickClipboard { numSteps };
    StepPattern bassClipboard { StepPattern::maxLength };
    SkankPatternSlot skankClipboard { StepPattern::maxLength };
    StepPattern snareClipboard { numSteps };
    StepPattern hihatClipboard { numSteps };
    StepPattern percClipboard { numSteps };
    StepPattern leadClipboard { StepPattern::maxLength };
    bool kickClipboardHasContent = false;
    bool bassClipboardHasContent = false;
    bool skankClipboardHasContent = false;
    bool snareClipboardHasContent = false;
    bool hihatClipboardHasContent = false;
    bool percClipboardHasContent = false;
    bool leadClipboardHasContent = false;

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

    void advanceStep();
    void resolveDelaySends();
    void resolveDelayParams (float& feedbackOut, float& toneOut, float& driveOut, float& wetOut);
    double samplesPerStep() const;
    // Renders Kick/Bass/Skank/Snare/HiHat into their own scratch buffers, sums them
    // into out (the dry mix, unchanged from before), builds the
    // separately-weighted DelaySend sum, and feeds that to delay.process
    // - shared by both renderNextBlock call sites (the chunked "playing"
    // loop and the "stopped but letting a manual hit ring out" branch).
    void renderInstrumentsAndDelay (float* out, int numSamples);

    std::atomic<int> currentKickIndex { 0 };
    std::atomic<int> currentBassIndex { 0 };
    std::atomic<int> currentSkankIndex { 0 };
    std::atomic<int> currentSnareIndex { 0 };
    std::atomic<int> currentHiHatIndex { 0 };
    std::atomic<int> currentPercIndex { 0 };
    std::atomic<int> currentLeadIndex { 0 };
    std::atomic<int> currentGlobalPatternSlot { 0 }; // always valid, defaults to Pattern 1

    double sampleRate = 44100.0;
    std::atomic<double> tempoBpm { 120.0 };
    std::atomic<bool> playing { false };
    std::atomic<TransportCmd> pendingCommand { TransportCmd::None };
    std::atomic<bool> manualKickTriggerRequested { false };
    std::atomic<bool> manualBassTriggerRequested { false };
    std::atomic<bool> manualSkankTriggerRequested { false };
    std::atomic<bool> manualSnareTriggerRequested { false };
    std::atomic<bool> manualHiHatTriggerRequested { false };
    std::atomic<bool> manualPercTriggerRequested { false };
    std::atomic<bool> manualLeadTriggerRequested { false };

    // audio-thread-only transport state (mutated exclusively while
    // processing pendingCommand inside renderNextBlock)
    double samplePositionInStep = 0.0;
    int globalStep = 0;
    std::atomic<int> globalStepAtomic { 0 };

    // Scratch buffers for DubDelay's send - each instrument renders into
    // its OWN buffer first (instead of straight into the shared mix) so
    // AudioEngine can build a separately-weighted send sum
    // (kickOut*kickSend + bassOut*bassSend + skankOut*skankSend) without
    // that weighting leaking into the dry mix itself. Resized lazily in
    // renderNextBlock to whatever numSamples turns out to be, rather
    // than assumed from prepare()'s blockSize - JUCE doesn't guarantee
    // every callback matches the size it announced up front.
    std::vector<float> kickScratch, bassScratch, skankScratch, snareScratch, hihatScratch, percScratch, leadScratch, sendScratch;

public:
    // Delay Send, resolved fresh every STEP (not just on-steps, not
    // snapshotted per-note - a continuous mix-routing scalar, same
    // granularity Volume already has) via curve/override/base, same as
    // every other param - see ParamID.h's comment on why this works
    // without touching any synth's trigger()/renderAdd(). Written by
    // advanceStep() (audio thread only), read by renderInstrumentsAndDelay
    // (also audio thread) - atomic only for the same reasoning every
    // other cross-callback-boundary value here uses, not genuine cross-
    // thread sharing.
    std::atomic<float> resolvedKickSend { 0.0f };
    std::atomic<float> resolvedBassSend { 0.0f };
    std::atomic<float> resolvedSkankSend { 0.0f };
    std::atomic<float> resolvedSnareSend { 0.0f };
    std::atomic<float> resolvedHihatSend { 0.0f };
    std::atomic<float> resolvedPercSend { 0.0f };
    std::atomic<float> resolvedLeadSend { 0.0f };
};
}
