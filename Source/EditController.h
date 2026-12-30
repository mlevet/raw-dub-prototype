#pragma once
#include <JuceHeader.h>
#include "AudioEngine.h"
#include "InstrumentPreset.h"
#include "DrumCatalogue.h"
#include <functional>
#include <memory>
#include <optional>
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
// delay settings. S7c adds DRAW and arrangement: curve edits (pattern and
// section-override curves, one gesture per drag), section overrides, section
// save / recall / duplicate / clear and song edits.
// Not undoable by decision: tempo, transport and sample loading.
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
        engine.publishPattern (v);
    }

    void setStepLevel (VoiceId v, int step, StepLevel level)
    {
        Gesture g (*this, "Step level");
        touchCurrentSlot (v);
        current (v).setLevel (step, level);
        engine.publishPattern (v);
    }

    // Sets a step on or off (the DRUMS board's sweep gesture). Turning a step on gives it the Normal level, as toggleStep does.
    void setStepOn (VoiceId v, int step, bool on)
    {
        if (current (v).isOn (step) == on)
            return;
        Gesture g (*this, "Step on/off");
        touchCurrentSlot (v);
        if (on)
            current (v).setLevel (step, StepLevel::Normal);
        current (v).setOn (step, on);
        engine.publishPattern (v);
    }

    // ---- drum voices of the project (Phase C) ----
    // A new voice takes the lowest free slot (so its key and its choke priority never move), starts from the
    // defaults of its engine, and gets a name made once from the engine's name. Returns the voice or false.
    bool addDrumVoice (DrumEngine kind, VoiceId& added)
    {
        const int slot = engine.firstFreeDrumSlot();
        if (slot < 0)
            return false;
        const auto v = drumSlotVoice (slot);
        Gesture g (*this, "Add voice");
        auto* e = &engine;
        auto* used = &engine.drumSlot (v).used;
        touchCell (used, 0.0, [e, v] (double d) { e->drumSlot (v).used.store (d != 0.0); });
        engine.resetDrumVoice (v);                         // a free slot: nothing of anyone's is lost
        engine.setDrumEngine (v, kind);
        for (int i = 0; i < AudioEngine::globalPatternBankSize; ++i)
        {
            engine.globalPatterns[(size_t) i].patternIndex[(size_t) v] = 0;
            for (auto& ov : engine.globalPatterns[(size_t) i].overrides[(size_t) v].engine)
                AudioEngine::resetOverrideSlot (ov);
        }
        engine.drumSlot (v).used.store (true);
        engine.drumSlot (v).name = engine.uniqueDrumName (AudioEngine::drumEngineName (kind), slot);
        noteAfter (used, 1.0);
        engine.publishPattern (v);
        added = v;
        return true;
    }
    // "+ voice" by sound: a free slot that starts as this catalogue sound, named after its type. One gesture.
    bool addDrumVoiceWithSound (const CatalogueSound& s, VoiceId& added)
    {
        Gesture g (*this, juce::String ("Add ") + s.name);
        if (! addDrumVoice (s.engine, added))
            return false;
        if (! applyCatalogueSound (added, s))
            return false;
        return true;   // applyCatalogueSound named it after the sound's type
    }
    // A voice can be removed only when it holds no note in any of its 16 patterns (nothing is destroyed). Undoable.
    bool removeDrumVoice (VoiceId v)
    {
        if (! engine.isDrumUsed (v))
            return false;
        for (int i = 0; i < AudioEngine::bankSize; ++i)
            if (! engine.stepsAt (v, i).isEmpty())
                return false;
        Gesture g (*this, "Remove voice");
        auto* e = &engine;
        auto* used = &engine.drumSlot (v).used;
        touchCell (used, 1.0, [e, v] (double d) { e->drumSlot (v).used.store (d != 0.0); });
        engine.drumSlot (v).used.store (false);
        noteAfter (used, 0.0);
        return true;
    }
    // Names are not part of undo (like tempo): a rename is the one edit with no step.
    // True for a name the program gave (an engine's or a type's name, with the " 2" the board adds to keep names
    // apart) and for an empty one; false for a name the user typed.
    static bool isGeneratedDrumName (const juce::String& name)
    {
        auto base = name.trim();
        const int space = base.lastIndexOfChar (' ');
        if (space > 0 && base.substring (space + 1).isNotEmpty() && base.substring (space + 1).containsOnly ("0123456789"))
            base = base.substring (0, space);
        if (base.isEmpty())
            return true;
        for (int e = 0; e < numDrumEngines; ++e)
            if (base == AudioEngine::drumEngineName ((DrumEngine) e))
                return true;
        for (int t = 0; t < (int) SoundType::Count; ++t)
            if (base == soundTypeVoiceName ((SoundType) t))
                return true;
        return false;
    }
    void renameDrumVoice (VoiceId v, const juce::String& name)
    {
        if (engine.isDrumUsed (v))
            engine.drumSlot (v).name = engine.uniqueDrumName (name, drumSlotIndex (v));
    }
    void setDrumChokeGroup (VoiceId v, int group)
    {
        if (! isDrumVoice (v))
            return;
        group = juce::jlimit (0, 2, group);
        Gesture g (*this, "Choke group");
        auto* key = &engine.drumSlot (v).chokeGroup;
        touchCell (key, (double) key->load(), [key] (double d) { key->store ((int) d); });
        key->store (group);
        noteAfter (key, (double) group);
    }

    void setStepPitch (VoiceId v, int step, int semitones)
    {
        Gesture g (*this, "Step pitch");
        touchCurrentSlot (v);
        current (v).setSemitoneOffset (step, semitones);
        engine.publishPattern (v);
    }

    void setStepDecayScale (VoiceId v, int step, float scale)
    {
        Gesture g (*this, "Step decay");
        touchCurrentSlot (v);
        current (v).setDecayScale (step, scale);
        engine.publishPattern (v);
    }

    void setStepRoll (VoiceId v, int step, int roll)
    {
        Gesture g (*this, "Step roll");
        touchCurrentSlot (v);
        current (v).setRoll (step, roll);
        engine.publishPattern (v);
    }

    void setSkankChordMinor (int step, bool minor)
    {
        Gesture g (*this, "Chord quality");
        touchCurrentSlot (VoiceId::Skank);
        engine.skankPatternSlot().setChordIsMinor (step, minor);
        engine.publishPattern (VoiceId::Skank);
    }

    void setPatternLength (VoiceId v, int length)
    {
        Gesture g (*this, "Pattern length");
        touchCurrentSlot (v);
        current (v).setActiveLength (length);
        engine.publishPattern (v);
    }

    // Copies one page (numSteps steps: on/off, level, pitch, decay scale, roll, and for the Skank the chord quality) of the current pattern onto another page of it. One gesture.
    // Curves and overrides are spread over the whole pattern and are not touched. Both pages must lie inside the active length.
    void copyPage (VoiceId v, int fromPage, int toPage)
    {
        auto& p = current (v);
        const int first = fromPage * numSteps, target = toPage * numSteps;
        if (fromPage == toPage || fromPage < 0 || toPage < 0 || target + numSteps > p.getActiveLength() || first + numSteps > p.getActiveLength())
            return;
        Gesture g (*this, "Copy page");
        touchCurrentSlot (v);
        for (int i = 0; i < numSteps; ++i)
        {
            p.setOn (target + i, p.isOn (first + i));
            p.setLevel (target + i, p.getLevel (first + i));
            p.setSemitoneOffset (target + i, p.getSemitoneOffset (first + i));
            p.setDecayScale (target + i, p.getDecayScale (first + i));
            p.setRoll (target + i, p.getRoll (first + i));
            if (v == VoiceId::Skank)
                engine.skankPatternSlot().setChordIsMinor (target + i, engine.skankPatternSlot().getChordIsMinor (first + i));
        }
        engine.publishPattern (v);
    }

    // Empties the current pattern (steps, levels, pitches and curves).
    void clearPattern (VoiceId v)
    {
        Gesture g (*this, "Clear pattern");
        touchCurrentSlot (v);
        current (v).clearAll();
        engine.publishPattern (v);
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

    // A performance gesture that is not an edit: the value is set now and the caller restores it, with no undo
    // step (the momentary delay throw of the DRUMS page).
    void setTransient (std::atomic<float>& cell, float value) { cell.store (value); }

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
        engine.publishDelayLane();
        noteAfter (&engine.delayPattern, (double) length);
    }

    // A preset is one gesture over every cell it writes.
    template <typename Synth>
    void applyPreset (Synth& synth, const InstrumentPreset& preset)
    {
        Gesture g (*this, juce::String ("Preset ") + preset.name);
        RawDub::applyPreset (synth, preset, [this] (auto& cell, auto value) { setValue (cell, value); });
    }

    // ---- drum engine change (D5) ----
    // One gesture. Kept: steps, mix strip, every voice-scope value (sends, the
    // sample layer), voice-scope curves and section overrides. Reset: the new
    // engine's own knobs and switches go to its defaults, and every engine-scope
    // curve and section override of this voice (all 16 patterns, all 16
    // sections) is removed, since those ids meant the old engine's parameters.
    // The engine index flips last, after the cleared patterns are published.
    void changeDrumEngine (VoiceId v, DrumEngine to)
    {
        if (! isDrumVoice (v) || to == engine.getDrumEngine (v))
            return;
        Gesture g (*this, "Drum engine");
        auto* e = &engine;
        auto* key = &engine.drumSlot (v).engine;
        touchCell (key, (double) key->load(), [e, v] (double d) { e->setDrumEngine (v, (DrumEngine) (int) d); });

        resetEngineKnobs (v, to);
        setValue (engine.drumSlot (v).sound, -1);

        // the old engine's curves and overrides
        for (int slot = 0; slot < AudioEngine::bankSize; ++slot)
        {
            touchSlot (v, slot);
            auto& pattern = engine.stepsAt (v, slot);
            for (int id = 0; id < maxParamsPerInstrument; ++id)
                pattern.removeCurve (id);
        }
        for (int section = 0; section < AudioEngine::globalPatternBankSize; ++section)
        {
            touchOverrides (section, (int) v);
            auto& slots = engine.globalPatterns[(size_t) section].overrides[(size_t) v];
            for (auto& ov : slots.engine)
                AudioEngine::resetOverrideSlot (ov);
        }
        engine.publishPattern (v);

        engine.setDrumEngine (v, to);
        noteAfter (key, (double) (int) to);
    }

    // The engine's own knobs and switches go to their defaults (one undoable
    // write each); mix strip, sends, steps and curves are untouched.
    void resetEngineKnobs (VoiceId v, DrumEngine to)
    {
        const auto defaults = AudioEngine::drumEngineDefaults (to);
        for (int id = 0; id < (int) defaults.size(); ++id)
            if (auto* cell = engine.drumEngineParam (v, to, id))
                setValue (*cell, defaults[(size_t) id]);
        {
            DrumVoice fresh;
            auto& slot = engine.drumSlot (v);
            if (to == DrumEngine::Kick)  setValue (slot.kick.engine, fresh.kick.engine.load());
            if (to == DrumEngine::Snare) { setValue (slot.snare.engine, fresh.snare.engine.load()); setValue (slot.snare.modeSet, fresh.snare.modeSet.load()); }
            if (to == DrumEngine::Perc)  setValue (slot.perc.modeSet, fresh.perc.modeSet.load());
            if (to == DrumEngine::Clap)  setValue (slot.clap.character, fresh.clap.character.load());
            if (to == DrumEngine::Block) setValue (slot.block.character, fresh.block.character.load());
            if (to == DrumEngine::Shaker) setValue (slot.shaker.character, fresh.shaker.character.load());
            if (to == DrumEngine::Hat) setValue (slot.hat.character, fresh.hat.character.load());
            if (to == DrumEngine::Cymbal) setValue (slot.cymbal.character, fresh.cymbal.character.load());
        }
    }

    // ---- drum catalogue (DrumCatalogue.h) ----
    // Gives a drum voice a catalogue sound, as ONE gesture. If the engine
    // changes, changeDrumEngine's rules apply (engine curves and section
    // overrides of the voice are removed). Either way the engine's knobs and
    // switches are reset to their defaults first and then the preset is
    // written, so a sound always comes out the same whatever played before
    // (a plain preset only writes the values it lists). Kept: steps, mix strip
    // (volume, mute, choke), sends, the sample layer, and, inside the same
    // engine, the curves and overrides (their parameters still exist).
    bool applyCatalogueSound (VoiceId v, const CatalogueSound& s)
    {
        if (! isDrumVoice (v))
            return false;
        const InstrumentPreset* preset = presetOf (s);
        if (s.preset >= 0 && preset == nullptr)
            return false;
        const int index = indexOfSound (s);
        if (index < 0)
            return false;   // not an entry of the catalogue or of the library
        Gesture g (*this, juce::String ("Sound ") + s.name);
        if (s.engine != engine.getDrumEngine (v))
            changeDrumEngine (v, s.engine);
        else
            resetEngineKnobs (v, s.engine);
        auto& slot = engine.drumSlot (v);
        setValue (slot.sound, index);
        if (isGeneratedDrumName (slot.name))   // a name the user typed is never touched
            renameDrumVoice (v, soundTypeVoiceName (s.type));
        if (preset == nullptr)
            return true;
        switch (s.engine)
        {
            case DrumEngine::Kick:   applyPreset (slot.kick, *preset); break;
            case DrumEngine::Snare:  applyPreset (slot.snare, *preset); break;
            case DrumEngine::Perc:   applyPreset (slot.perc, *preset); break;
            case DrumEngine::Clap:   applyPreset (slot.clap, *preset); break;
            case DrumEngine::Block:  applyPreset (slot.block, *preset); break;
            case DrumEngine::Shaker: applyPreset (slot.shaker, *preset); break;
            case DrumEngine::Hat:    applyPreset (slot.hat, *preset); break;
            case DrumEngine::Cymbal: applyPreset (slot.cymbal, *preset); break;
            default: break;
        }
        return true;
    }

    // Keeps the voice's engine as a sound of the personal library (the knobs, the engine's selector and mode set; not
    // the mix strip, sends, steps or curves). The voice is then labelled with it ("based on"), undoably. Returns the
    // new entry, or null (not a drum voice / unused voice / empty name). The library itself is not part of undo.
    const CatalogueSound* saveUserSound (VoiceId v, const juce::String& name, SoundType type)
    {
        const auto clean = name.trim().substring (0, 40);
        if (! isDrumVoice (v) || ! engine.isDrumUsed (v) || clean.isEmpty())
            return nullptr;
        const auto de = engine.getDrumEngine (v);
        const auto& slot = engine.drumSlot (v);
        InstrumentPreset preset { nullptr, {} };
        const int n = (int) AudioEngine::drumEngineDefaults (de).size();
        for (int id = 0; id < n; ++id)
            if (auto* cell = engine.drumEngineParam (v, de, id))
                preset.values.push_back ({ id, cell->load() });
        switch (de)
        {
            case DrumEngine::Kick:   preset.engine = slot.kick.engine.load(); break;
            case DrumEngine::Snare:  preset.engine = slot.snare.engine.load(); preset.modeSet = slot.snare.modeSet.load(); break;
            case DrumEngine::Perc:   preset.modeSet = slot.perc.modeSet.load(); break;
            case DrumEngine::Clap:   preset.engine = slot.clap.character.load(); break;
            case DrumEngine::Block:  preset.engine = slot.block.character.load(); break;
            case DrumEngine::Shaker: preset.engine = slot.shaker.character.load(); break;
            case DrumEngine::Hat:    preset.engine = slot.hat.character.load(); break;
            case DrumEngine::Cymbal: preset.engine = slot.cymbal.character.load(); break;
            default: break;
        }
        // id: "user." + the name's letters and digits, made unique with a number
        std::string slug;
        for (auto c : clean.toLowerCase())
            if (juce::CharacterFunctions::isLetterOrDigit (c) && c < 128)
                slug += (char) c;
        if (slug.empty())
            slug = "sound";
        std::string id = "user." + slug;
        for (int k = 2; findSound (id.c_str()) != nullptr; ++k)
            id = "user." + slug + std::to_string (k);
        const auto* added = addUserSound (id, clean.toStdString(), std::string ("saved from voice ") + engine.drumSlot (v).name.toStdString(), type, de, std::move (preset));
        if (added == nullptr)
            return nullptr;
        Gesture g (*this, juce::String ("Save sound ") + clean);
        setValue (engine.drumSlot (v).sound, indexOfSound (*added));
        return added;
    }

    // A new project's drum voices: the first four slots take the starter sounds (DrumCatalogue.h). One gesture.
    void applyStarterSounds()
    {
        Gesture g (*this, "Starter sounds");
        const auto& ids = starterSoundIds();
        for (size_t i = 0; i < ids.size() && (int) i < numDrumSlots; ++i)
            if (const auto* s = findSound (ids[i]))
                if (engine.isDrumUsed (drumSlotVoice ((int) i)))
                    applyCatalogueSound (drumSlotVoice ((int) i), *s);
    }

    // Loads a kit as ONE gesture: its sounds go to the project's drum voices in board order (voices are added when
    // the kit has more sounds than the project has voices; voices beyond the kit are left alone). Each voice takes the
    // short name of its sound's type (names are not part of undo, as everywhere else).
    bool applyKit (const Kit& kit)
    {
        std::vector<VoiceId> targets;
        for (int i = 0; i < numDrumSlots; ++i)
            if (engine.isDrumUsed (drumSlotVoice (i)))
                targets.push_back (drumSlotVoice (i));
        std::vector<const CatalogueSound*> sounds;
        for (const char* id : kit.sounds)
            if (const auto* s = findSound (id))
                sounds.push_back (s);
        if (sounds.empty())
            return false;
        Gesture g (*this, juce::String ("Kit ") + kit.name);
        while (targets.size() < sounds.size())
        {
            VoiceId added {};
            if (! addDrumVoice (DrumEngine::Perc, added))
                break;
            targets.push_back (added);
        }
        bool any = false;
        for (size_t i = 0; i < sounds.size() && i < targets.size(); ++i)
            if (applyCatalogueSound (targets[i], *sounds[i]))
            {
                any = true;
            }
        return any;
    }

    // ---- DRAW: curves and section overrides (S7c) ----
    // Where a row's curve and override live. inOverride says which of the two
    // is the row's active scope right now (an active section override owns the
    // row's curve and value; otherwise the pattern does).
    struct CurveTarget
    {
        StepPattern* pattern = nullptr;
        AudioEngine::OverrideSlots* overrides = nullptr;   // null: the row has no override mechanism
        int paramId = 0;
        bool inOverride = false;
    };

    static PointCurve* activeCurve (const CurveTarget& t)
    {
        if (t.inOverride)
        {
            auto* ov = AudioEngine::findOverride (*t.overrides, t.paramId);
            return (ov != nullptr && ov->hasCurve.load()) ? &ov->curve : nullptr;
        }
        return t.pattern->findCurve (t.paramId);
    }

    // The active scope's curve, created (flat at the seed) if missing. An
    // override that has none yet starts from the pattern's own curve.
    PointCurve& createActiveCurve (const CurveTarget& t, float seedNormalized)
    {
        Gesture g (*this, "Create curve");
        touchTarget (t);
        if (t.inOverride)
        {
            auto& ov = AudioEngine::getOrCreateOverride (*t.overrides, t.paramId);
            if (! ov.hasCurve.load())
            {
                if (auto* patternCurve = t.pattern->findCurve (t.paramId))
                    ov.curve.copyFrom (*patternCurve);
                else
                    ov.curve.resetToValue (seedNormalized);
                ov.hasCurve.store (true);
            }
            return ov.curve;
        }
        auto& created = t.pattern->getOrCreateCurve (t.paramId, seedNormalized);
        publishPatternOf (*t.pattern);
        return created;
    }

    // Replace the active curve with a ready-made shape (CurveShapes.h); creates the curve first if the scope has none. One undo step. False if the shape does not fit.
    bool fillCurve (const CurveTarget& t, const std::vector<std::pair<float, float>>& points, float seedNormalized, const juce::String& undoName = "Fill curve")
    {
        if (points.size() < 2 || points.size() > (size_t) PointCurve::maxPoints)
            return false;
        Gesture g (*this, undoName);
        auto& c = createActiveCurve (t, seedNormalized);
        touchTarget (t);
        const bool ok = c.assignPoints (points);
        publishPatternOf (*t.pattern);
        return ok;
    }

    void removeActiveCurve (const CurveTarget& t)
    {
        Gesture g (*this, "Remove curve");
        touchTarget (t);
        if (t.inOverride)
        {
            if (auto* ov = AudioEngine::findOverride (*t.overrides, t.paramId))
                ov->hasCurve.store (false);
        }
        else
        {
            t.pattern->removeCurve (t.paramId);
            publishPatternOf (*t.pattern);
        }
    }

    // Point edits. A curve that ends up flat is the same as no curve, so it is
    // removed; the return value says it was (the UI then collapses the row).
    bool setCurvePointValue (const CurveTarget& t, int index, float value)
    {
        auto* c = activeCurve (t);
        if (c == nullptr)
            return false;
        Gesture g (*this, "Curve point");
        touchTarget (t);
        c->setPointValue (index, value);
        publishPatternOf (*t.pattern);
        return removeIfFlat (t, *c);
    }

    void setCurvePointPosition (const CurveTarget& t, int index, float position)
    {
        if (auto* c = activeCurve (t))
        {
            Gesture g (*this, "Curve point");
            touchTarget (t);
            c->setPointPosition (index, position);
            publishPatternOf (*t.pattern);
        }
    }

    int insertCurvePoint (const CurveTarget& t, float position, float value)
    {
        auto* c = activeCurve (t);
        if (c == nullptr)
            return -1;
        Gesture g (*this, "Add curve point");
        touchTarget (t);
        const int inserted = c->insertPoint (position, value);
        publishPatternOf (*t.pattern);
        return inserted;
    }

    bool removeCurvePoint (const CurveTarget& t, int index)
    {
        auto* c = activeCurve (t);
        if (c == nullptr)
            return false;
        Gesture g (*this, "Remove curve point");
        touchTarget (t);
        c->removePoint (index);
        publishPatternOf (*t.pattern);
        return removeIfFlat (t, *c);
    }

    // The row's slider: edits the active override's value if there is one,
    // else the base parameter. An active curve is then removed (a flat curve
    // is no curve). Returns true if a curve was removed.
    bool setRowValue (const CurveTarget& t, std::atomic<float>& baseParam, float value)
    {
        Gesture g (*this, "Parameter");
        if (t.overrides != nullptr)
        {
            touchTarget (t);    // before getOrCreateOverride, which marks the slot everTouched
            auto& ov = AudioEngine::getOrCreateOverride (*t.overrides, t.paramId);
            if (ov.active.load())
            {
                ov.value.store (value);
            }
            else
            {
                setValue (baseParam, value);
            }
        }
        else
        {
            setValue (baseParam, value);
        }
        if (activeCurve (t) != nullptr)
        {
            removeActiveCurve (t);
            return true;
        }
        return false;
    }

    // Value-box click: turns the row's section override on or off. Turning it
    // on seeds it with the base value so nothing jumps. Returns the new state.
    bool toggleOverride (const CurveTarget& t, float baseValue)
    {
        Gesture g (*this, "Section override");
        touchTarget (t);
        auto& ov = AudioEngine::getOrCreateOverride (*t.overrides, t.paramId);
        const bool newActive = ! ov.active.load();
        if (newActive)
            ov.value.store (baseValue);
        ov.active.store (newActive);
        return newActive;
    }

    // ---- sections (Global Patterns) ----
    // Selects a section and, if it has content, recalls its pattern indices.
    bool recallGlobalPattern (int slot)
    {
        Gesture g (*this, "Recall section");
        touchCurrentGlobalSlot();
        for (int v = 0; v < numVoices; ++v)
            touchIndex ((VoiceId) v);
        touchGlobal (slot);
        engine.setCurrentGlobalPatternSlot (slot);
        noteAfter (&engine.globalPatterns, (double) slot);
        const bool used = engine.recallGlobalPattern (slot);
        engine.publishAllPatterns();
        return used;
    }

    // Explicit section length in steps; 0 = the longest pattern in the section.
    void setSectionLength (int slot, int steps)
    {
        Gesture g (*this, "Section length");
        touchGlobal (slot);
        engine.setSectionLength (slot, steps);
    }

    void saveCurrentAsGlobalPattern (int slot)
    {
        Gesture g (*this, "Save section");
        touchGlobal (slot);
        engine.saveCurrentAsGlobalPattern (slot);
    }

    // Branches the live state into the next free section (overrides carry
    // over) and selects it. Returns the slot, or -1 if the bank is full.
    int duplicateGlobalPattern()
    {
        const int source = engine.getCurrentGlobalPatternSlot();
        const int freeSlot = engine.findFirstEmptyGlobalPatternSlot (source);
        if (freeSlot < 0)
            return -1;
        Gesture g (*this, "Duplicate section");
        touchCurrentGlobalSlot();
        touchGlobal (freeSlot);
        touchAllOverrides (freeSlot);
        engine.saveCurrentAsGlobalPattern (freeSlot);
        engine.copySectionVoicingOverrides (source, freeSlot);
        engine.setCurrentGlobalPatternSlot (freeSlot);
        noteAfter (&engine.globalPatterns, (double) freeSlot);
        return freeSlot;
    }

    void clearCurrentGlobalPattern()
    {
        const int slot = engine.getCurrentGlobalPatternSlot();
        Gesture g (*this, "Clear section");
        touchGlobal (slot);
        touchAllOverrides (slot);
        engine.clearGlobalPattern (slot);
    }

    // ---- song ----
    void addSongSection (int globalPatternSlot)
    {
        Gesture g (*this, "Add song section");
        touchSong();
        engine.addSongSection (globalPatternSlot);
    }
    void removeSongSection (int index)
    {
        Gesture g (*this, "Remove song section");
        touchSong();
        engine.removeSongSection (index);
    }
    void moveSongSectionUp (int index)
    {
        Gesture g (*this, "Move song section");
        touchSong();
        engine.moveSongSectionUp (index);
    }
    void moveSongSectionDown (int index)
    {
        Gesture g (*this, "Move song section");
        touchSong();
        engine.moveSongSectionDown (index);
    }
    void setSongSectionLabel (int index, const juce::String& label)
    {
        Gesture g (*this, "Song label");
        touchSong();
        engine.songSectionAt (index).label = label;
    }
    void setSongSectionPattern (int index, int globalPatternSlot)
    {
        Gesture g (*this, "Song section pattern");
        touchSong();
        engine.songSectionAt (index).globalPatternSlot.store (globalPatternSlot);
    }
    void setSongSectionRepeats (int index, int repeats)
    {
        Gesture g (*this, "Song section repeats");
        touchSong();
        engine.songSectionAt (index).repeatCount.store (repeats);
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
        engine.publishPattern (v);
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
        const int slot = AudioEngine::visitVoice (v, [this] (auto id) { return engine.makeUnique<decltype (id)::value>(); });
        engine.publishPattern (v);
        return slot;
    }

    void selectPattern (VoiceId v, int index)
    {
        Gesture g (*this, "Select pattern");
        touchIndex (v);
        engine.withBank (v, [index] (auto& b) { b.setCurrentIndex (index); });
        engine.publishPattern (v);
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
        SlotRecord (VoiceId v, int s, bool delay = false)
            : voice (v), slot (s), delayLane (delay), before (StepPattern::maxLength), after (StepPattern::maxLength) {}
        VoiceId voice;
        int slot;
        bool delayLane;                    // the delay lane (curves + length), outside the banks
        SkankPatternSlot before, after;    // a Skank slot holds any voice's step data
    };
    struct IndexRecord  { VoiceId voice; int before = 0, after = 0; };
    struct GlobalRecord
    {
        int slot = 0;
        bool usedBefore = false, usedAfter = false;
        std::array<int, numVoices> indexBefore {}, indexAfter {};
        int lengthBefore = 0, lengthAfter = 0;   // section length (0 = longest pattern)
    };
    // One section's override map for one voice (voice numVoices = the delay).
    struct OverrideRecord
    {
        int slot, voice;
        std::unique_ptr<AudioEngine::OverrideSlots> before, after;
    };
    struct SongSnap
    {
        int length = 0;
        std::array<int, AudioEngine::maxSongSections> pattern {}, repeats {};
        std::array<juce::String, AudioEngine::maxSongSections> label;
        bool operator== (const SongSnap& o) const
        {
            if (length != o.length)
                return false;
            for (size_t i = 0; i < pattern.size(); ++i)
                if (pattern[i] != o.pattern[i] || repeats[i] != o.repeats[i] || label[i] != o.label[i])
                    return false;
            return true;
        }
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
        std::vector<OverrideRecord> overrides;
        std::optional<SongSnap> songBefore, songAfter;
        bool empty() const { return cells.empty() && slots.empty() && indices.empty() && globals.empty() && overrides.empty() && ! songBefore; }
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

    static bool sameOverrides (const AudioEngine::OverrideSlots& a, const AudioEngine::OverrideSlots& b)
    {
        auto same = [] (const AudioEngine::ParamOverride& x, const AudioEngine::ParamOverride& y)
        {
            return x.everTouched.load() == y.everTouched.load() && x.active.load() == y.active.load()
                && x.value.load() == y.value.load() && x.hasCurve.load() == y.hasCurve.load()
                && (! x.hasCurve.load() || x.curve.contentEquals (y.curve));
        };
        for (size_t i = 0; i < a.engine.size(); ++i)
            if (! same (a.engine[i], b.engine[i]))
                return false;
        for (size_t i = 0; i < a.voice.size(); ++i)
            if (! same (a.voice[i], b.voice[i]))
                return false;
        return true;
    }

    static bool sameSlot (const SkankPatternSlot& a, const SkankPatternSlot& b)
    {
        if (! a.steps.contentEquals (b.steps))
            return false;
        for (int i = 0; i < StepPattern::maxLength; ++i)
            if (a.getChordIsMinor (i) != b.getChordIsMinor (i))
                return false;
        return true;
    }

    void snapshotSlot (const SlotRecord& r, SkankPatternSlot& into)
    {
        if (r.delayLane)
            toSnapshot (into, engine.delayPattern);
        else
            snapshotSlot (r.voice, r.slot, into);
    }
    void restoreSlot (const SlotRecord& r, const SkankPatternSlot& from)
    {
        if (r.delayLane)
            fromSnapshot (engine.delayPattern, from);
        else
            restoreSlot (r.voice, r.slot, from);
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
    void touchGlobal (int slot)
    {
        for (auto& r : open.globals)
            if (r.slot == slot)
                return;
        GlobalRecord r;
        r.slot = slot;
        r.usedBefore = engine.globalPatterns[(size_t) slot].used;
        r.indexBefore = engine.globalPatterns[(size_t) slot].patternIndex;
        r.lengthBefore = engine.getSectionLength (slot);
        open.globals.push_back (r);
    }
    void touchGlobal() { touchGlobal (engine.getCurrentGlobalPatternSlot()); }

    // the selected section is a cell of its own (undo selects the old one)
    void touchCurrentGlobalSlot()
    {
        auto* e = &engine;
        touchCell (&engine.globalPatterns, (double) engine.getCurrentGlobalPatternSlot(),
                   [e] (double d) { e->setCurrentGlobalPatternSlot ((int) d); });
    }

    static AudioEngine::OverrideSlots& overridesOf (AudioEngine& e, int slot, int voice)
    {
        auto& gp = e.globalPatterns[(size_t) slot];
        return voice == numVoices ? gp.delayOverrides : gp.overrides[(size_t) voice];
    }
    void touchOverrides (int slot, int voice)
    {
        for (auto& r : open.overrides)
            if (r.slot == slot && r.voice == voice)
                return;
        OverrideRecord r { slot, voice, std::make_unique<AudioEngine::OverrideSlots>(), std::make_unique<AudioEngine::OverrideSlots>() };
        AudioEngine::copyOverrideMap (*r.before, overridesOf (engine, slot, voice));
        open.overrides.push_back (std::move (r));
    }
    void touchAllOverrides (int slot)
    {
        for (int v = 0; v <= numVoices; ++v)
            touchOverrides (slot, v);
    }
    void touchSong()
    {
        if (open.songBefore)
            return;
        open.songBefore = readSong();
    }
    SongSnap readSong() const
    {
        SongSnap s;
        s.length = engine.getSongLength();
        for (int i = 0; i < AudioEngine::maxSongSections; ++i)
        {
            const auto& sec = engine.songSectionAt (i);
            s.pattern[(size_t) i] = sec.globalPatternSlot.load();
            s.repeats[(size_t) i] = sec.repeatCount.load();
            s.label[(size_t) i] = sec.label;
        }
        return s;
    }
    void writeSong (const SongSnap& s)
    {
        for (int i = 0; i < AudioEngine::maxSongSections; ++i)
        {
            auto& sec = engine.songSectionAt (i);
            sec.globalPatternSlot.store (s.pattern[(size_t) i]);
            sec.repeatCount.store (s.repeats[(size_t) i]);
            sec.label = s.label[(size_t) i];
        }
        engine.setSongLength (s.length);
    }

    // Which bank slot / override map a reference points into, so the UI can
    // hand over the object it edits instead of an id.
    void touchPattern (StepPattern& p)
    {
        if (&p == &engine.delayPattern)
        {
            for (auto& r : open.slots)
                if (r.delayLane)
                    return;
            open.slots.emplace_back (VoiceId::Kick, -1, true);
            snapshotSlot (open.slots.back(), open.slots.back().before);
            return;
        }
        for (int v = 0; v < numVoices; ++v)
            for (int i = 0; i < AudioEngine::bankSize; ++i)
                if (&engine.stepsAt ((VoiceId) v, i) == &p)
                {
                    touchSlot ((VoiceId) v, i);
                    return;
                }
        jassertfalse;   // not a pattern of this engine
    }
    void touchOverrideMap (AudioEngine::OverrideSlots& o)
    {
        for (int s = 0; s < AudioEngine::globalPatternBankSize; ++s)
            for (int v = 0; v <= numVoices; ++v)
                if (&overridesOf (engine, s, v) == &o)
                {
                    touchOverrides (s, v);
                    return;
                }
        jassertfalse;
    }
    void touchTarget (const CurveTarget& t)
    {
        touchPattern (*t.pattern);
        if (t.overrides != nullptr)
            touchOverrideMap (*t.overrides);
    }
    // After a change to a pattern object: if it is the one a voice is playing
    // (or the delay lane), publish it. Edits to other bank slots are inaudible.
    void publishPatternOf (const StepPattern& p)
    {
        if (&p == &engine.delayPattern)
        {
            engine.publishDelayLane();
            return;
        }
        for (int v = 0; v < numVoices; ++v)
            if (&current ((VoiceId) v) == &p)
                engine.publishPattern ((VoiceId) v);
    }
    bool removeIfFlat (const CurveTarget& t, PointCurve& c)
    {
        if (! c.isFlat())
            return false;
        removeActiveCurve (t);
        return true;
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
            snapshotSlot (r, r.after);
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
            r.lengthAfter = engine.getSectionLength (r.slot);
            if (r.usedAfter != r.usedBefore || r.indexAfter != r.indexBefore || r.lengthAfter != r.lengthBefore)
                globals.push_back (r);
        }
        done.globals = std::move (globals);

        std::vector<OverrideRecord> overrides;
        for (auto& r : done.overrides)
        {
            AudioEngine::copyOverrideMap (*r.after, overridesOf (engine, r.slot, r.voice));
            if (! sameOverrides (*r.before, *r.after))
                overrides.push_back (std::move (r));
        }
        done.overrides = std::move (overrides);

        if (done.songBefore)
        {
            done.songAfter = readSong();
            if (*done.songBefore == *done.songAfter)
                done.songBefore.reset(), done.songAfter.reset();
        }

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
            restoreSlot (s, toAfter ? s.after : s.before);
        for (auto& i : r.indices)
            engine.withBank (i.voice, [&] (auto& b) { b.setCurrentIndex (toAfter ? i.after : i.before); });
        for (auto& o : r.overrides)
            AudioEngine::copyOverrideMap (overridesOf (engine, o.slot, o.voice), toAfter ? *o.after : *o.before);
        if (r.songBefore)
            writeSong (toAfter ? *r.songAfter : *r.songBefore);
        for (auto& g : r.globals)
        {
            auto& gp = engine.globalPatterns[(size_t) g.slot];
            gp.used = toAfter ? g.usedAfter : g.usedBefore;
            gp.patternIndex = toAfter ? g.indexAfter : g.indexBefore;
            gp.sectionLength.store (toAfter ? g.lengthAfter : g.lengthBefore);
        }
    }

    bool step (bool isUndo)
    {
        if (depth > 0)
            return false;
        bool ok = isUndo ? undoManager.undo() : undoManager.redo();
        if (ok)
            engine.publishAllPatterns();   // restored state must reach the audio thread too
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
