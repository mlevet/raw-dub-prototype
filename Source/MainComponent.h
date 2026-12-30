#pragma once
#include <limits>
#include <JuceHeader.h>
#include "AudioEngine.h"
#include "EditController.h"
#include "BWLookAndFeel.h"
#include "StepButton.h"
#include "CurveLaneEditor.h"
#include "ParamID.h"
#include "ClickableLabel.h"
#include "ValueBoxSlider.h"
#include "ProjectIO.h"
#include "DrumBoard.h"
#include "PhysicalKeys.h"
#include "InstrumentPreset.h"
#include "DrumCatalogue.h"
#include <array>
#include <vector>
#include <functional>

class MainComponent : public juce::AudioAppComponent, private juce::Timer
{
public:
    MainComponent();
    ~MainComponent() override;

    void prepareToPlay (int samplesPerBlockExpected, double sampleRate) override;
    void getNextAudioBlock (const juce::AudioSourceChannelInfo& bufferToFill) override;
    void releaseResources() override;

    void paint (juce::Graphics&) override;
    void resized() override;
    bool keyPressed (const juce::KeyPress&) override;

private:
    void timerCallback() override;
    void refreshStepColours();
    void refreshGlobalPatternButtons();
    void updatePlayButtonText();
    void refreshParamSlidersFromEngine();

    // shared between Kick and Bass: changing length resets the view to
    // page 1; resized() recomputes page-button visibility from the new
    // active length
    void gestureOnDrag (juce::Slider& slider);
    std::array<bool, 7> lastShownMute {};   // what the mute buttons currently show
    void setVoiceLength (RawDub::VoiceId voice, int newLength, int& viewPage);
    void layoutStepRow (juce::Rectangle<int> stepRow, std::array<RawDub::StepButton, RawDub::numSteps>& buttons,
                        int activeLength, int viewPage);

    static constexpr int maxPages = RawDub::StepPattern::maxLength / RawDub::numSteps; // 4

    // Pitch viewport (Bass/Skank only, Kick has no pitch) - see
    // project_raw_dub_song_architecture memory. A fixed-size (24-
    // semitone) window onto StepPattern's wider +/-36 range; only its
    // position (viewportMin) moves, never its size, so a given interval
    // always draws the same height regardless of what else is in the
    // pattern. Two distinct ways this moves, never conflated:
    // (1) auto-centered on a pattern's actual content whenever a
    //     DIFFERENT pattern becomes the one you're looking at (switching
    //     slots, recalling a Global Pattern, Make Unique, New/Open) -
    //     see computeAutoCenteredPitchViewportMin.
    // (2) scrolled by the minimum amount needed to keep the note you're
    //     dragging in view, while editing an already-visible pattern -
    //     see the onPitchDrag handlers.
    // Deliberately UI-only, not saved - reset/recomputed fresh each time
    // rather than persisted per slot (simpler, and since it's computed
    // from content it lands in a sensible place anyway).
    static constexpr int pitchViewportSize = 24; // same visible height as the original +/-12
    int bassPitchViewportMin = -12;
    int skankPitchViewportMin = -12;
    static int computeAutoCenteredPitchViewportMin (const RawDub::StepPattern& pattern);
    void refreshBassPitchViewport (bool autoCenter);
    void refreshSkankPitchViewport (bool autoCenter);

    // Guide lines are only shown while actively relevant - hovering an
    // existing active step, or drawing/dragging a new one - not visible
    // all the time (would clutter the grid at rest). -1 = not hovering/
    // dragging any step right now. Both cases show exactly one line -
    // that step's own (live, if dragging) pitch - never the whole
    // pattern's pitch set; while dragging, that one line sweeping
    // through is what lets you see it align against another step's bar.
    int bassHoveredStepIndex = -1;
    int bassDraggingStepIndex = -1;
    int skankHoveredStepIndex = -1;
    int skankDraggingStepIndex = -1;
    void refreshBassGuideLines();
    void refreshSkankGuideLines();

    // Edge-scroll: while a pitch drag holds within the top/bottom band
    // of the step (see StepButton::edgeZonePx), the timer (already
    // running at 30Hz for the playhead) keeps advancing the dragged
    // step's pitch and scrolling the viewport every tick, for as long as
    // the direction stays non-zero - continuing even if the cursor isn't
    // moving, which a purely per-mouse-event scroll can't do. Cleared
    // (direction = 0) on mouseUp or once the cursor leaves the zone.
    int bassPitchEdgeScrollDirection = 0;
    int bassPitchEdgeScrollStepIndex = -1;
    int skankPitchEdgeScrollDirection = 0;
    int skankPitchEdgeScrollStepIndex = -1;
    void auditionStep (RawDub::VoiceId v, int stepIndex, bool force = false);

    // Copy a page of the pattern onto another: right-click a page button ("17-32") and pick the page to copy there (see MainComponent.cpp, showPageCopyMenu)
    juce::TextButton* pageButton (RawDub::VoiceId v, int page);
    void showPageCopyMenu (RawDub::VoiceId v, int targetPage);
    struct PageMenuListener : juce::MouseListener
    {
        explicit PageMenuListener (MainComponent& o) : owner (o) {}
        void mouseDown (const juce::MouseEvent& e) override;
        MainComponent& owner;
    } pageMenuListener { *this };
    // per-engine memory of the rows engines read differently (see MainComponent.cpp, changeBassEngineRows)
    struct EngineRowMemory { std::array<float, 10> values {}; bool valid = false; };
    std::array<EngineRowMemory, 5> bassEngineMemory;
    int bassShownEngine = 0;                       // the engine the rows are currently labelled and valued for
    static const std::array<RawDub::BassParamID, 10>& bassEngineRowIds();
    void rememberBassEngineRows();
    void changeBassEngineRows();
    std::array<int, RawDub::numVoices> lastAuditionedOffset = [] { std::array<int, RawDub::numVoices> a; a.fill (std::numeric_limits<int>::min()); return a; }();   // per voice: the offset the audition last sounded (dedupes a drag)
    void tickPitchEdgeScroll (RawDub::VoiceId voice, int& viewportMin, int direction, int stepIndex);

    // Wheel/trackpad deltas are usually well under 1.0 per event - an
    // accumulator carries the fractional remainder across events so a
    // gentle scroll still adds up to a whole semitone eventually,
    // instead of every single event rounding to zero and being discarded.
    float bassPitchWheelAccumulator = 0.0f;
    float skankPitchWheelAccumulator = 0.0f;

    // Minimal feedback on where the viewport currently sits - see
    // refreshBassPitchViewport/refreshSkankPitchViewport
    juce::Label bassPitchRangeLabel;
    juce::Label skankPitchRangeLabel;

    RawDub::AudioEngine engine;
    RawDub::EditController edit { engine };   // D10: every covered edit goes through here
    RawDub::BWLookAndFeel lookAndFeel;

    juce::TextButton playStopButton { "Play" };
    juce::Slider tempoSlider;
    juce::Label  tempoLabel { {}, "Tempo" };
    // multi-project: each project is a standalone JSON file, chosen via a
    // normal file chooser. Save writes to currentProjectFile if one is
    // already set, else behaves like Save As. currentProjectFile empty =
    // unsaved new project.
    juce::TextButton saveButton { "Save" };
    juce::TextButton saveAsButton { "Save As..." };
    juce::TextButton openButton { "Open..." };
    juce::TextButton newProjectButton { "New" };
    juce::File currentProjectFile;
    std::unique_ptr<juce::FileChooser> fileChooser; // must outlive an async chooser dialog
    std::unique_ptr<juce::FileChooser> sampleChooser; // same, for Load... on sample layers
    juce::File lastSampleFolder; // where the last sample was picked - the next Load... starts there

    // Global Patterns - see project_raw_dub_song_architecture memory. A
    // Global Pattern has no musical data of its own, just a saved
    // combination of the three instruments' current pattern-bank
    // indices. There is always a "current" one (like there's always a
    // current pattern per instrument) - clicking a number recalls it
    // (if it has content) and makes it the thing you're now editing.
    // Save always writes to whichever one is current - never a mode,
    // never a target to pick. Duplicate branches off into the next
    // free slot and switches editing there, for "this deserves to
    // become its own pattern" without disturbing the original.
    // Project-level, not per-instrument, so it sits above the
    // instrument sections.
    juce::Label globalPatternsLabel { {}, "Global Patterns" };
    std::array<juce::TextButton, RawDub::AudioEngine::globalPatternBankSize> globalPatternButtons;
    juce::TextButton saveGlobalPatternButton { "Save" };
    juce::TextButton duplicateGlobalPatternButton { "Duplicate" };
    // Erases the current slot's saved combination/overrides (back to
    // empty) - doesn't touch the instruments' live state or any
    // instrument pattern's actual content, only this Global Pattern's
    // own reference.
    juce::TextButton clearGlobalPatternButton { "Clear" };
    // "current slot" itself now lives on AudioEngine (see
    // getCurrentGlobalPatternSlot/setCurrentGlobalPatternSlot) - it
    // determines which section's voicing overrides apply during
    // playback, not just which button is highlighted, so the engine is
    // the single source of truth rather than MainComponent keeping its
    // own copy.

    struct ParamRow
    {
        juce::Label label;
        juce::Slider slider;
    };

    // "Any continuous parameter can become curve-capable" (see
    // project_raw_dub_song_architecture memory) - the reusable building
    // block, one instance per continuous parameter, on ANY instrument
    // (originally Bass-only, generalized to every instrument once asked
    // for explicitly - see that memory's 2026-07-10 dated entries).
    // Interaction model: the TITLE controls phrase-level behaviour (click
    // creates/expands/collapses a curve), the VALUE BOX controls
    // section-level behaviour (single click toggles the section
    // override, double-click still types an exact value), the SLIDER
    // always just edits whichever of those is currently selected - it
    // never changes role itself. No separate indicator component
    // needed: the title text itself ("Cutoff" vs "~ Cutoff") shows curve
    // state, and the value box's own colour (normal vs inverted) shows
    // override state - both ARE the indicator, calm by default with
    // nothing extra to manage.
    //
    // curveExpanded is UI-only state, separate from "does a curve
    // exist": a curve can exist on the pattern while its editor is
    // collapsed - it stays fully active for playback, just off-screen.
    // Moving the slider writes the instrument's base atomic (or the
    // section override, if active) exactly as before curves existed -
    // AND, if a curve is currently active, REMOVES it outright rather
    // than merely flattening it: a flattened curve is behaviourally
    // identical to no curve at all, so it doesn't linger as a hidden
    // object once the slider has been touched. Manually flattening a
    // curve by dragging its points together (in the editor) triggers
    // the same removal - see PointCurve::isFlat.
    struct CurveableParamRow
    {
        RawDub::ClickableLabel label;
        RawDub::ValueBoxSlider slider;
        RawDub::CurveLaneEditor curveEditor;
        // Cast from whichever instrument's own ParamID enum (BassParamID,
        // KickParamID, etc) at setup time - bare int from here on, since
        // it only ever needs to be unique within getPattern()'s own
        // curves map / getOverrideSlots()'s own override map, never
        // globally (see ParamID.h).
        int paramId = 0;
        juce::String baseName; // e.g. "Cutoff" - label text is derived from this plus curve state
        std::atomic<float>* baseParam = nullptr;
        float rangeMin = 0.0f, rangeMax = 1.0f;
        bool curveExpanded = false;
        int lastFillCycles = 0;   // cycles of the last ready-made shape put on this row (0 = none yet): the size of a "quarter cycle" shift; not saved
        // set when the row doesn't apply right now (e.g. a Bass engine
        // param for another engine): not laid out, editor never shown
        bool hidden = false;
        // Which instrument tab this row belongs to (0=Kick..4=Hi-Hat) -
        // needed generically now that curve editors exist on every
        // instrument, not just Bass, to gate curve-editor visibility on
        // the right tab (see refreshCurveRow).
        int ownerTab = -1;
        // Resolves to whichever StepPattern is CURRENTLY live for this
        // row's instrument (e.g. engine.bassPattern()) - a function, not
        // a cached reference, because which pattern that is changes with
        // the instrument's own pattern-bank selection.
        std::function<RawDub::StepPattern&()> getPattern;
        // Resolves to whichever Global Pattern's override map applies to
        // this row's instrument (e.g. current-slot's bassOverrides) - a
        // function, not a cached reference, because which Global Pattern
        // is current changes independently. Empty function = no
        // section-override mechanism for this row at all (none currently,
        // but kept optional rather than assumed).
        std::function<RawDub::AudioEngine::OverrideSlots& ()> getOverrideSlots;
    };
    void setupCurveableParam (CurveableParamRow& row, const juce::String& name, std::atomic<float>& baseParam,
                               double minV, double maxV, double step, int paramId, int ownerTab,
                               std::function<RawDub::StepPattern& ()> getPattern,
                               std::function<RawDub::AudioEngine::OverrideSlots& ()> getOverrideSlots = {});
    bool rowOverrideActive (const CurveableParamRow& row) const;
    // Resyncs one row's title text/value-box colour/curve-editor
    // visibility to its instrument's current pattern state - called
    // whenever that state may have changed out from under the UI
    // (pattern switch, project load, title/value-box click).
    void refreshCurveRow (CurveableParamRow& row);
    // Slider's numeric VALUE (override-or-base, per rowOverrideActive) is
    // deliberately a separate refresh from refreshCurveRow above - only
    // needs recomputing when the section (Global Pattern slot) itself
    // may have changed, not on every curve-editor-local refresh (see
    // refreshCurveRow's own comment: it never touches slider value).
    void refreshOverrideControls (CurveableParamRow& row);
    void refreshAllOverrideControls(); // loops allCurveableRows - see its own comment

    // The curve currently "in scope" for a row: if the section override
    // is active, that's the override's OWN curve (independent of the
    // pattern's) - otherwise it's the pattern's curve. This is what lets
    // Override own a shaped curve variant without touching the pattern's
    // curve that other sections/patterns still see. Returns nullptr if
    // the in-scope curve doesn't exist yet (flat override, or no pattern
    // curve). Non-const: callers mutate through the returned pointer.
    RawDub::PointCurve* activeCurve (CurveableParamRow& row);
    // Same in-scope logic, but creates the curve if it doesn't exist yet
    // - seeded from the pattern's curve shape if the override is active
    // and the pattern already has one (so "start editing under Override"
    // begins from what you were already hearing), else flat at
    // seedNormalized (0-1, already normalized into the curve's own
    // space - same convention as PointCurve::resetToValue).
    bool activeCurveExists (const CurveableParamRow& row) const;
    RawDub::EditController::CurveTarget curveTarget (CurveableParamRow& row);
    // Right-click on a curve: ready-made shapes (saw up / down, stairs up / down, CurveShapes.h). Depth = how much of the row's range the shape spans, centred on the row's value.
    float curveFillDepth = 1.0f;
    void showCurveShapeMenu (CurveableParamRow& row);
    // Distinct from activeCurveExists (which is strictly in-scope: only
    // true if the override, when active, already has its OWN materialized
    // curve). This is true if curve material exists ANYWHERE relevant to
    // the row - including a pattern curve sitting dormant underneath an
    // active override that hasn't been opened yet. Drives the "~" label
    // only - never what the curve editor actually shows/edits or whether
    // a slider touch should auto-remove a curve (both of those must stay
    // strictly in-scope, or a dormant pattern curve would get silently
    // wiped by moving the override's slider). See setupCurveableParam's
    // title-click handler, which uses this to decide whether to
    // materialize-and-seed a pattern curve into the override on first
    // open, vs. create a genuinely fresh flat one.
    bool curveAvailableHere (const CurveableParamRow& row) const;

    // Every CurveableParamRow across every instrument, populated once in
    // the constructor after all five instruments' rows are set up -
    // lets refreshAllOverrideControls (and anything else that needs
    // "touch every curveable row") be one generic loop instead of one
    // hand-written loop per instrument.
    std::vector<CurveableParamRow*> allCurveableRows;

    // ---- DRUMS page (Phase C) ----
    // The editor below the board is the four per-engine panels (kick/snare/hihat/perc rows), re-pointed at the
    // focused drum voice; currentInstrumentTab stays the legacy index of the focused voice's engine (0 Kick, 3
    // Snare, 4 Hi-Hat, 7 Perc), which is what the panels' own visibility rules key on.
    RawDub::VoiceId focusedDrum = RawDub::VoiceId::Kick;
    RawDub::DrumVoice& fdv() { return engine.drumSlot (focusedDrum); }
    RawDub::StepPattern& focusedPattern() { return engine.stepsAt (focusedDrum, engine.getCurrentPatternIndex (focusedDrum)); }

    RawDub::DrumBoard drumBoard { engine };
    std::array<juce::TextButton, maxPages> drumPageButtons;
    juce::Label drumTitleLabel;
    // The sound picker of the focused drum voice (DrumCatalogue.h): type, origin filter, the sounds of that type, kits.
    // The engine is no longer picked first; a sound brings its own.
    std::vector<std::unique_ptr<juce::TextButton>> drumTypeButtons, drumOriginButtons, drumSoundButtons, drumKitButtons;
    juce::TextButton drumSaveSoundButton { "Save sound..." }, drumDeleteSoundButton { "Delete" };   // the personal library
    // The compact sound row (always there, same place and height) and the browser that opens over what lies below it
    juce::TextButton drumPrevSoundButton { "<" }, drumNextSoundButton { ">" }, drumSoundNameButton, drumBrowseButton { "Browse" };
    struct SoundBrowserBacking : juce::Component
    {
        void paint (juce::Graphics& g) override { g.fillAll (juce::Colours::white); g.setColour (juce::Colours::black); g.drawRect (getLocalBounds(), 2); }
    } soundBrowserBacking;
    bool soundBrowserOpen = false;
    juce::Label drumTypeLabel { {}, "Type" }, drumOriginLabel { {}, "From" }, drumSoundLabel { {}, "Sound" }, drumKitLabel { {}, "Kits" }, drumSoundInfoLabel;
    std::vector<juce::String> catalogueOrigins;      // the origins present in the catalogue, RawDub last
    int soundViewType = -1;                          // the type the user is browsing for soundViewVoice; -1 = follow the voice
    int soundViewVoice = -1;
    int soundViewOrigin = 0;                         // 0 = all, then index + 1 in catalogueOrigins
    int viewedSoundType() const;
    std::vector<const RawDub::CatalogueSound*> browsedSounds() const;
    void setupSoundPicker();
    void layoutSoundPicker (juce::Rectangle<int>& area);
    void refreshSoundPicker();
    void afterSoundChange();
    void pickSound (const RawDub::CatalogueSound& sound);
    void growSoundButtons (size_t count);
    void askSaveUserSound();
    void deleteUserSound();
    void setSoundBrowserOpen (bool open);
    bool browseSound (int direction);
    juce::Label drumChokeLabel { {}, "Choke" };
    std::array<juce::TextButton, 3> drumChokeButtons;             // none / A / B
    juce::TextButton drumRemoveButton { "Remove voice" };
    juce::Label drumLengthLabel { {}, "Length" };
    juce::TextButton drumLengthDownButton { "-" }, drumLengthUpButton { "+" };
    juce::Label drumLengthValue;
    juce::Label drumBankLabel { {}, "Pattern" };
    std::array<juce::TextButton, RawDub::AudioEngine::bankSize> drumBankButtons;
    juce::Label drumSharedLabel;
    juce::TextButton drumUniqueButton { "Make Unique" }, drumCopyButton { "Copy" }, drumPasteButton { "Paste" }, drumClearButton { "Clear" };
    std::vector<juce::Component*> drumsComponents;                // shown on every drum tab

    static int engineTabOf (RawDub::DrumEngine e);
    static bool isDrumTab (int tab) { return tab == 0 || tab == 3 || tab == 4 || tab == 7; }
    void setupDrumsPage();
    void hideLegacyDrumChrome();
    void layoutDrumsHead (juce::Rectangle<int>& area, ParamRow& volumeRow, CurveableParamRow& sendRow);
    void focusDrum (RawDub::VoiceId v);
    void bindDrumRows();
    void refreshDrumsPage();
    void validateDrumFocus();
    juce::String drumKeyLabel (int slot) const;
    std::array<juce::String, 16> keyLabels;
    std::unique_ptr<RawDub::PhysicalKeys::Monitor> keyMonitor;
    bool handlePadKey (const RawDub::PhysicalKeys::Event&);
    void hitPad (int slot, bool recordIt);
    RawDub::StepPattern& focusedPatternOf (RawDub::VoiceId v) { return engine.stepsAt (v, engine.getCurrentPatternIndex (v)); }
    void releaseDelayThrows();
    juce::TextButton drumRecordButton { "Rec" };
    bool drumRecording = false;
    struct Throw { bool active = false; float original = 0.0f; };
    std::array<Throw, RawDub::numDrumSlots> delayThrows;
    std::uint64_t drumBoardSignature() const;
    std::uint64_t lastDrumBoardSignature = 0;

    // Only one instrument's section is shown at a time - the others are
    // hidden entirely, never stacked. Each instrument's full set of
    // components is collected into one of these vectors (populated once,
    // in the constructor) so switching tabs is just "hide these, show
    // those" instead of touching every component individually inline.
    // currentInstrumentTab: 0=Kick, 1=Bass, 2=Skank, 3=Snare, 4=Hi-Hat, 5=Delay, 6=Song.
    // Song sits behind the same tab machinery as the six instruments for
    // reuse (show/hide, scrolling, layout-returns-height) even though it
    // isn't an instrument - it's a project-level concept, same tier as
    // Global Patterns, just reachable the same way.
    void switchInstrumentTab (int tab, bool keepScroll = false);
    // Each returns the total height it laid out its components into
    // (area.getY() after every removeFromTop call) - resized() uses this
    // to size pageContent so pageViewport's scrollbar knows exactly how
    // far there is to scroll for whichever tab is currently showing. All
    // seven take a page-content-relative area (already narrower than the
    // window - see pageContent's comment) with a generous, deliberately
    // oversized height; nothing about the row layout itself changed,
    // only where these components live (pageContent, not MainComponent
    // directly) and how much of it is actually used.
    int layoutKickSection (juce::Rectangle<int> area);

    // Sample layer + Machine stage controls (Sampler.h, DrumLayers) - one
    // instance per drum tab, same row language as the rest of the tab:
    // a Load.../Clear row naming the file, then five curve-capable rows.
    struct LayerPanel
    {
        juce::Label sampleHeading { {}, "Sample" };
        juce::Label machineHeading { {}, "Machine" };
        juce::TextButton loadButton { "Load..." };
        juce::TextButton clearButton { "Clear" };
        juce::Label nameLabel;
        std::array<CurveableParamRow, 5> rows; // Level, Tune, Synth | Bits, Crush
        RawDub::DrumLayers* layers = nullptr;
    };
    LayerPanel kickLayerPanel, snareLayerPanel, hihatLayerPanel, percLayerPanel;
    // paramIds: the instrument's own ids for SampleLevel, SampleTune, SynthLevel, Bits, Crush
    void setupLayerPanel (LayerPanel& panel, RawDub::DrumLayers& layers, std::array<int, 5> paramIds, int ownerTab,
                          std::function<RawDub::StepPattern& ()> getPattern,
                          std::function<RawDub::AudioEngine::OverrideSlots& ()> getOverrideSlots);
    void addLayerPanelComponents (LayerPanel& panel, std::vector<juce::Component*>& components);
    void layoutLayerPanel (LayerPanel& panel, juce::Rectangle<int>& area);
    void refreshLayerPanel (LayerPanel& panel);
    // A pitched instrument's sample (SampleSlot, Sampler.h): Load.../Clear
    // and the file's name - used by Skank's (and Lead's) Sampler engine.
    struct SampleRow
    {
        juce::TextButton loadButton { "Load..." };
        juce::TextButton clearButton { "Clear" };
        juce::Label nameLabel;
        RawDub::SampleSlot* slot = nullptr;
    };
    void setupSampleRow (SampleRow& row, RawDub::SampleSlot& slot);
    void refreshSampleRow (SampleRow& row);
    void layoutSampleRow (SampleRow& row, juce::Rectangle<int> area);
    // A labelled row of buttons picking one of several options (engine,
    // mode set) or firing one (presets) - same black/white language as
    // every other selector here. Newer tabs use it instead of hand-wiring
    // each button.
    struct ChoiceRow
    {
        juce::Label label;
        std::vector<std::unique_ptr<juce::TextButton>> buttons;
    };
    void setupChoiceRow (ChoiceRow& row, const juce::String& label, const juce::StringArray& names, std::function<void (int)> onPick);
    void refreshChoiceRow (ChoiceRow& row, int selected); // -1 = nothing highlighted
    void layoutChoiceRow (ChoiceRow& row, juce::Rectangle<int> area, int buttonWidth = 70);
    void layoutChoiceRowWrapped (ChoiceRow& row, juce::Rectangle<int>& area, int buttonWidth);
    void addChoiceRowComponents (ChoiceRow& row, std::vector<juce::Component*>& components);
    void setChoiceRowVisible (ChoiceRow& row, bool visible);

    // the async "Load a sample" chooser shared by every Load... button
    void chooseSample (std::function<void (const juce::File&)> onPicked);

    // shared row geometry for every tab's CurveableParamRow (label + slider, curve editor when expanded)
    void layoutCurveRowInto (CurveableParamRow& row, juce::Rectangle<int>& area);
    int layoutBassSection (juce::Rectangle<int> area);
    int layoutSkankSection (juce::Rectangle<int> area);
    int layoutSnareSection (juce::Rectangle<int> area);
    int layoutHiHatSection (juce::Rectangle<int> area);
    int layoutDelaySection (juce::Rectangle<int> area);
    int layoutSongSection (juce::Rectangle<int> area);
    int currentInstrumentTab = 0;
    std::array<juce::TextButton, 9> instrumentTabButtons; // Kick / Bass / Skank / Snare / Hi-Hat / Delay / Song
    std::vector<juce::Component*> kickComponents, bassComponents, skankComponents, snareComponents, hihatComponents, delayComponents, songComponents,
                                   percComponents, leadComponents;

    // Bass in particular has grown too tall to fit one window (curves,
    // transient modules) - every per-instrument-tab component
    // (kick/bass/skank/snare/hihat/delay's own labels/sliders/step grids/
    // curve editors) is a child of pageContent rather than of MainComponent
    // directly, and pageContent is the viewed component of pageViewport,
    // which is what actually makes the tall tabs scrollable. The
    // transport bar / Global Patterns row / instrument tab buttons stay
    // direct children of MainComponent - only the per-tab content below
    // them scrolls. pageContent's width is deliberately narrower than
    // pageViewport's (see resized()) so the scrollbar has its own gutter
    // on the right rather than overlapping the rightmost slider/value
    // box. Every slider inside pageContent has scroll-wheel-to-nudge
    // disabled (setScrollWheelEnabled(false)) - once the page itself
    // scrolls under the mouse, a slider silently eating that wheel
    // event and changing its value instead would be exactly the kind of
    // surprise this system otherwise goes out of its way to avoid.
    juce::Viewport pageViewport;
    juce::Component pageContent;

    // Kick - length selectable 4/16/32/64, shown/edited 16 steps per page,
    // same paging mechanism as Bass.
    juce::TextButton kickTriggerButton { "Trigger" };
    juce::TextButton kickClearButton { "Clear" };
    // performance mute, same black/white toggle language as
    // delayBypassButton - silences this instrument's dry output AND its
    // Delay Send both (see KickSynth::muted's own comment).
    juce::TextButton kickMuteButton { "Mute" };
    std::array<RawDub::StepButton, RawDub::numSteps> kickStepButtons;
    juce::Label kickTitleLabel { {}, "Kick" };
    // Display order, grouped under kickSectionLabels (see layoutKickSection):
    // Body: Tune, Attack, Hold, Decay | Sweep: Sweep, Sweep Time |
    // Knock: Level, Tune, Decay | Click: Level |
    // Character: Drive, Asym, Cutoff, Resonance | Delay Send
    std::array<CurveableParamRow, 25> kickCurveRows;   // ... Resonance | Sweep engine: Pitch, Noise, Noise Decay, Tail, Overtone | Delay Send
    std::array<juce::Label, 5> kickSectionLabels; // Body / Sweep / Knock / Click / Character
    // Factory presets (RawDub::kickPresets) - one button each, applied to
    // the base knobs only, see InstrumentPreset.h.
    // D2: each drum tab is a drum voice slot; this picks the engine the slot runs
    // (EditController::changeDrumEngine). The sliders below keep editing the
    // slot's original engine, so with another engine selected they are inert.
    std::array<juce::ComboBox, 4> drumEngineBoxes;
    void setupDrumEngineBoxes();
    // D3: step button rows of every voice, with the page each is showing
    struct StepRow { RawDub::VoiceId voice; std::array<RawDub::StepButton, RawDub::numSteps>* buttons; int* page; };
    std::array<StepRow, RawDub::numLegacyVoices> stepRows();
    void wireRollGestures();
    void refreshDrumEngineBoxes();
    juce::Label kickPresetLabel { {}, "Preset" };
    std::vector<std::unique_ptr<juce::TextButton>> kickPresetButtons;
    std::array<ParamRow, 1> kickPlainRows; // Volume
    juce::Label kickLengthLabel { {}, "Length" };
    std::array<juce::TextButton, 4> kickLengthButtons;
    std::array<juce::TextButton, maxPages> kickPageButtons;
    int kickViewPage = 0;

    // Instrument pattern bank - see project_raw_dub_song_architecture
    // memory. Selects which of AudioEngine::bankSize saved patterns is
    // currently live for editing/playback. 1-indexed in the UI, 0-indexed
    // internally (AudioEngine::setCurrentKickPatternIndex etc).
    juce::Label kickPatternBankLabel { {}, "Pattern" };
    std::array<juce::TextButton, RawDub::AudioEngine::bankSize> kickPatternBankButtons;

    // "Make Unique" - see AudioEngine::makeKickPatternUnique and
    // project_raw_dub_song_architecture memory (shared instrument
    // pattern lifecycle). Sharing across Global Patterns is normal and
    // often wanted; this pair only becomes visible when the current
    // Kick pattern is actually referenced by more than one, so editing
    // in the common (unshared) case stays exactly as frictionless as
    // before this existed.
    juce::Label kickSharedLabel;
    juce::TextButton kickMakeUniqueButton { "Make Unique" };
    // Copy/Paste - general-purpose "move this pattern's content to any
    // slot," see AudioEngine::copyCurrentKickPattern's comment. Paste
    // greyed out (disabled) until at least one Copy has happened.
    juce::TextButton kickCopyButton { "Copy" };
    juce::TextButton kickPasteButton { "Paste" };

    // Bass - same idea, length selectable 4/16/32/64.
    juce::TextButton bassTriggerButton { "Trigger" };
    juce::TextButton bassClearButton { "Clear" };
    juce::TextButton bassMuteButton { "Mute" }; // see kickMuteButton's comment
    std::array<RawDub::StepButton, RawDub::numSteps> bassStepButtons;
    juce::Label bassTitleLabel { {}, "Bass" };
    // Every continuous Bass param except Volume/Delay Send (see
    // ParamID.h for why) - Tune(0), Drive(1), Cutoff(2), Resonance(3),
    // Length(4), AM Depth(5), Pitch Amount(6), Pitch Decay(7), Filter
    // Amount(8), Filter Decay(9), Drive Transient Amount(10) - matches
    // BassParamID's declaration order exactly. Each row can independently
    // grow a curve editor - see CurveableParamRow.
    std::array<CurveableParamRow, 23> bassCurveRows; // BassParamID order (0..21), Delay Send (22)
    // Volume - continuously-read per-block mixing control, not a
    // trigger-time snapshot, so it doesn't fit this mechanism (see
    // ParamID.h) - headed to a future mixer page instead. Delay Send
    // used to live here too but is curve/override-capable now (see
    // bassCurveRows[11]) - it's still continuously-read per-block, but
    // resolved fresh every block via curve/override instead of a raw
    // knob read, see AudioEngine::resolveDelaySends.
    std::array<ParamRow, 1> bassPlainRows;
    // Section headings for the Transient Behaviour modules - drawn above
    // bassCurveRows[6-7] (Pitch), [8-9] (Filter), [10] (Drive), same
    // three-independent-modules layout as before, just now indexing into
    // bassCurveRows instead of the old flat bassParamRows.
    // Engines (BassSynth.h, BassEngine) + Legato + presets - SOUND_PLAN.txt
    // Phase 4. Only the rows that apply to the current engine are shown.
    juce::TextButton bassLegatoButton { "Legato" };
    juce::Label bassPresetLabel { {}, "Preset" };
    std::vector<std::unique_ptr<juce::TextButton>> bassPresetButtons;
    juce::Label bassSoundHeading { {}, "Timbre" };
    juce::Label bassMotionHeading { {}, "Note" };
    void refreshBassEngine(); // button states + which rows apply to the current engine
    std::array<juce::String, 22> bassAName;   // the engine-A names of the rows other engines rename (set at setup)
    juce::Label bassLengthLabel { {}, "Length" };
    std::array<juce::TextButton, 4> bassLengthButtons;
    std::array<juce::TextButton, maxPages> bassPageButtons;
    int bassViewPage = 0;

    juce::Label bassPatternBankLabel { {}, "Pattern" };
    std::array<juce::TextButton, RawDub::AudioEngine::bankSize> bassPatternBankButtons;

    // "Make Unique" - see kickSharedLabel above for the full explanation
    juce::Label bassSharedLabel;
    juce::TextButton bassMakeUniqueButton { "Make Unique" };
    juce::TextButton bassCopyButton { "Copy" };   // see kickCopyButton's comment
    juce::TextButton bassPasteButton { "Paste" };



    // Section-level voicing overrides - see AudioEngine::ParamOverride
    // and project_raw_dub_song_architecture memory. Off: the slider
    // edits the instrument's base value, same as every other param. On:
    // the slider instead edits the CURRENT Global Pattern's override,
    // base left untouched - so the same pattern can voice differently
    // per section without ever touching every pattern that shares it.
    // No standalone button for this - toggled by clicking the row's
    // value box (single click), see CurveableParamRow/ValueBoxSlider.
    // The value box's own colour (inverted when active) is the only
    // indicator. Refresh functions declared earlier alongside
    // CurveableParamRow (refreshOverrideControls/refreshAllOverrideControls) -
    // generic across every instrument now, not Bass-specific.

    int kickPlayheadStep = -1;
    int bassPlayheadStep = -1;

    // Skank - now sequenced like Kick/Bass (variable length, paging,
    // per-step pitch for progressions - see SkankSynth.h). Chord
    // voicing itself is deliberately still fixed (Major/Minor triad
    // shape, not arbitrary voicings) - synthesis is not finished, this
    // is about judging the instrument in musical context, not a final
    // build. Chord QUALITY (major vs minor), however, is per-step (see
    // skankChordQualityButtons) - a real limitation surfaced by actually
    // composing: alternating major/minor on a repeated root needed to
    // be sequenceable, not a manual performance.
    juce::TextButton skankTriggerButton { "Trigger" };
    juce::TextButton skankClearButton { "Clear" };
    juce::TextButton skankMuteButton { "Mute" }; // see kickMuteButton's comment
    std::array<RawDub::StepButton, RawDub::numSteps> skankStepButtons;
    juce::Label skankTitleLabel { {}, "Skank" };
    // Now only: (a) the default a newly-activated step's chord quality
    // is seeded with, (b) what an unsequenced manual Trigger hit uses -
    // no longer read by sequenced playback at all, see
    // AudioEngine::advanceStep and SkankPatternSlot::chordIsMinor.
    juce::TextButton skankMajorButton { "Major" };
    juce::TextButton skankMinorButton { "Minor" };
    // Per-step chord quality lane, one button per visible step position
    // (same pagination as skankStepButtons) - only shown for steps that
    // are actually on. Click cycles Major/Minor for that step.
    std::array<juce::TextButton, RawDub::numSteps> skankChordQualityButtons;
    void layoutSkankChordQualityLane (juce::Rectangle<int> laneRow);
    std::array<CurveableParamRow, 5> skankCurveRows; // Tune, Decay, Drive, Delay Send, SawMix
    // Skank engines (SkankSynth.h, SkankEngine) - SOUND_PLAN.txt Phase 5
    juce::Label skankEngineLabel { {}, "Engine" };
    std::array<juce::TextButton, 4> skankEngineButtons; // Classic / Sampler / FM / Organ
    juce::TextButton skankOpenButton { "Open" };
    juce::Label skankPresetLabel { {}, "Preset" };
    std::vector<std::unique_ptr<juce::TextButton>> skankPresetButtons;
    SampleRow skankSampleRow;
    std::array<CurveableParamRow, 3> skankEngineRows; // Cutoff, Resonance, Color
    void refreshSkankEngine();
    // Volume - see bassPlainRows' comment, same reasoning.
    std::array<ParamRow, 1> skankPlainRows;
    juce::Label skankLengthLabel { {}, "Length" };
    std::array<juce::TextButton, 4> skankLengthButtons;
    std::array<juce::TextButton, maxPages> skankPageButtons;
    int skankViewPage = 0;
    int skankPlayheadStep = -1;

    juce::Label skankPatternBankLabel { {}, "Pattern" };
    std::array<juce::TextButton, RawDub::AudioEngine::bankSize> skankPatternBankButtons;

    // "Make Unique" - see kickSharedLabel above for the full explanation
    juce::Label skankSharedLabel;
    juce::TextButton skankMakeUniqueButton { "Make Unique" };
    juce::TextButton skankCopyButton { "Copy" };   // see kickCopyButton's comment
    juce::TextButton skankPasteButton { "Paste" };
    void refreshPatternSharingIndicators();
    // Enables/disables every instrument's Paste button based on whether
    // that instrument's clipboard actually has content yet - called
    // after every Copy, and once at startup/project-load so a fresh
    // session (or one where nothing's been copied) doesn't offer a
    // Paste that would silently write an empty pattern.
    void refreshCopyPasteButtons();

    // Snare - noise + a small tonal body, one shared filter/envelope, see
    // SnareSynth.h. Same pattern-bank/paging mechanism as Kick - no
    // pitch (StepButton::hasPitch stays false), same as Kick.
    juce::TextButton snareTriggerButton { "Trigger" };
    juce::TextButton snareClearButton { "Clear" };
    juce::TextButton snareMuteButton { "Mute" }; // see kickMuteButton's comment
    std::array<RawDub::StepButton, RawDub::numSteps> snareStepButtons;
    juce::Label snareTitleLabel { {}, "Snare" };
    std::array<CurveableParamRow, 7> snareCurveRows; // Tune, Noise Mix, Cutoff, Resonance, Decay, Drive, Delay Send
    // Modal engine (Resonator.h) - SOUND_PLAN.txt Phase 6
    ChoiceRow snareEngineRow, snareModeRow, snarePresetRow;
    std::array<CurveableParamRow, 2> snareModalRows; // Ring, Crack
    std::array<CurveableParamRow, 2> snareSweepRows; // Drop, Drop Time (Sweep engine)
    void refreshSnareEngine();
    ChoiceRow kickEngineRow;   // Classic | Sweep
    void refreshKickEngine();
    std::array<ParamRow, 1> snarePlainRows; // Volume
    juce::Label snareLengthLabel { {}, "Length" };
    std::array<juce::TextButton, 4> snareLengthButtons;
    std::array<juce::TextButton, maxPages> snarePageButtons;
    int snareViewPage = 0;
    int snarePlayheadStep = -1;

    juce::Label snarePatternBankLabel { {}, "Pattern" };
    std::array<juce::TextButton, RawDub::AudioEngine::bankSize> snarePatternBankButtons;

    // "Make Unique" - see kickSharedLabel above for the full explanation
    juce::Label snareSharedLabel;
    juce::TextButton snareMakeUniqueButton { "Make Unique" };
    juce::TextButton snareCopyButton { "Copy" };   // see kickCopyButton's comment
    juce::TextButton snarePasteButton { "Paste" };

    // Perc - tuned percussion (PercSynth.h, Resonator.h), SOUND_PLAN.txt
    // Phase 6. Tab index 7 (shown between Hi-Hat and Delay); same
    // pattern-bank/paging mechanism as Snare, no pitch.
    juce::TextButton percTriggerButton { "Trigger" };
    juce::TextButton percClearButton { "Clear" };
    juce::TextButton percMuteButton { "Mute" };
    std::array<RawDub::StepButton, RawDub::numSteps> percStepButtons;
    juce::Label percTitleLabel { {}, "Perc" };
    std::array<CurveableParamRow, 8> percCurveRows; // Tune, Ring, Crack, Noise Mix, Decay, Drive, Cutoff, Delay Send
    ChoiceRow percModeRow, percPresetRow;
    // The Clap engine's rows share the Perc tab (the tab shows whichever the focused voice runs)
    std::array<CurveableParamRow, 8> clapCurveRows;   // Color, Hands, Spread, Body, Tail, Tail Length, Gate, Drive
    ChoiceRow clapCharacterRow;
    std::array<CurveableParamRow, 5> blockCurveRows;   // Pitch, Decay, Click, Noise, Drive (the Block engine shares the Perc tab too)
    ChoiceRow blockCharacterRow;
    std::array<CurveableParamRow, 4> shakerCurveRows;   // Color, Attack, Decay, Drive (the Shaker engine shares the Perc tab too)
    ChoiceRow shakerCharacterRow;
    std::array<CurveableParamRow, 4> hatCurveRows;   // Color, Attack, Decay, Drive (the Hat engine shares the Perc tab too)
    ChoiceRow hatCharacterRow;
    std::array<CurveableParamRow, 4> cymbalCurveRows;   // Color, Attack, Decay, Drive (the Cymbal engine shares the Perc tab too)
    ChoiceRow cymbalCharacterRow;
    std::array<ParamRow, 1> percPlainRows; // Volume
    juce::Label percLengthLabel { {}, "Length" };
    std::array<juce::TextButton, 4> percLengthButtons;
    std::array<juce::TextButton, maxPages> percPageButtons;
    int percViewPage = 0;
    int percPlayheadStep = -1;
    juce::Label percPatternBankLabel { {}, "Pattern" };
    std::array<juce::TextButton, RawDub::AudioEngine::bankSize> percPatternBankButtons;
    juce::Label percSharedLabel;
    juce::TextButton percMakeUniqueButton { "Make Unique" };
    juce::TextButton percCopyButton { "Copy" };
    juce::TextButton percPasteButton { "Paste" };
    int layoutPercSection (juce::Rectangle<int> area);
    void refreshPercModes();
    void refreshClapEngine();

    // Lead - the melody voice (LeadSynth.h), SOUND_PLAN.txt Phase 7. Tab
    // index 8 (shown after Skank). Pitch per step like Bass, on a fixed
    // two-octave view (+/-12 semitones around Tune) - no scrolling, a
    // melody lives within that span; Tune moves the whole thing.
    juce::TextButton leadTriggerButton { "Trigger" };
    juce::TextButton leadClearButton { "Clear" };
    juce::TextButton leadMuteButton { "Mute" };
    std::array<RawDub::StepButton, RawDub::numSteps> leadStepButtons;
    juce::Label leadTitleLabel { {}, "Lead" };
    // Tune, Color, Color Env, Ratio, Cutoff, Resonance, Filter Env, Attack, Length, Release, Glide, Vibrato, Vib Rate, Drive, Delay Send
    std::array<CurveableParamRow, 15> leadCurveRows;
    ChoiceRow leadEngineRow, leadPresetRow;
    juce::TextButton leadLegatoButton { "Legato" };
    SampleRow leadSampleRow;
    std::array<ParamRow, 1> leadPlainRows; // Volume
    juce::Label leadLengthLabel { {}, "Length" };
    std::array<juce::TextButton, 4> leadLengthButtons;
    std::array<juce::TextButton, maxPages> leadPageButtons;
    int leadViewPage = 0;
    int leadPlayheadStep = -1;
    juce::Label leadPatternBankLabel { {}, "Pattern" };
    std::array<juce::TextButton, RawDub::AudioEngine::bankSize> leadPatternBankButtons;
    juce::Label leadSharedLabel;
    juce::TextButton leadMakeUniqueButton { "Make Unique" };
    juce::TextButton leadCopyButton { "Copy" };
    juce::TextButton leadPasteButton { "Paste" };
    int layoutLeadSection (juce::Rectangle<int> area);
    void refreshLeadEngine();

    // Hi-Hat (closed) - noise + filter + envelope, even simpler than
    // Snare (no tonal body) - see HiHatSynth.h. Same pattern-bank/paging
    // mechanism as Kick.
    juce::TextButton hihatTriggerButton { "Trigger" };
    juce::TextButton hihatClearButton { "Clear" };
    juce::TextButton hihatMuteButton { "Mute" }; // see kickMuteButton's comment
    std::array<RawDub::StepButton, RawDub::numSteps> hihatStepButtons;
    juce::Label hihatTitleLabel { {}, "Hi-Hat" };
    std::array<CurveableParamRow, 5> hihatCurveRows; // Cutoff, Resonance, Decay, Drive, Delay Send
    std::array<ParamRow, 1> hihatPlainRows; // Volume
    juce::Label hihatLengthLabel { {}, "Length" };
    std::array<juce::TextButton, 4> hihatLengthButtons;
    std::array<juce::TextButton, maxPages> hihatPageButtons;
    int hihatViewPage = 0;
    int hihatPlayheadStep = -1;

    juce::Label hihatPatternBankLabel { {}, "Pattern" };
    std::array<juce::TextButton, RawDub::AudioEngine::bankSize> hihatPatternBankButtons;

    juce::Label hihatSharedLabel;
    juce::TextButton hihatMakeUniqueButton { "Make Unique" };
    juce::TextButton hihatCopyButton { "Copy" };   // see kickCopyButton's comment
    juce::TextButton hihatPasteButton { "Paste" };

    // Delay - a send effect on the whole mix, not a sequenced instrument
    // (see DubDelay.h) - no step grid, no pattern bank (see
    // AudioEngine::delayPattern's comment: a single curve+Length
    // container, not a bank of saved patterns). Feedback/Tone/Drive/Wet
    // are curve+override-capable, sampled by the GLOBAL step counter
    // over this Length (see ParamID.h's DelayParamID); Time stays a
    // plain slider (see its own comment on why).
    juce::Label delayTitleLabel { {}, "Delay" };
    ParamRow delayTimeRow;
    // Tempo sync - Free uses delayTimeRow, any other division ignores it
    // (the slider greys out). See DubDelay::syncDivision.
    juce::Label delaySyncLabel { {}, "Sync" };
    std::array<juce::TextButton, RawDub::DubDelay::numSyncDivisions> delaySyncButtons;
    void refreshDelaySync();
    std::array<CurveableParamRow, 4> delayCurveRows; // Feedback, Tone, Drive, Wet
    juce::TextButton delayBypassButton { "Bypass" };
    juce::Label delayLengthLabel { {}, "Length" };
    std::array<juce::TextButton, 4> delayLengthButtons;
    int delayPlayheadStep = -1;

    // Song - see project_raw_dub_song_architecture memory and
    // AudioEngine::SongSection. A project-level concept, not an
    // instrument - reuses the instrument-tab mechanism purely for
    // reachability (see currentInstrumentTab's own comment). Each row
    // is nothing but a reference to an existing Global Pattern plus a
    // repeat count plus a cosmetic label - no clips, no timeline, no
    // per-row overrides (that's what Duplicate + Make Unique on the
    // Global Pattern itself are for). Reordering is Up/Down buttons,
    // not drag-and-drop - this app has no drag interactions anywhere
    // else, and inventing one for a single feature isn't worth it.
    juce::TextButton playSongButton { "Play Song" };
    juce::TextButton addSongSectionButton { "Add Section" };
    juce::Label songStatusLabel; // "Playing: Verse (3/16)" while Song Mode is engaged, blank otherwise
    struct SongSectionRow
    {
        juce::TextButton upButton { "Up" };
        juce::TextButton downButton { "Down" };
        juce::Label labelEditor; // double-click to edit - "Intro", "Verse"... purely cosmetic
        juce::Slider globalPatternSlider; // which Global Pattern (1-16)
        juce::Slider repeatSlider; // how many times to repeat before advancing
        juce::TextButton deleteButton { "Delete" };
    };
    static constexpr int maxSongSectionRows = RawDub::AudioEngine::maxSongSections;
    std::array<SongSectionRow, maxSongSectionRows> songSectionRows;
    // cached playhead state, compared in timerCallback - only calls
    // refreshSongSection() when something actually changed, same
    // throttling already used for every step playhead in this app.
    int songPlayheadIndex = -1;
    int songPlayheadRepeats = -1;
    // Syncs every row's values/visibility to engine.song, and highlights
    // whichever row is currently playing (only while Song Mode is
    // engaged) - the section-level equivalent of the step playhead
    // every instrument tab already has.
    void refreshSongSection();

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (MainComponent)
};
