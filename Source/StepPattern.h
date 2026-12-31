#pragma once
#include <JuceHeader.h>
#include "StepLevel.h"
#include "PointCurve.h"
#include "ParamID.h"
#include <vector>
#include <atomic>
#include <array>

namespace RawDub
{
constexpr int numSteps = 16; // steps shown per UI page, for every voice

// One slot in StepPattern::curves, indexed directly by paramId - see
// that member's own comment for why this is a fixed std::array and not
// a std::map.
struct CurveSlot
{
    CurveSlot() = default;

    // std::atomic<bool> itself isn't movable, so this has to be spelled
    // out explicitly (same reason PointCurve needs its own move
    // constructor - see PointCurve.h) - lets std::array<CurveSlot, N>,
    // and anything embedding it (StepPattern, then StepPattern's own
    // containers like SkankPatternSlot), stay move-constructible so it
    // can live in a std::vector (AudioEngine's pattern banks need
    // reserve/emplace_back) - even though it's still not
    // copy-constructible, same tradeoff every atomic-holding type here
    // already makes.
    CurveSlot (CurveSlot&& other) noexcept
        : active (other.active.load()), curve (std::move (other.curve))
    {
    }
    CurveSlot& operator= (CurveSlot&& other) noexcept
    {
        active.store (other.active.load());
        curve = std::move (other.curve);
        return *this;
    }

    std::atomic<bool> active { false };
    PointCurve curve;
};

// Uniform per-step data for one voice: on/off, pitch, and level -
// every voice gets all three, even if its synth or the UI doesn't
// expose pitch yet. Keeps the model consistent across instruments;
// what changes per voice is how much of it gets exposed (see
// StepButton::hasPitch), and how many steps are currently active
// (4/16/32/64, user-selectable per voice) - not the shape of the data.
//
// Storage always covers maxLength steps regardless of the current
// active length, so shrinking (e.g. 64 -> 16) and growing back never
// loses step data - it's just outside the active loop meanwhile.
class StepPattern
{
public:
    static constexpr int maxLength = 64;

    explicit StepPattern (int initialActiveLength)
        : activeLength (juce::jlimit (1, maxLength, initialActiveLength)), on ((size_t) maxLength), levels ((size_t) maxLength), offsets ((size_t) maxLength),
          decayScales ((size_t) maxLength), rolls ((size_t) maxLength)
    {
        for (auto& d : decayScales)
            d.store (1.0f, std::memory_order_relaxed);
        for (auto& r : rolls)
            r.store (1, std::memory_order_relaxed);
        for (auto& l : levels)
            l.store ((int) StepLevel::Normal, std::memory_order_relaxed);
    }

    // activeLength is a std::atomic<int> (read every step by the audio
    // thread, written from the UI thread - see setActiveLength/
    // getActiveLength), which - like every atomic in this codebase -
    // isn't copy/move-constructible on its own, so this has to be
    // spelled out explicitly (same reason PointCurve/CurveSlot need
    // their own). Needed so StepPattern (and anything embedding it, like
    // SkankPatternSlot) stays move-constructible enough to live in a
    // std::vector - AudioEngine's pattern banks need reserve/emplace_back.
    StepPattern (StepPattern&& other) noexcept
        : activeLength (other.activeLength.load (std::memory_order_relaxed)),
          on (std::move (other.on)), levels (std::move (other.levels)), offsets (std::move (other.offsets)),
          decayScales (std::move (other.decayScales)), rolls (std::move (other.rolls)),
          curves (std::move (other.curves)), voiceCurves (std::move (other.voiceCurves))
    {
    }
    StepPattern& operator= (StepPattern&& other) noexcept
    {
        activeLength.store (other.activeLength.load (std::memory_order_relaxed), std::memory_order_relaxed);
        on = std::move (other.on);
        levels = std::move (other.levels);
        offsets = std::move (other.offsets);
        decayScales = std::move (other.decayScales);
        rolls = std::move (other.rolls);
        curves = std::move (other.curves);
        voiceCurves = std::move (other.voiceCurves);
        return *this;
    }

    // 1..maxLength: the audio thread takes a modulo by this value and indexes the fixed storage with the result,
    // so a value from a file or a caller can never be 0, negative or past the storage
    void setActiveLength (int newLength) { activeLength.store (juce::jlimit (1, maxLength, newLength), std::memory_order_relaxed); }
    int getActiveLength() const { return activeLength.load (std::memory_order_relaxed); }

    void toggle (int step)
    {
        auto& s = on[(size_t) step];
        bool newState = ! s.load (std::memory_order_relaxed);
        s.store (newState, std::memory_order_relaxed);
        if (newState)
            levels[(size_t) step].store ((int) StepLevel::Normal, std::memory_order_relaxed);
    }

    bool isOn (int step) const
    {
        return on[(size_t) step].load (std::memory_order_relaxed);
    }

    void setOn (int step, bool value)
    {
        on[(size_t) step].store (value, std::memory_order_relaxed);
    }

    void clearAll()
    {
        for (auto& s : on)
            s.store (false, std::memory_order_relaxed);
        for (auto& l : levels)
            l.store ((int) StepLevel::Normal, std::memory_order_relaxed);
        for (auto& o : offsets)
            o.store (0, std::memory_order_relaxed);
        for (auto& d : decayScales)
            d.store (1.0f, std::memory_order_relaxed);
        for (auto& r : rolls)
            r.store (1, std::memory_order_relaxed);
        for (auto& slot : curves)
            slot.active.store (false);
        for (auto& slot : voiceCurves)
            slot.active.store (false);
    }

    void setLevel (int step, StepLevel level)
    {
        levels[(size_t) step].store ((int) level, std::memory_order_relaxed);
    }

    StepLevel getLevel (int step) const
    {
        return (StepLevel) levels[(size_t) step].load (std::memory_order_relaxed);
    }

    // +/-36 (three octaves each way) - widened from +/-12 to allow the
    // sudden low-register drops real dub basslines use. The UI only
    // ever shows a fixed-size (24-semitone) window onto this range at
    // once and scrolls it during a drag rather than growing the window
    // itself - see StepButton::setPitchViewport and
    // project_raw_dub_song_architecture memory.
    static constexpr int maxSemitoneOffset = 36;

    void setSemitoneOffset (int step, int offset)
    {
        offsets[(size_t) step].store (juce::jlimit (-maxSemitoneOffset, maxSemitoneOffset, offset), std::memory_order_relaxed);
    }

    int getSemitoneOffset (int step) const
    {
        return offsets[(size_t) step].load (std::memory_order_relaxed);
    }

    // D3: per-step length/decay scale (1.0 = the voice's own decay or length,
    // unchanged) and roll (the step plays this many evenly spaced hits).
    static constexpr float minDecayScale = 0.25f, maxDecayScale = 4.0f;
    static constexpr std::array<int, 4> rollValues { 1, 2, 3, 4 };   // dub needs no more: a roll is a drum-roll or a triplet, not a buzz

    void setDecayScale (int step, float scale)
    {
        decayScales[(size_t) step].store (juce::jlimit (minDecayScale, maxDecayScale, scale), std::memory_order_relaxed);
    }
    float getDecayScale (int step) const { return decayScales[(size_t) step].load (std::memory_order_relaxed); }

    // snaps to the nearest allowed roll
    void setRoll (int step, int roll)
    {
        int best = 1;
        for (int r : rollValues)
            if (std::abs (r - roll) < std::abs (best - roll))
                best = r;
        rolls[(size_t) step].store (best, std::memory_order_relaxed);
    }
    int getRoll (int step) const { return rolls[(size_t) step].load (std::memory_order_relaxed); }

    // For "Make Unique" (see project_raw_dub_song_architecture memory) -
    // no notes on means nothing musically distinguishes this slot, so
    // it's safe to treat as an available fork destination even without
    // an explicit "used" flag like Global Patterns have.
    bool isEmpty() const
    {
        for (auto& s : on)
            if (s.load (std::memory_order_relaxed))
                return false;
        return true;
    }

    // Sparse, generic per-parameter curve storage - see
    // project_raw_dub_song_architecture memory, "any continuous parameter
    // can become curve-capable." Keyed by a plain int (cast from
    // whichever instrument's ParamID enum, e.g. BassParamID) rather than
    // a fixed field per parameter, so adding a new curve-capable
    // parameter never requires touching StepPattern itself. A fixed
    // std::array<CurveSlot, maxParamsPerInstrument>, NOT a std::map -
    // getOrCreateCurve/removeCurve are called from the message thread
    // (title-click handlers in MainComponent) while findCurve is read
    // from the audio thread on every step (AudioEngine::resolveParam); a
    // map's insert/erase can rebalance its tree mid-read from another
    // thread, which is undefined behaviour, not just unlikely (see
    // 2026-07-11 realtime-audio-safety fix). A fixed array indexed
    // directly by paramId never structurally mutates - "existence"
    // becomes CurveSlot::active (itself atomic), toggled in place,
    // exactly like every other cross-thread flag in this codebase.
    // Inactive slot = "flat/no curve" - falls back to the instrument's
    // base value (and section override, if active) exactly as before. A
    // slot only becomes active the moment a curve is explicitly
    // requested for that parameter on this pattern, seeded flat at the
    // value it should represent when nothing has been drawn yet (mirrors
    // PointCurve::resetToValue - "a fixed value is simply a flat curve").
    // paramId is trusted/internal here (always a real enum value cast to
    // int - see ParamID.h) - out-of-range ids from untrusted input (a
    // hand-edited project file) must be rejected by the CALLER before
    // reaching these, see ProjectIO.cpp's bounds checks; that's the
    // actual system boundary, not this class.
    bool hasCurve (int paramId) const { return slotFor (paramId).active.load(); }

    // For ProjectIO serialization - iterate every slot, skip inactive
    // ones (usually few or none are active at all).
    const std::array<CurveSlot, maxParamsPerInstrument>& getCurveSlots() const { return curves; }
    const std::array<CurveSlot, numVoiceParams>& getVoiceCurveSlots() const { return voiceCurves; }

    PointCurve* findCurve (int paramId)
    {
        auto& slot = slotFor (paramId);
        return slot.active.load() ? &slot.curve : nullptr;
    }

    const PointCurve* findCurve (int paramId) const
    {
        const auto& slot = slotFor (paramId);
        return slot.active.load() ? &slot.curve : nullptr;
    }

    PointCurve& getOrCreateCurve (int paramId, float initialNormalizedValue)
    {
        auto& slot = slotFor (paramId);
        if (! slot.active.load())
        {
            // content written BEFORE the flag that publishes it - so the
            // audio thread never observes active==true for a curve that
            // isn't fully seeded yet (see class comment above).
            slot.curve.resetToValue (initialNormalizedValue);
            slot.active.store (true);
        }
        return slot.curve;
    }

    void removeCurve (int paramId) { slotFor (paramId).active.store (false); }

    // Same musical content: length, every step, and every ACTIVE curve (an
    // inactive curve's stored points are invisible to playback and to the
    // project file, so they don't count).
    bool contentEquals (const StepPattern& other) const
    {
        if (getActiveLength() != other.getActiveLength())
            return false;
        for (size_t i = 0; i < (size_t) maxLength; ++i)
            if (on[i].load (std::memory_order_relaxed) != other.on[i].load (std::memory_order_relaxed)
                || levels[i].load (std::memory_order_relaxed) != other.levels[i].load (std::memory_order_relaxed)
                || offsets[i].load (std::memory_order_relaxed) != other.offsets[i].load (std::memory_order_relaxed)
                || decayScales[i].load (std::memory_order_relaxed) != other.decayScales[i].load (std::memory_order_relaxed)
                || rolls[i].load (std::memory_order_relaxed) != other.rolls[i].load (std::memory_order_relaxed))
                return false;
        auto curvesEqual = [] (const auto& a, const auto& b)
        {
            for (size_t i = 0; i < a.size(); ++i)
            {
                if (a[i].active.load() != b[i].active.load())
                    return false;
                if (a[i].active.load() && ! a[i].curve.contentEquals (b[i].curve))
                    return false;
            }
            return true;
        };
        return curvesEqual (curves, other.curves) && curvesEqual (voiceCurves, other.voiceCurves);
    }

    // Vectors of atomics aren't copy-assignable via a plain `=` (same
    // reason PointCurve needs an explicit move constructor - see
    // PointCurve.h), so an explicit field-by-field copy is needed here
    // too, for "Make Unique" forking one pattern's content into another.
    void copyFrom (const StepPattern& other)
    {
        activeLength.store (other.activeLength.load (std::memory_order_relaxed), std::memory_order_relaxed);
        for (size_t i = 0; i < (size_t) maxLength; ++i)
        {
            on[i].store (other.on[i].load (std::memory_order_relaxed), std::memory_order_relaxed);
            levels[i].store (other.levels[i].load (std::memory_order_relaxed), std::memory_order_relaxed);
            offsets[i].store (other.offsets[i].load (std::memory_order_relaxed), std::memory_order_relaxed);
            decayScales[i].store (other.decayScales[i].load (std::memory_order_relaxed), std::memory_order_relaxed);
            rolls[i].store (other.rolls[i].load (std::memory_order_relaxed), std::memory_order_relaxed);
        }

        for (size_t i = 0; i < curves.size(); ++i)
        {
            curves[i].active.store (other.curves[i].active.load());
            curves[i].curve.copyFrom (other.curves[i].curve);
        }
        for (size_t i = 0; i < voiceCurves.size(); ++i)
        {
            voiceCurves[i].active.store (other.voiceCurves[i].active.load());
            voiceCurves[i].curve.copyFrom (other.voiceCurves[i].curve);
        }
    }

private:
    std::atomic<int> activeLength;
    std::vector<std::atomic<bool>> on;
    std::vector<std::atomic<int>> levels;
    std::vector<std::atomic<int>> offsets;
    std::vector<std::atomic<float>> decayScales;
    std::vector<std::atomic<int>> rolls;
    // Engine-scope curves, indexed by the instrument's own ParamID enum.
    std::array<CurveSlot, maxParamsPerInstrument> curves;
    // Voice-scope curves (the sends), indexed by VoiceParamID. Separate
    // storage so an engine change can reset `curves` and leave these alone.
    // The int-id accessors above reach them through voiceParamId().
    std::array<CurveSlot, numVoiceParams> voiceCurves;

    CurveSlot& slotFor (int paramId)
    {
        return isVoiceParamId (paramId) ? voiceCurves[(size_t) (paramId - voiceParamIdBase)] : curves[(size_t) paramId];
    }
    const CurveSlot& slotFor (int paramId) const
    {
        return isVoiceParamId (paramId) ? voiceCurves[(size_t) (paramId - voiceParamIdBase)] : curves[(size_t) paramId];
    }
};
}
