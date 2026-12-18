#pragma once
#include <JuceHeader.h>
#include "AudioEngine.h"
#include <functional>
#include <vector>

namespace RawDub
{
// D10: the single edit path for user edits, on the message thread.
//
// S7a covers step data and pattern operations: toggle, level, pitch, chord
// quality, length, clear, paste, make-unique and pattern select. (Copy only
// fills the scratch clipboard, which is not project state, so it makes no
// undo step.) S7b adds parameters and mixing, S7c curves, sections and song.
//
// A GESTURE is the unit of undo: mouse-down to mouse-up on a step, or one
// whole pattern operation. beginGesture/endGesture nest and the outermost
// endGesture commits. An edit made outside any gesture opens (and closes) one
// of its own. Every edit applies to the engine immediately and through the
// same calls as before; the controller only records, for each piece of state
// the gesture touched, its value before the first touch and after the last,
// and commits ONE undo step holding both. Undo and redo restore those values.
// A gesture that ends up changing nothing is dropped.
//
// In S7 the controller writes the engine state directly. S8 will separate the
// audio copy.
class EditController
{
public:
    static constexpr int defaultMaxGestures = 100;

    explicit EditController (AudioEngine& e, int maxGestures = defaultMaxGestures)
        : engine (e), undoManager (maxGestures, 1)
    {
    }

    // Called after undo or redo changed the model, so the UI can refresh.
    std::function<void()> onModelChanged;

    void beginGesture (const juce::String& name = "Edit")
    {
        if (depth++ == 0)
        {
            gestureName = name;
            open = {};
        }
    }

    void endGesture()
    {
        jassert (depth > 0);
        if (depth <= 0 || --depth > 0)
            return;
        commit();
    }

    bool isGestureOpen() const { return depth > 0; }

    // RAII form, for one whole operation.
    struct Gesture
    {
        explicit Gesture (EditController& c, const juce::String& name = "Edit") : ctrl (c) { ctrl.beginGesture (name); }
        ~Gesture() { ctrl.endGesture(); }
        Gesture (const Gesture&) = delete;
        Gesture& operator= (const Gesture&) = delete;
        EditController& ctrl;
    };

    // ---- step data: act on the voice's CURRENT pattern ----
    void toggleStep (VoiceId v, int step)
    {
        Gesture g (*this, "Toggle step");
        touchCurrentSlot (v);
        current (v).toggle (step);
    }

    void setStepLevel (VoiceId v, int step, StepLevel level)
    {
        Gesture g (*this, "Step level");
        touchCurrentSlot (v);
        current (v).setLevel (step, level);
    }

    void setStepPitch (VoiceId v, int step, int semitones)
    {
        Gesture g (*this, "Step pitch");
        touchCurrentSlot (v);
        current (v).setSemitoneOffset (step, semitones);
    }

    void setSkankChordMinor (int step, bool minor)
    {
        Gesture g (*this, "Chord quality");
        touchCurrentSlot (VoiceId::Skank);
        engine.skankPatternSlot().setChordIsMinor (step, minor);
    }

    void setPatternLength (VoiceId v, int length)
    {
        Gesture g (*this, "Pattern length");
        touchCurrentSlot (v);
        current (v).setActiveLength (length);
    }

    // Empties the current pattern (steps, levels, pitches and curves).
    void clearPattern (VoiceId v)
    {
        Gesture g (*this, "Clear pattern");
        touchCurrentSlot (v);
        current (v).clearAll();
    }

    // ---- pattern operations ----
    void copyPattern (VoiceId v)    // clipboard only: no model change, no undo step
    {
        engine.withBank (v, [] (auto& b) { b.copyCurrentToClipboard(); });
    }

    bool hasClipboard (VoiceId v) { return engine.withBank (v, [] (auto& b) { return b.hasClipboard(); }); }

    void pastePattern (VoiceId v)
    {
        if (! hasClipboard (v))
            return;
        Gesture g (*this, "Paste pattern");
        touchCurrentSlot (v);
        engine.withBank (v, [] (auto& b) { b.pasteClipboardToCurrent(); });
    }

    // Forks the current pattern into the first free slot and selects it.
    // Returns the slot, or -1 (nothing changed) if the bank is full.
    int makeUnique (VoiceId v)
    {
        int freeSlot = engine.withBank (v, [] (auto& b) { return b.findEmptySlot(); });
        if (freeSlot < 0)
            return -1;
        Gesture g (*this, "Make unique");
        touchSlot (v, freeSlot);
        touchIndex (v);
        touchGlobal();
        switch (v)
        {
            case VoiceId::Kick:  return engine.makeKickPatternUnique();
            case VoiceId::Bass:  return engine.makeBassPatternUnique();
            case VoiceId::Skank: return engine.makeSkankPatternUnique();
            case VoiceId::Snare: return engine.makeSnarePatternUnique();
            case VoiceId::HiHat: return engine.makeHiHatPatternUnique();
            case VoiceId::Perc:  return engine.makePercPatternUnique();
            case VoiceId::Lead:  return engine.makeLeadPatternUnique();
        }
        return -1;
    }

    void selectPattern (VoiceId v, int index)
    {
        Gesture g (*this, "Select pattern");
        touchIndex (v);
        engine.withBank (v, [index] (auto& b) { b.setCurrentIndex (index); });
    }

    // read access for the UI (e.g. the pitch drag reads the step it is moving)
    const StepPattern& currentSteps (VoiceId v) { return current (v); }

    // ---- history ----
    bool canUndo() const { return depth == 0 && undoManager.canUndo(); }
    bool canRedo() const { return depth == 0 && undoManager.canRedo(); }

    // Both refuse while a gesture is open (the mouse is still down).
    bool undo() { return step (true); }
    bool redo() { return step (false); }

    void clearHistory() { undoManager.clearUndoHistory(); }
    int getNumUndoSteps() const { return undoManager.getUndoDescriptions().size(); }
    int getNumRedoSteps() const { return undoManager.getRedoDescriptions().size(); }

private:
    struct SlotRecord
    {
        SlotRecord (VoiceId v, int s) : voice (v), slot (s), before (StepPattern::maxLength), after (StepPattern::maxLength) {}
        VoiceId voice;
        int slot;
        SkankPatternSlot before, after;    // a Skank slot holds any voice's step data
    };
    struct IndexRecord  { VoiceId voice; int before = 0, after = 0; };
    struct GlobalRecord
    {
        int slot = 0;
        bool usedBefore = false, usedAfter = false;
        std::array<int, numVoices> indexBefore {}, indexAfter {};
    };
    struct Record
    {
        std::vector<SlotRecord> slots;
        std::vector<IndexRecord> indices;
        std::vector<GlobalRecord> globals;
        bool empty() const { return slots.empty() && indices.empty() && globals.empty(); }
    };

    class Action : public juce::UndoableAction
    {
    public:
        Action (EditController& c, Record&& r) : ctrl (c), record (std::move (r)) {}
        // The edit is already in the engine when the gesture commits, so the
        // first perform() has nothing to do. Redo is a later perform().
        bool perform() override { if (first) { first = false; return true; } ctrl.restore (record, true); return true; }
        bool undo() override { ctrl.restore (record, false); return true; }
        int getSizeInUnits() override { return 1; }   // so the bound counts gestures (JUCE's default is 10)
    private:
        EditController& ctrl;
        Record record;
        bool first = true;
    };

    // ---- snapshots (the Skank slot type is the universal container) ----
    static void toSnapshot (SkankPatternSlot& snap, const StepPattern& s)       { snap.steps.copyFrom (s); }
    static void toSnapshot (SkankPatternSlot& snap, const SkankPatternSlot& s)  { snap.copyFrom (s); }
    static void fromSnapshot (StepPattern& s, const SkankPatternSlot& snap)     { s.copyFrom (snap.steps); }
    static void fromSnapshot (SkankPatternSlot& s, const SkankPatternSlot& snap) { s.copyFrom (snap); }

    static bool sameSlot (const SkankPatternSlot& a, const SkankPatternSlot& b)
    {
        if (! a.steps.contentEquals (b.steps))
            return false;
        for (int i = 0; i < StepPattern::maxLength; ++i)
            if (a.getChordIsMinor (i) != b.getChordIsMinor (i))
                return false;
        return true;
    }

    void snapshotSlot (VoiceId v, int slot, SkankPatternSlot& into)
    {
        engine.withBank (v, [&] (auto& b) { toSnapshot (into, b[(size_t) slot]); });
    }
    void restoreSlot (VoiceId v, int slot, const SkankPatternSlot& from)
    {
        engine.withBank (v, [&] (auto& b) { fromSnapshot (b[(size_t) slot], from); });
    }

    StepPattern& current (VoiceId v)
    {
        return engine.withBank (v, [] (auto& b) -> StepPattern& { return stepsOf (b.current()); });
    }

    // ---- first-touch capture of "before" ----
    void touchSlot (VoiceId v, int slot)
    {
        for (auto& r : open.slots)
            if (r.voice == v && r.slot == slot)
                return;
        open.slots.emplace_back (v, slot);
        snapshotSlot (v, slot, open.slots.back().before);
    }
    void touchCurrentSlot (VoiceId v)
    {
        touchSlot (v, engine.withBank (v, [] (auto& b) { return b.getCurrentIndex(); }));
    }
    void touchIndex (VoiceId v)
    {
        for (auto& r : open.indices)
            if (r.voice == v)
                return;
        open.indices.push_back ({ v, engine.withBank (v, [] (auto& b) { return b.getCurrentIndex(); }), 0 });
    }
    void touchGlobal()
    {
        const int slot = engine.getCurrentGlobalPatternSlot();
        for (auto& r : open.globals)
            if (r.slot == slot)
                return;
        GlobalRecord r;
        r.slot = slot;
        r.usedBefore = engine.globalPatterns[(size_t) slot].used;
        r.indexBefore = engine.globalPatterns[(size_t) slot].patternIndex;
        open.globals.push_back (r);
    }

    // ---- commit and restore ----
    void commit()
    {
        Record done = std::move (open);
        open = {};

        // capture "after", drop what ended up unchanged
        std::vector<SlotRecord> slots;
        for (auto& r : done.slots)
        {
            snapshotSlot (r.voice, r.slot, r.after);
            if (! sameSlot (r.before, r.after))
                slots.push_back (std::move (r));
        }
        done.slots = std::move (slots);

        std::vector<IndexRecord> indices;
        for (auto& r : done.indices)
        {
            r.after = engine.withBank (r.voice, [] (auto& b) { return b.getCurrentIndex(); });
            if (r.after != r.before)
                indices.push_back (r);
        }
        done.indices = std::move (indices);

        std::vector<GlobalRecord> globals;
        for (auto& r : done.globals)
        {
            r.usedAfter = engine.globalPatterns[(size_t) r.slot].used;
            r.indexAfter = engine.globalPatterns[(size_t) r.slot].patternIndex;
            if (r.usedAfter != r.usedBefore || r.indexAfter != r.indexBefore)
                globals.push_back (r);
        }
        done.globals = std::move (globals);

        if (done.empty())
            return;

        undoManager.beginNewTransaction (gestureName);
        undoManager.perform (new Action (*this, std::move (done)));
    }

    void restore (const Record& r, bool toAfter)
    {
        for (auto& s : r.slots)
            restoreSlot (s.voice, s.slot, toAfter ? s.after : s.before);
        for (auto& i : r.indices)
            engine.withBank (i.voice, [&] (auto& b) { b.setCurrentIndex (toAfter ? i.after : i.before); });
        for (auto& g : r.globals)
        {
            auto& gp = engine.globalPatterns[(size_t) g.slot];
            gp.used = toAfter ? g.usedAfter : g.usedBefore;
            gp.patternIndex = toAfter ? g.indexAfter : g.indexBefore;
        }
    }

    bool step (bool isUndo)
    {
        if (depth > 0)
            return false;
        bool ok = isUndo ? undoManager.undo() : undoManager.redo();
        if (ok && onModelChanged)
            onModelChanged();
        return ok;
    }

    AudioEngine& engine;
    juce::UndoManager undoManager;
    int depth = 0;
    juce::String gestureName;
    Record open;
};
}
