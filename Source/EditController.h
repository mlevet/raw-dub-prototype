#pragma once
#include <JuceHeader.h>
#include "AudioEngine.h"
#include "InstrumentPreset.h"
#include <functional>
#include <vector>

namespace RawDub
{
// D10: the single edit path for user edits, on the message thread.
//
// S7a covers step data and pattern operations: toggle, level, pitch, chord
// quality, length, clear, paste, make-unique and pattern select. (Copy only
// fills the scratch clipboard, which is not project state, so it makes no
// undo step.) S7b adds parameters and mixing: every knob, engine/mode choice
// and toggle (any std::atomic cell), presets, volume, mute, sends and the
// delay settings. S7c adds curves, section overrides, sections and song.
// Not undoable by decision: tempo and transport.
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

    // ---- parameters and mixing (S7b) ----
    // Any atomic cell of project state: knob, send, volume, engine choice,
    // mode, toggle. Call it for every change of a drag; the whole drag is one
    // step when the UI wraps it in a gesture (slider drag start / end).
    template <typename T>
    void setValue (std::atomic<T>& cell, typename std::atomic<T>::value_type value)
    {
        Gesture g (*this, "Parameter");
        std::atomic<T>* p = &cell;
        touchCell (p, (double) cell.load(), [p] (double d) { p->store ((T) d); });
        cell.store (value);
        noteAfter (p, (double) value);
    }

    // Mute goes through the live-event queue like a manual mute always did
    // (it lands at the next block); undo queues the previous state the same way.
    void setMuted (VoiceId v, bool muted)
    {
        Gesture g (*this, "Mute");
        auto* key = &engine.mix[(size_t) v].mute;
        touchCell (key, key->load() ? 1.0 : 0.0, [this, v] (double d) { engine.setMuted (v, d != 0.0); });
        engine.setMuted (v, muted);
        noteAfter (key, muted ? 1.0 : 0.0);
    }

    // Delay lane length (the delay lane is curves plus a length, no steps).
    void setDelayLength (int length)
    {
        Gesture g (*this, "Delay length");
        auto* e = &engine;
        touchCell (&engine.delayPattern, (double) engine.delayPattern.getActiveLength(),
                   [e] (double d) { e->delayPattern.setActiveLength ((int) d); });
        engine.delayPattern.setActiveLength (length);
        noteAfter (&engine.delayPattern, (double) length);
    }

    // A preset is one gesture over every cell it writes.
    template <typename Synth>
    void applyPreset (Synth& synth, const InstrumentPreset& preset)
    {
        Gesture g (*this, juce::String ("Preset ") + preset.name);
        RawDub::applyPreset (synth, preset, [this] (auto& cell, auto value) { setValue (cell, value); });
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
    // A parameter cell: how to put a value back, the value before the first
    // touch in the gesture and the last value written.
    struct CellRecord
    {
        const void* key;
        std::function<void (double)> apply;
        double before, after;
    };
    struct Record
    {
        std::vector<CellRecord> cells;
        std::vector<SlotRecord> slots;
        std::vector<IndexRecord> indices;
        std::vector<GlobalRecord> globals;
        bool empty() const { return cells.empty() && slots.empty() && indices.empty() && globals.empty(); }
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
    void touchCell (const void* key, double before, std::function<void (double)> apply)
    {
        for (auto& c : open.cells)
            if (c.key == key)
                return;
        open.cells.push_back ({ key, std::move (apply), before, before });
    }
    void noteAfter (const void* key, double after)
    {
        for (auto& c : open.cells)
            if (c.key == key)
                c.after = after;
    }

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
        std::vector<CellRecord> cells;
        for (auto& c : done.cells)
            if (c.after != c.before)
                cells.push_back (std::move (c));
        done.cells = std::move (cells);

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
        for (auto& c : r.cells)
            c.apply (toAfter ? c.after : c.before);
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
