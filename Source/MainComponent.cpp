#include "MainComponent.h"
using RawDub::DrumEngine;
#include <limits>
#include "ParamText.h"
#include "CurveShapes.h"

namespace
{
struct ParamSpec
{
    const char* name;
    std::atomic<float>* param;
    double minV, maxV, step;
};

constexpr int lengthOptions[4] = { 4, 16, 32, 64 };
}

MainComponent::MainComponent()
{
    setLookAndFeel (&lookAndFeel);

    // Cmd-Z / Shift-Cmd-Z (D10). After an undo or redo the model changed
    // under the UI, so redo what a fresh edit would refresh.
    setWantsKeyboardFocus (true);
    edit.onModelChanged = [this]
    {
        // a restored pattern may be shorter than the page being viewed
        auto clampPage = [this] (RawDub::VoiceId v, int& page)
        {
            if (page * RawDub::numSteps >= edit.currentSteps (v).getActiveLength())
                page = 0;
        };
        clampPage (RawDub::VoiceId::Kick, kickViewPage);
        clampPage (RawDub::VoiceId::Bass, bassViewPage);
        clampPage (RawDub::VoiceId::Skank, skankViewPage);
        clampPage (RawDub::VoiceId::Snare, snareViewPage);
        clampPage (RawDub::VoiceId::Perc, percViewPage);
        clampPage (RawDub::VoiceId::Lead, leadViewPage);
        clampPage (RawDub::VoiceId::HiHat, hihatViewPage);
        refreshBassPitchViewport (true);
        refreshSkankPitchViewport (true);
        for (auto* row : allCurveableRows)
            refreshCurveRow (*row);
        refreshParamSlidersFromEngine();
        refreshSongSection();
        refreshStepColours();
        refreshPatternSharingIndicators();
        refreshGlobalPatternButtons();
        refreshCopyPasteButtons();
        resized();
    };

    addAndMakeVisible (playStopButton);
    playStopButton.onClick = [this]
    {
        if (engine.isPlaying())
            engine.stop();
        else
            engine.play();
    };

    addAndMakeVisible (tempoSlider);
    tempoSlider.setRange (60.0, 180.0, 1.0);
    tempoSlider.setValue (engine.getTempoBpm(), juce::dontSendNotification);
    tempoSlider.setSliderStyle (juce::Slider::LinearHorizontal);
    tempoSlider.setTextBoxStyle (juce::Slider::TextBoxRight, false, 60, 24);
    tempoSlider.onValueChange = [this] { engine.setTempoBpm (tempoSlider.getValue()); };

    addAndMakeVisible (tempoLabel);
    tempoLabel.attachToComponent (&tempoSlider, true);

    // an existing single-slot save from before multi-project support -
    // auto-load it so nothing already on disk is silently lost, and treat
    // it as the starting "current file" so a plain Save still works
    {
        auto legacyFile = RawDub::ProjectIO::getDefaultProjectFile();
        juce::String problem;
        if (legacyFile.existsAsFile())
        {
            if (RawDub::ProjectIO::load (engine, legacyFile, &problem))
                currentProjectFile = legacyFile;
            else
                juce::AlertWindow::showMessageBoxAsync (juce::MessageBoxIconType::WarningIcon, "Project not opened",
                                                        legacyFile.getFullPathName() + "\n\n" + problem);
        }
    }

    addAndMakeVisible (saveButton);
    saveButton.onClick = [this]
    {
        if (currentProjectFile != juce::File())
            RawDub::ProjectIO::save (engine, currentProjectFile);
        else
            saveAsButton.triggerClick();
    };

    addAndMakeVisible (saveAsButton);
    saveAsButton.onClick = [this]
    {
        auto initial = currentProjectFile != juce::File()
                           ? currentProjectFile
                           : RawDub::ProjectIO::getDefaultProjectFile().getParentDirectory().getChildFile ("Untitled.json");

        fileChooser = std::make_unique<juce::FileChooser> ("Save Project As...", initial, "*.json");
        fileChooser->launchAsync (juce::FileBrowserComponent::saveMode | juce::FileBrowserComponent::warnAboutOverwriting,
            [this] (const juce::FileChooser& fc)
            {
                auto file = fc.getResult();
                if (file == juce::File())
                    return;
                if (! file.hasFileExtension ("json"))
                    file = file.withFileExtension ("json");

                if (RawDub::ProjectIO::save (engine, file))
                    currentProjectFile = file;
            });
    };

    addAndMakeVisible (openButton);
    openButton.onClick = [this]
    {
        auto initial = currentProjectFile != juce::File() ? currentProjectFile : RawDub::ProjectIO::getDefaultProjectFile();

        fileChooser = std::make_unique<juce::FileChooser> ("Open Project...", initial, "*.json");
        fileChooser->launchAsync (juce::FileBrowserComponent::openMode | juce::FileBrowserComponent::canSelectFiles,
            [this] (const juce::FileChooser& fc)
            {
                auto file = fc.getResult();
                if (file == juce::File())
                    return;

                juce::String problem;
                if (! RawDub::ProjectIO::load (engine, file, &problem))
                {
                    juce::AlertWindow::showMessageBoxAsync (juce::MessageBoxIconType::WarningIcon, "Project not opened",
                                                            file.getFileName() + "\n\n" + problem);
                    return;
                }
                {
                    edit.clearHistory();
                    bassEngineMemory = {};   // the remembered engine rows belong to the project they were set in
                    currentProjectFile = file;
                    kickViewPage = 0;
                    bassViewPage = 0;
                    skankViewPage = 0;
                    snareViewPage = 0;
                    percViewPage = 0;
                    leadViewPage = 0;
                    hihatViewPage = 0;
                    engine.setCurrentGlobalPatternSlot (0);
                    tempoSlider.setValue (engine.getTempoBpm(), juce::dontSendNotification);
                    refreshBassPitchViewport (true);
                    refreshSkankPitchViewport (true);
                    // a freshly loaded project should start fully calm,
                    // regardless of whatever was expanded before loading
                    for (auto* row : allCurveableRows)
                        row->curveExpanded = false;
                    refreshParamSlidersFromEngine();
                    refreshStepColours();
                    refreshSongSection();
                    resized();
                }
            });
    };

    addAndMakeVisible (newProjectButton);
    newProjectButton.onClick = [this]
    {
        juce::NativeMessageBox::showOkCancelBox (juce::AlertWindow::WarningIcon, "New Project",
            "Start a new project? Unsaved changes will be lost.", this,
            juce::ModalCallbackFunction::create ([this] (int result)
            {
                if (result == 0)
                    return;

                engine.resetToDefaults();
                edit.clearHistory();
                bassEngineMemory = {};
                currentProjectFile = juce::File();
                kickViewPage = 0;
                bassViewPage = 0;
                skankViewPage = 0;
                snareViewPage = 0;
                percViewPage = 0;
                leadViewPage = 0;
                hihatViewPage = 0;
                engine.setCurrentGlobalPatternSlot (0);
                tempoSlider.setValue (engine.getTempoBpm(), juce::dontSendNotification);
                refreshBassPitchViewport (true);
                refreshSkankPitchViewport (true);
                // a new project should start fully calm, regardless of
                // whatever was expanded before
                for (auto* row : allCurveableRows)
                    row->curveExpanded = false;
                refreshParamSlidersFromEngine();
                refreshStepColours();
                refreshSongSection();
                resized();
            }));
    };

    // --- Global Patterns (see project_raw_dub_song_architecture memory) ---
    addAndMakeVisible (globalPatternsLabel);

    // There's always a "current" Global Pattern - editing/saving is
    // always about that one, never a mode or a target to pick (see
    // project_raw_dub_song_architecture memory).
    auto recallGlobalPatternUI = [this] (int slot)
    {
        // a manual recall is "you've taken the wheel" - Song Mode (if it
        // was driving) steps aside rather than fighting the click, same
        // precedent as every other manual-always-wins control here.
        engine.disengageSongMode();
        if (edit.recallGlobalPattern (slot))
        {
            kickViewPage = 0;
            bassViewPage = 0;
            skankViewPage = 0;
            snareViewPage = 0;
            percViewPage = 0;
            leadViewPage = 0;
            hihatViewPage = 0;
            refreshBassPitchViewport (true);
            refreshSkankPitchViewport (true);
            refreshStepColours();
            resized();
        }
        refreshAllOverrideControls(); // different section, possibly different override state - also refreshes each row's curve state (see refreshOverrideControls)
        refreshPatternSharingIndicators();
        refreshGlobalPatternButtons();
    };

    for (int i = 0; i < RawDub::AudioEngine::globalPatternBankSize; ++i)
    {
        auto& btn = globalPatternButtons[(size_t) i];
        btn.setButtonText (juce::String (i + 1));
        addAndMakeVisible (btn);
        // click = recall (if it has content) and become the pattern
        // you're now editing - always the same meaning, never a mode
        btn.onClick = [recallGlobalPatternUI, i] { recallGlobalPatternUI (i); };
    }

    addAndMakeVisible (saveGlobalPatternButton);
    saveGlobalPatternButton.onClick = [this]
    {
        edit.saveCurrentAsGlobalPattern (engine.getCurrentGlobalPatternSlot());
        refreshGlobalPatternButtons();
    };

    addAndMakeVisible (duplicateGlobalPatternButton);
    duplicateGlobalPatternButton.onClick = [this]
    {
        // branches off into the next free slot with whatever's
        // currently live, and switches editing there - doesn't touch
        // the instruments (they're already exactly what's being
        // duplicated) or the pattern it branched from. Any active
        // override on the source pattern carries over too - it's part
        // of what's currently live (the slider shows it), so the
        // duplicate should actually sound like what you branched from.
        if (edit.duplicateGlobalPattern() < 0)
            return; // bank full - nothing to duplicate into
        refreshAllOverrideControls();
        refreshPatternSharingIndicators();
        refreshGlobalPatternButtons();
    };

    addAndMakeVisible (clearGlobalPatternButton);
    clearGlobalPatternButton.onClick = [this]
    {
        edit.clearCurrentGlobalPattern();
        refreshAllOverrideControls();
        refreshGlobalPatternButtons();
    };

    // --- Instrument tabs: only one instrument's section is shown at a
    // time, not all three stacked/scrolled ---
    {
        // tab 0 is the DRUMS page; Snare / Hi-Hat / Perc (3, 4, 7) are no tabs any more: they are the
        // editor panels of whichever engine the focused drum voice has (see MainComponentDrums.cpp)
        const char* names[9] = { "Drums", "Bass", "Skank", "Snare", "Hi-Hat", "Delay", "Song", "Perc", "Lead" };
        for (int i = 0; i < 9; ++i)
        {
            auto& btn = instrumentTabButtons[(size_t) i];
            btn.setButtonText (names[i]);
            addAndMakeVisible (btn);
            btn.onClick = [this, i]
            {
                if (i == 0)
                    switchInstrumentTab (isDrumTab (currentInstrumentTab) ? currentInstrumentTab : engineTabOf (engine.getDrumEngine (focusedDrum)));
                else
                    switchInstrumentTab (i);
            };
            if (i == 3 || i == 4 || i == 7)
                btn.setVisible (false);
        }
    }

    // pageViewport/pageContent - see MainComponent.h's comment on
    // pageContent. Every component added below (Kick through Delay) is a
    // child of pageContent, not of MainComponent directly.
    addAndMakeVisible (pageViewport);
    pageViewport.setViewedComponent (&pageContent, false); // false: pageContent is a member, not owned/deleted by the Viewport
    pageViewport.setScrollBarThickness (14);

    // --- Kick ---
    pageContent.addAndMakeVisible (kickTriggerButton);
    kickTriggerButton.onClick = [this] { engine.requestManualKickTrigger(); };

    pageContent.addAndMakeVisible (kickClearButton);
    kickClearButton.onClick = [this]
    {
        edit.clearPattern (RawDub::VoiceId::Kick);
        refreshStepColours();
    };

    pageContent.addAndMakeVisible (kickMuteButton);
    kickMuteButton.onClick = [this]
    {
        bool newMuted = ! engine.mix[(size_t) RawDub::VoiceId::Kick].mute.load();
        edit.setMuted (RawDub::VoiceId::Kick, newMuted);   // the button colour follows the engine state (timerCallback)
    };

    for (int s = 0; s < RawDub::numSteps; ++s)
    {
        auto& btn = kickStepButtons[(size_t) s];
        btn.onGestureBegin = [this] { grabKeyboardFocus(); edit.beginGesture ("Step edit"); };
        btn.onGestureEnd   = [this] { edit.endGesture(); };
        pageContent.addAndMakeVisible (btn);
        // local slot s maps to (kickViewPage*numSteps + s) in the pattern -
        // read kickViewPage fresh each click, not captured, so it always
        // reflects whichever page is showing
        btn.onToggle = [this, s]
        {
            edit.toggleStep (RawDub::VoiceId::Kick, kickViewPage * RawDub::numSteps + s);
            auditionStep (RawDub::VoiceId::Kick, kickViewPage * RawDub::numSteps + s, true);   // a step switched on sounds (a step switched off is not on: silent)
            refreshStepColours();
        };
        btn.onLevelDrag = [this, s] (RawDub::StepLevel lvl)
        {
            edit.setStepLevel (RawDub::VoiceId::Kick, kickViewPage * RawDub::numSteps + s, lvl);
        };
    }

    pageContent.addAndMakeVisible (kickLengthLabel);
    for (int i = 0; i < 4; ++i)
    {
        auto& btn = kickLengthButtons[(size_t) i];
        btn.setButtonText (juce::String (lengthOptions[i]));
        pageContent.addAndMakeVisible (btn);
        btn.onClick = [this, i] { setVoiceLength (RawDub::VoiceId::Kick, lengthOptions[i], kickViewPage); };
    }

    for (int p = 0; p < maxPages; ++p)
    {
        auto& btn = kickPageButtons[(size_t) p];
        btn.setButtonText (juce::String (p * RawDub::numSteps + 1) + "-" + juce::String ((p + 1) * RawDub::numSteps));
        pageContent.addAndMakeVisible (btn);
        btn.onClick = [this, p]
        {
            kickViewPage = p;
            refreshStepColours();
        };
    }

    pageContent.addAndMakeVisible (kickPatternBankLabel);
    for (int i = 0; i < RawDub::AudioEngine::bankSize; ++i)
    {
        auto& btn = kickPatternBankButtons[(size_t) i];
        btn.setButtonText (juce::String (i + 1)); // 1-indexed display
        pageContent.addAndMakeVisible (btn);
        btn.onClick = [this, i]
        {
            edit.selectPattern (RawDub::VoiceId::Kick, i);
            kickViewPage = 0;
            refreshStepColours();
            refreshPatternSharingIndicators();
            resized();
        };
    }

    pageContent.addAndMakeVisible (kickSharedLabel);
    pageContent.addAndMakeVisible (kickMakeUniqueButton);
    kickMakeUniqueButton.onClick = [this]
    {
        edit.makeUnique (RawDub::VoiceId::Kick);
        refreshPatternSharingIndicators();
        refreshGlobalPatternButtons();
    };

    pageContent.addAndMakeVisible (kickCopyButton);
    kickCopyButton.onClick = [this]
    {
        edit.copyPattern (RawDub::VoiceId::Kick);
        refreshCopyPasteButtons();
    };
    pageContent.addAndMakeVisible (kickPasteButton);
    kickPasteButton.onClick = [this]
    {
        edit.pastePattern (RawDub::VoiceId::Kick);
        refreshStepColours();
        for (auto& row : kickCurveRows)
            refreshCurveRow (row);
        resized();
    };

    pageContent.addAndMakeVisible (kickTitleLabel);
    kickTitleLabel.setFont (juce::Font (20.0f, juce::Font::bold));

    {
        using RawDub::KickParamID;
        auto kickPattern = [this]() -> RawDub::StepPattern& { return focusedPattern(); };
        auto kickOverrides = [this]() -> RawDub::AudioEngine::OverrideSlots& { return engine.globalPatterns[(size_t) engine.getCurrentGlobalPatternSlot()].overrides[(size_t) focusedDrum]; };

        // currentInstrumentTab 0 = Kick, see switchInstrumentTab.
        // Ranges must match resolveKickVoicingOverrides in AudioEngine.cpp.
        struct KickRowSpec { const char* name; KickParamID id; double minV, maxV, step; };
        const KickRowSpec specs[] = {
            { "Tune",       KickParamID::Tune,       15.0,  120.0,   0.5 },  // Body
            { "Attack",     KickParamID::Attack,     0.0,   50.0,    0.5 },
            { "Hold",       KickParamID::Hold,       0.0,   300.0,   1.0 },
            { "Decay",      KickParamID::Decay,      10.0,  800.0,   1.0 },
            { "Sweep",      KickParamID::Sweep,      0.0,   36.0,    0.1 },  // Sweep
            { "Sweep Time", KickParamID::Punch,      5.0,   120.0,   0.5 },
            { "Level",      KickParamID::KnockLevel, 0.0,   1.0,     0.01 }, // Knock
            { "Tune",       KickParamID::KnockTune,  100.0, 800.0,   1.0 },
            { "Decay",      KickParamID::KnockDecay, 5.0,   100.0,   0.5 },
            { "Level",      KickParamID::Click,      0.0,   1.0,     0.01 }, // Click
            { "Drive",      KickParamID::Drive,      0.0,   1.0,     0.01 }, // Character
            { "Asym",       KickParamID::Asym,       0.0,   1.0,     0.01 },
            { "Cutoff",     KickParamID::Cutoff,     40.0,  10000.0, 10.0 },
            { "Resonance",  KickParamID::Resonance,  0.0,   0.95,    0.01 },
            { "Pitch",      KickParamID::SweepPitch, 20.0,  250.0,   0.5 },  // Sweep engine only
            { "Noise",      KickParamID::SweepNoise, 0.0,   1.0,     0.01 },
            { "Noise Decay", KickParamID::SweepNoiseDecay, 5.0, 300.0, 1.0 },
            { "Tail",       KickParamID::SweepTail, 0.0, 1.0, 0.01 },
            { "Overtone",   KickParamID::SweepOvertone, 1.2, 4.0, 0.01 },
            { "Overtone Lvl", KickParamID::SweepOvertoneLevel, 0.0, 0.5, 0.01 },
            { "Body Shape", KickParamID::SweepBodyShape, 1.0, 3.0, 0.01 },
            { "Overtone Len", KickParamID::SweepOvertoneDecay, 0.3, 3.0, 0.01 },
            { "Harmonics",  KickParamID::SweepHarmonics, 0.0, 0.3, 0.005 },
            { "Sub",        KickParamID::SweepSub, 0.0, 0.5, 0.005 },
        };
        // the last row (Delay Send) is voice-scope, set up below; specs holds the engine-scope rows
        static_assert (std::size (specs) + 1 == std::tuple_size<decltype (kickCurveRows)>::value);
        for (size_t i = 0; i < std::size (specs); ++i)
            setupCurveableParam (kickCurveRows[i], specs[i].name, *engine.kick.getParam (specs[i].id),
                                 specs[i].minV, specs[i].maxV, specs[i].step, (int) specs[i].id, 0, kickPattern, kickOverrides);
        setupCurveableParam (kickCurveRows[std::size (specs)], "Delay Send", engine.mix[(size_t) RawDub::VoiceId::Kick].sends[0], 0.0, 1.0, 0.01,
                             RawDub::voiceParamId (RawDub::VoiceParamID::Send0), 0, kickPattern, kickOverrides);

        const char* sectionNames[] = { "Body", "Sweep", "Knock", "Click", "Character" };
        for (size_t i = 0; i < kickSectionLabels.size(); ++i)
        {
            pageContent.addAndMakeVisible (kickSectionLabels[i]);
            kickSectionLabels[i].setText (sectionNames[i], juce::dontSendNotification);
            kickSectionLabels[i].setFont (juce::Font (14.0f, juce::Font::bold));
        }

        setupChoiceRow (kickEngineRow, "Engine", { "Classic", "Sweep" }, [this] (int i) { edit.setValue (fdv().kick.engine, i); refreshKickEngine(); });
        pageContent.addAndMakeVisible (kickPresetLabel);
        for (const auto& preset : RawDub::kickPresets())
        {
            auto button = std::make_unique<juce::TextButton> (preset.name);
            pageContent.addAndMakeVisible (*button);
            button->onClick = [this, &preset]
            {
                edit.applyPreset (fdv().kick, preset);
                for (auto& row : kickCurveRows)
                    refreshOverrideControls (row); // resyncs each slider to its (new) base value, or its override if one is active
                refreshKickEngine();
            };
            kickPresetButtons.push_back (std::move (button));
        }

        setupLayerPanel (kickLayerPanel, engine.kick.layers,
                         { RawDub::voiceParamId (RawDub::VoiceParamID::SampleLevel), RawDub::voiceParamId (RawDub::VoiceParamID::SampleTune), RawDub::voiceParamId (RawDub::VoiceParamID::SynthLevel),
                           RawDub::voiceParamId (RawDub::VoiceParamID::Bits), RawDub::voiceParamId (RawDub::VoiceParamID::Crush) },
                         0, kickPattern, kickOverrides);

        // Volume - continuously-read mixing control, plain row, see
        // kickPlainRows' comment in MainComponent.h.
        ParamSpec plainSpecs[1] = {
            { "Volume", &engine.mix[(size_t) RawDub::VoiceId::Kick].level, 0.0, 1.0, 0.01 },
        };
        for (int i = 0; i < 1; ++i)
        {
            auto& row = kickPlainRows[(size_t) i];

            pageContent.addAndMakeVisible (row.label);
            row.label.setText (plainSpecs[i].name, juce::dontSendNotification);

            pageContent.addAndMakeVisible (row.slider);
            row.slider.setSliderStyle (juce::Slider::LinearHorizontal);
            row.slider.setScrollWheelEnabled (false); // page now scrolls under the mouse - a slider must never eat that wheel event
            row.slider.setTextBoxStyle (juce::Slider::TextBoxRight, false, 70, 22);
            row.slider.setRange (plainSpecs[i].minV, plainSpecs[i].maxV, plainSpecs[i].step);
            row.slider.setValue ((double) plainSpecs[i].param->load(), juce::dontSendNotification);

            auto* param = plainSpecs[i].param;
            auto* slider = &row.slider;
            (void) param;
            row.slider.onValueChange = [this, slider] { edit.setValue (engine.mix[(size_t) focusedDrum].level, (float) slider->getValue()); };
            gestureOnDrag (row.slider);
        }
    }

    // --- Bass ---
    pageContent.addAndMakeVisible (bassTriggerButton);
    bassTriggerButton.onClick = [this] { engine.requestManualBassTrigger(); };

    pageContent.addAndMakeVisible (bassClearButton);
    bassClearButton.onClick = [this]
    {
        edit.clearPattern (RawDub::VoiceId::Bass); // also clears this pattern's curves - see StepPattern::clearAll
        refreshBassPitchViewport (true); // nothing left to show - back to the default center
        refreshStepColours();
        for (auto& row : bassCurveRows)
            refreshCurveRow (row);
        resized();
    };

    pageContent.addAndMakeVisible (bassMuteButton);
    bassMuteButton.onClick = [this]
    {
        bool newMuted = ! engine.mix[(size_t) RawDub::VoiceId::Bass].mute.load();
        edit.setMuted (RawDub::VoiceId::Bass, newMuted);   // the button colour follows the engine state (timerCallback)
    };

    for (int s = 0; s < RawDub::numSteps; ++s)
    {
        auto& btn = bassStepButtons[(size_t) s];
        btn.onGestureBegin = [this] { grabKeyboardFocus(); edit.beginGesture ("Step edit"); };
        btn.onGestureEnd   = [this] { edit.endGesture(); };
        btn.setHasPitch (true);
        pageContent.addAndMakeVisible (btn);
        btn.onToggle = [this, s]
        {
            int stepIndex = bassViewPage * RawDub::numSteps + s;
            edit.toggleStep (RawDub::VoiceId::Bass, stepIndex);
            // newly activated steps default to wherever you're currently
            // looking, not always the root - matches the existing
            // precedent that toggling on already resets level to Normal
            if (engine.bassPattern().isOn (stepIndex))
            {
                edit.setStepPitch (RawDub::VoiceId::Bass, stepIndex, bassPitchViewportMin + pitchViewportSize / 2);
                auditionStep (RawDub::VoiceId::Bass, stepIndex, true);     // hear the note you just placed
            }
            refreshStepColours();
        };
        btn.onPlaceAt = [this, s] (int offset)
        {
            int stepIndex = bassViewPage * RawDub::numSteps + s;
            edit.toggleStep (RawDub::VoiceId::Bass, stepIndex);
            if (engine.bassPattern().isOn (stepIndex))
            {
                edit.setStepPitch (RawDub::VoiceId::Bass, stepIndex, offset);
                auditionStep (RawDub::VoiceId::Bass, stepIndex, true);
            }
            refreshStepColours();
        };
        btn.onPitchDrag = [this, s] (int offset, int edgeDirection)
        {
            int stepIndex = bassViewPage * RawDub::numSteps + s;
            bassDraggingStepIndex = stepIndex;

            if (edgeDirection != 0)
            {
                // held in the edge zone - the timer takes over driving
                // both the offset and the viewport from here (see
                // tickPitchEdgeScroll/timerCallback)
                bassPitchEdgeScrollDirection = edgeDirection;
                bassPitchEdgeScrollStepIndex = stepIndex;
                return;
            }
            bassPitchEdgeScrollDirection = 0;

            edit.setStepPitch (RawDub::VoiceId::Bass, stepIndex, offset);
            auditionStep (RawDub::VoiceId::Bass, stepIndex);   // only sounds when the pitch changed since the last audition
            refreshBassGuideLines(); // reflect the live-updated pitch as you drag

            // fallback for a fast/coalesced move that jumps straight past
            // the window without ever registering inside the edge zone -
            // scroll by the minimum amount needed to keep it in view
            if (offset < bassPitchViewportMin)
                bassPitchViewportMin = offset;
            else if (offset > bassPitchViewportMin + pitchViewportSize)
                bassPitchViewportMin = offset - pitchViewportSize;
            else
                return;
            refreshBassPitchViewport (false);
        };
        btn.onPitchDragEnd = [this]
        {
            bassDraggingStepIndex = -1;
            lastAuditionedOffset[(size_t) RawDub::VoiceId::Bass] = std::numeric_limits<int>::min();   // the next drag sounds its first note again
            refreshBassGuideLines(); // hides again unless still hovering an active step
        };
        btn.onHoverChanged = [this, s] (bool entering)
        {
            bassHoveredStepIndex = entering ? (bassViewPage * RawDub::numSteps + s) : -1;
            refreshBassGuideLines();
        };
        btn.onPitchWheel = [this] (float wheelDeltaY)
        {
            // trackpad/wheel scroll over the grid, independent of dragging
            // a note - deltaY sign convention: positive = scroll up.
            // Accumulate rather than round-and-discard each event: most
            // deltas are well under 1.0, so computing a fresh
            // round(delta * scale) every single call rounds to zero
            // every time for a gentle scroll and it never goes anywhere.
            bassPitchWheelAccumulator += wheelDeltaY * 24.0f;
            int semitoneShift = (int) bassPitchWheelAccumulator;
            if (semitoneShift == 0)
                return;
            bassPitchWheelAccumulator -= (float) semitoneShift;
            bassPitchViewportMin = juce::jlimit (-RawDub::StepPattern::maxSemitoneOffset,
                                                  RawDub::StepPattern::maxSemitoneOffset - pitchViewportSize,
                                                  bassPitchViewportMin + semitoneShift);
            refreshBassPitchViewport (false);
        };
        btn.onLevelDrag = [this, s] (RawDub::StepLevel lvl)
        {
            edit.setStepLevel (RawDub::VoiceId::Bass, bassViewPage * RawDub::numSteps + s, lvl);
        };
    }

    pageContent.addAndMakeVisible (bassLengthLabel);
    for (int i = 0; i < 4; ++i)
    {
        auto& btn = bassLengthButtons[(size_t) i];
        btn.setButtonText (juce::String (lengthOptions[i]));
        pageContent.addAndMakeVisible (btn);
        btn.onClick = [this, i] { setVoiceLength (RawDub::VoiceId::Bass, lengthOptions[i], bassViewPage); };
    }

    for (int p = 0; p < maxPages; ++p)
    {
        auto& btn = bassPageButtons[(size_t) p];
        btn.setButtonText (juce::String (p * RawDub::numSteps + 1) + "-" + juce::String ((p + 1) * RawDub::numSteps));
        pageContent.addAndMakeVisible (btn);
        btn.onClick = [this, p]
        {
            bassViewPage = p;
            refreshStepColours();
        };
    }

    pageContent.addAndMakeVisible (bassPitchRangeLabel);
    bassPitchRangeLabel.setJustificationType (juce::Justification::centredRight);

    pageContent.addAndMakeVisible (bassPatternBankLabel);
    for (int i = 0; i < RawDub::AudioEngine::bankSize; ++i)
    {
        auto& btn = bassPatternBankButtons[(size_t) i];
        btn.setButtonText (juce::String (i + 1));
        pageContent.addAndMakeVisible (btn);
        btn.onClick = [this, i]
        {
            edit.selectPattern (RawDub::VoiceId::Bass, i);
            bassViewPage = 0;
            refreshBassPitchViewport (true);
            refreshStepColours();
            refreshPatternSharingIndicators();
            // curves are pattern-scoped (see StepPattern::curves) - a
            // different Bass pattern may have entirely different curves
            // active, so every row's toggle/editor visibility needs
            // resyncing, not just the step grid.
            for (auto& row : bassCurveRows)
                refreshCurveRow (row);
            resized();
        };
    }

    pageContent.addAndMakeVisible (bassSharedLabel);
    pageContent.addAndMakeVisible (bassMakeUniqueButton);
    bassMakeUniqueButton.onClick = [this]
    {
        edit.makeUnique (RawDub::VoiceId::Bass);
        refreshBassPitchViewport (true);
        refreshPatternSharingIndicators();
        refreshGlobalPatternButtons();
        for (auto& row : bassCurveRows)
            refreshCurveRow (row);
        resized();
    };

    pageContent.addAndMakeVisible (bassCopyButton);
    bassCopyButton.onClick = [this]
    {
        edit.copyPattern (RawDub::VoiceId::Bass);
        refreshCopyPasteButtons();
    };
    pageContent.addAndMakeVisible (bassPasteButton);
    bassPasteButton.onClick = [this]
    {
        edit.pastePattern (RawDub::VoiceId::Bass);
        refreshBassPitchViewport (true);
        refreshStepColours();
        for (auto& row : bassCurveRows)
            refreshCurveRow (row);
        resized();
    };

    pageContent.addAndMakeVisible (bassTitleLabel);
    bassTitleLabel.setFont (juce::Font (20.0f, juce::Font::bold));

    {
        using RawDub::BassParamID;
        // every continuous Bass param is curve+override-capable now (see
        // project_raw_dub_song_architecture memory's 2026-07-10 entries) -
        // getPattern/getOverrideSlots are the same for all eleven rows, so
        // defined once here rather than repeated per call.
        auto bassPattern = [this]() -> RawDub::StepPattern& { return engine.bassPattern(); };
        auto bassOverrides = [this]() -> RawDub::AudioEngine::OverrideSlots& { return engine.globalPatterns[(size_t) engine.getCurrentGlobalPatternSlot()].overrides[(size_t) RawDub::VoiceId::Bass]; };

        // ordered to match the signal chain: oscillator (Tune) -> Drive
        // (saturation) -> filter (Cutoff/Resonance) -> envelope (Length),
        // AM Depth, then the three Transient modules. currentInstrumentTab
        // 1 = Bass, see switchInstrumentTab.
        // the Bass parameters in BassParamID order; the six timbre ones store a normalised 0..1 value (tapers in BassV2Mapping.h)
        struct RowSpec { const char* name; BassParamID id; double minV, maxV, step; };
        const RowSpec specs[] = {
            { "Tune",        BassParamID::Tune,            30.0, 120.0,  1.0 },
            { "Weight",      BassParamID::Weight,          0.0,  1.0,    0.01 },
            { "Grit",        BassParamID::Grit,            0.0,  1.0,    0.002 },
            { "Focus",       BassParamID::Focus,           0.0,  1.0,    0.002 },
            { "Fold",        BassParamID::Fold,            0.0,  1.0,    0.002 },
            { "Metal",       BassParamID::Metal,           0.0,  1.0,    0.01 },
            { "Metal Ratio", BassParamID::MetalRatio,      1.0,  8.0,    0.01 },
            { "Instability", BassParamID::Instability,     0.0,  1.0,    0.01 },
            { "Settle",      BassParamID::Settle,         -100.0, 100.0, 1.0 },
            { "Speed",       BassParamID::Speed,           20.0, 500.0,  1.0 },
            { "Length",      BassParamID::Length,          50.0, 4000.0, 10.0 },
            { "Glide",       BassParamID::Glide,           0.0,  300.0,  1.0 },
            { "Drift",       BassParamID::Drift,           0.0,  50.0,   0.5 },
            { "Accent Metal+Fold", BassParamID::AccentMetalFold, 0.0, 1.0, 0.01 },
            { "Accent Focus",      BassParamID::AccentFocus,     0.0, 1.0, 0.01 },
            { "Accent Decay",      BassParamID::AccentDecay,     20.0, 1000.0, 1.0 },
            { "Tone",              BassParamID::Tone,            0.0,  1.0,    0.0 },
            { "Engine",            BassParamID::Engine,          0.0,  4.0,    1.0 },   // A, D, F, C, E
            { "Decay",             BassParamID::Decay,           0.0,  60.0,   0.5 },
            { "Release",           BassParamID::Release,         20.0, 400.0,  1.0 },
            { "Register Weight",   BassParamID::RegisterWeight, -1.0,  1.0,    0.01 },   // engine A: per octave above 43.65 Hz
            { "Register Grit",     BassParamID::RegisterGrit,   -1.0,  1.0,    0.01 },
        };
        static_assert (std::size (specs) == (size_t) BassParamID::Count);
        for (size_t i = 0; i < std::size (specs); ++i)
            setupCurveableParam (bassCurveRows[i], specs[i].name, *engine.bass.getParam (specs[i].id), specs[i].minV, specs[i].maxV, specs[i].step, (int) specs[i].id, 1, bassPattern, bassOverrides);
        // the 0.002 rows (Grit, Fold, Focus): Shift while dragging switches to the velocity-based fine mode (slow movement = fine steps), the value box shows three decimals and a double click types an exact value
        for (size_t i = 0; i < std::size (specs); ++i)
            if (specs[i].step < 0.005)
                bassCurveRows[i].slider.setVelocityModeParameters (1.0, 1, 0.0, true, juce::ModifierKeys::shiftModifier);
        {   // Tone: stored value is the normalised position, the slider shows and accepts Hz / kHz / "Open" (native text hooks; Shift-drag precision comes from the loop above, step 0)
            auto& toneSlider = bassCurveRows[(size_t) BassParamID::Tone].slider;
            toneSlider.textFromValueFunction = [] (double u) { return RawDub::paramtext::toneText (u); };
            toneSlider.valueFromTextFunction = [&toneSlider] (const juce::String& s) { return RawDub::paramtext::toneFromText (s, toneSlider.getValue()); };
            // Shift fine drag: JUCE's velocity mode moves ~speed^2, so slow gestures (1-3 px per event) barely move at offset 0. A floor of 0.02 gives about 0.0004 of the travel per mouse event at the slowest (0.2 sin curve, juce_Slider.cpp handleVelocityDrag), i.e. the 0.0005 step wanted in 100-250 Hz.
            toneSlider.setVelocityModeParameters (1.0, 1, 0.02, true, juce::ModifierKeys::shiftModifier);
            toneSlider.updateText();
        }
        {   // Engine: a choice by name; picking one relabels the rows that are that engine's controls (refreshBassEngine)
            auto& engineSlider = bassCurveRows[(size_t) BassParamID::Engine].slider;
            engineSlider.textFromValueFunction = [] (double v) { return RawDub::paramtext::engineName (RawDub::bassv2::engineIndexOfSlider (v)); };
            engineSlider.updateText();
            auto previous = engineSlider.onValueChange;
            engineSlider.onValueChange = [this, previous]
            {
                if (previous) previous();
                changeBassEngineRows();      // the engine's own timbre rows come back (before the labels are refreshed)
                refreshBassEngine();
            };
            // rows whose meaning and text depend on the engine: the six continuous rows and Speed
            for (auto id : { BassParamID::Weight, BassParamID::Grit, BassParamID::Focus, BassParamID::Fold, BassParamID::Metal, BassParamID::Instability, BassParamID::Speed, BassParamID::AccentMetalFold, BassParamID::AccentFocus })
            {
                auto& r = bassCurveRows[(size_t) id];
                bassAName[(size_t) id] = r.baseName;
                r.slider.textFromValueFunction = [this, id, &r] (double v)
                {
                    if (auto t = RawDub::paramtext::engineRowText (RawDub::bassv2::engineIndex (engine.bass.getParam (BassParamID::Engine)->load()), (int) id, v); t.isNotEmpty()) return t;
                    return juce::String (v, juce::jmax (0, r.slider.getNumDecimalPlacesToDisplay()));
                };
                r.slider.valueFromTextFunction = [this, id, &r] (const juce::String& s)
                {
                    if (auto v = RawDub::paramtext::engineRowFromText (RawDub::bassv2::engineIndex (engine.bass.getParam (BassParamID::Engine)->load()), (int) id, s); v >= 0.0) return v;
                    return s.trim().getDoubleValue();
                };
            }
        }
        setupCurveableParam (bassCurveRows[(size_t) BassParamID::Count], "Delay Send", engine.mix[(size_t) RawDub::VoiceId::Bass].sends[0], 0.0, 1.0, 0.01, RawDub::voiceParamId (RawDub::VoiceParamID::Send0), 1, bassPattern, bassOverrides);
        for (auto* heading : { &bassSoundHeading, &bassMotionHeading })
        {
            pageContent.addAndMakeVisible (*heading);
            heading->setFont (juce::Font (14.0f, juce::Font::bold));
        }
        pageContent.addAndMakeVisible (bassLegatoButton);
        bassLegatoButton.onClick = [this]
        {
            edit.setValue (engine.bass.legato, ! engine.bass.legato.load());
            refreshBassEngine();
        };
        pageContent.addAndMakeVisible (bassPresetLabel);
        for (const auto& preset : RawDub::bassPresets())
        {
            auto button = std::make_unique<juce::TextButton> (preset.name);
            pageContent.addAndMakeVisible (*button);
            button->onClick = [this, &preset]
            {
                rememberBassEngineRows();   // the engine you are leaving keeps its rows, whichever way you leave it
                edit.applyPreset (engine.bass, preset);
                for (auto& row : bassCurveRows)
                    refreshOverrideControls (row);
                refreshBassEngine();
            };
            bassPresetButtons.push_back (std::move (button));
        }

        // Volume - continuously-read mixing control, plain row, see
        // bassPlainRows' comment in MainComponent.h.
        ParamSpec plainSpecs[1] = {
            { "Volume", &engine.mix[(size_t) RawDub::VoiceId::Bass].level, 0.0, 1.0, 0.01 },
        };
        for (int i = 0; i < 1; ++i)
        {
            auto& row = bassPlainRows[(size_t) i];
            pageContent.addAndMakeVisible (row.label);
            row.label.setText (plainSpecs[i].name, juce::dontSendNotification);
            pageContent.addAndMakeVisible (row.slider);
            row.slider.setSliderStyle (juce::Slider::LinearHorizontal);
            row.slider.setScrollWheelEnabled (false); // page now scrolls under the mouse - a slider must never eat that wheel event
            row.slider.setTextBoxStyle (juce::Slider::TextBoxRight, false, 70, 22);
            row.slider.setRange (plainSpecs[i].minV, plainSpecs[i].maxV, plainSpecs[i].step);
            row.slider.setValue ((double) plainSpecs[i].param->load(), juce::dontSendNotification);
            auto* param = plainSpecs[i].param;
            auto* slider = &row.slider;
            row.slider.onValueChange = [this, param, slider] { edit.setValue (*param, (float) slider->getValue()); };
            gestureOnDrag (row.slider);
        }

    }

    // --- Skank (sequenced, see SkankSynth.h) ---
    pageContent.addAndMakeVisible (skankTitleLabel);
    skankTitleLabel.setFont (juce::Font (20.0f, juce::Font::bold));

    pageContent.addAndMakeVisible (skankTriggerButton);
    skankTriggerButton.onClick = [this] { engine.requestManualSkankTrigger(); };

    pageContent.addAndMakeVisible (skankClearButton);
    skankClearButton.onClick = [this]
    {
        edit.clearPattern (RawDub::VoiceId::Skank);
        refreshSkankPitchViewport (true); // nothing left to show - back to the default center
        refreshStepColours();
    };

    pageContent.addAndMakeVisible (skankMuteButton);
    skankMuteButton.onClick = [this]
    {
        bool newMuted = ! engine.mix[(size_t) RawDub::VoiceId::Skank].mute.load();
        edit.setMuted (RawDub::VoiceId::Skank, newMuted);   // the button colour follows the engine state (timerCallback)
    };

    for (int s = 0; s < RawDub::numSteps; ++s)
    {
        auto& btn = skankStepButtons[(size_t) s];
        btn.onGestureBegin = [this] { grabKeyboardFocus(); edit.beginGesture ("Step edit"); };
        btn.onGestureEnd   = [this] { edit.endGesture(); };
        btn.setHasPitch (true); // transposes the whole chord's root - see SkankSynth::triggerChord
        pageContent.addAndMakeVisible (btn);
        btn.onToggle = [this, s]
        {
            int stepIndex = skankViewPage * RawDub::numSteps + s;
            edit.toggleStep (RawDub::VoiceId::Skank, stepIndex);
            if (engine.skankPattern().isOn (stepIndex))
            {
                // newly activated steps are seeded with the current global
                // chord-quality default (see skankChordQualityButtons/
                // skankMajorButton) and default to wherever you're
                // currently looking pitch-wise, not always the root
                edit.setSkankChordMinor (stepIndex, engine.skank.minorChord.load());
                edit.setStepPitch (RawDub::VoiceId::Skank, stepIndex, skankPitchViewportMin + pitchViewportSize / 2);
                auditionStep (RawDub::VoiceId::Skank, stepIndex, true);
            }
            refreshStepColours();
        };
        btn.onPlaceAt = [this, s] (int offset)
        {
            int stepIndex = skankViewPage * RawDub::numSteps + s;
            edit.toggleStep (RawDub::VoiceId::Skank, stepIndex);
            if (engine.skankPattern().isOn (stepIndex))
            {
                edit.setSkankChordMinor (stepIndex, engine.skank.minorChord.load());   // seeded with the global chord quality, as onToggle does
                edit.setStepPitch (RawDub::VoiceId::Skank, stepIndex, offset);
                auditionStep (RawDub::VoiceId::Skank, stepIndex, true);
            }
            refreshStepColours();
        };
        btn.onPitchDrag = [this, s] (int offset, int edgeDirection)
        {
            int stepIndex = skankViewPage * RawDub::numSteps + s;
            skankDraggingStepIndex = stepIndex;

            if (edgeDirection != 0)
            {
                skankPitchEdgeScrollDirection = edgeDirection;
                skankPitchEdgeScrollStepIndex = stepIndex;
                return;
            }
            skankPitchEdgeScrollDirection = 0;

            edit.setStepPitch (RawDub::VoiceId::Skank, stepIndex, offset);
            auditionStep (RawDub::VoiceId::Skank, stepIndex);
            refreshSkankGuideLines();

            if (offset < skankPitchViewportMin)
                skankPitchViewportMin = offset;
            else if (offset > skankPitchViewportMin + pitchViewportSize)
                skankPitchViewportMin = offset - pitchViewportSize;
            else
                return;
            refreshSkankPitchViewport (false);
        };
        btn.onPitchDragEnd = [this]
        {
            skankDraggingStepIndex = -1;
            lastAuditionedOffset[(size_t) RawDub::VoiceId::Skank] = std::numeric_limits<int>::min();
            refreshSkankGuideLines();
        };
        btn.onHoverChanged = [this, s] (bool entering)
        {
            skankHoveredStepIndex = entering ? (skankViewPage * RawDub::numSteps + s) : -1;
            refreshSkankGuideLines();
        };
        btn.onPitchWheel = [this] (float wheelDeltaY)
        {
            skankPitchWheelAccumulator += wheelDeltaY * 24.0f;
            int semitoneShift = (int) skankPitchWheelAccumulator;
            if (semitoneShift == 0)
                return;
            skankPitchWheelAccumulator -= (float) semitoneShift;
            skankPitchViewportMin = juce::jlimit (-RawDub::StepPattern::maxSemitoneOffset,
                                                   RawDub::StepPattern::maxSemitoneOffset - pitchViewportSize,
                                                   skankPitchViewportMin + semitoneShift);
            refreshSkankPitchViewport (false);
        };
        btn.onLevelDrag = [this, s] (RawDub::StepLevel lvl)
        {
            edit.setStepLevel (RawDub::VoiceId::Skank, skankViewPage * RawDub::numSteps + s, lvl);
        };
    }

    // per-step chord quality lane - click cycles Major/Minor for that step
    for (int s = 0; s < RawDub::numSteps; ++s)
    {
        auto& btn = skankChordQualityButtons[(size_t) s];
        pageContent.addAndMakeVisible (btn);
        btn.onClick = [this, s]
        {
            int stepIndex = skankViewPage * RawDub::numSteps + s;
            bool minor = engine.skankPatternSlot().getChordIsMinor (stepIndex);
            edit.setSkankChordMinor (stepIndex, ! minor);
            refreshStepColours();
        };
    }

    pageContent.addAndMakeVisible (skankLengthLabel);
    for (int i = 0; i < 4; ++i)
    {
        auto& btn = skankLengthButtons[(size_t) i];
        btn.setButtonText (juce::String (lengthOptions[i]));
        pageContent.addAndMakeVisible (btn);
        btn.onClick = [this, i] { setVoiceLength (RawDub::VoiceId::Skank, lengthOptions[i], skankViewPage); };
    }

    for (int p = 0; p < maxPages; ++p)
    {
        auto& btn = skankPageButtons[(size_t) p];
        btn.setButtonText (juce::String (p * RawDub::numSteps + 1) + "-" + juce::String ((p + 1) * RawDub::numSteps));
        pageContent.addAndMakeVisible (btn);
        btn.onClick = [this, p]
        {
            skankViewPage = p;
            refreshStepColours();
        };
    }

    pageContent.addAndMakeVisible (skankPitchRangeLabel);
    skankPitchRangeLabel.setJustificationType (juce::Justification::centredRight);

    pageContent.addAndMakeVisible (skankPatternBankLabel);
    for (int i = 0; i < RawDub::AudioEngine::bankSize; ++i)
    {
        auto& btn = skankPatternBankButtons[(size_t) i];
        btn.setButtonText (juce::String (i + 1));
        pageContent.addAndMakeVisible (btn);
        btn.onClick = [this, i]
        {
            edit.selectPattern (RawDub::VoiceId::Skank, i);
            skankViewPage = 0;
            refreshSkankPitchViewport (true);
            refreshStepColours();
            refreshPatternSharingIndicators();
            // curves are pattern-scoped (see StepPattern::curves) - a
            // different Skank pattern may have entirely different curves
            // active, so every row's toggle/editor visibility needs
            // resyncing, not just the step grid (see bassPatternBankButtons
            // for the same reasoning).
            for (auto& row : skankCurveRows)
                refreshCurveRow (row);
            resized();
        };
    }

    pageContent.addAndMakeVisible (skankSharedLabel);
    pageContent.addAndMakeVisible (skankMakeUniqueButton);
    skankMakeUniqueButton.onClick = [this]
    {
        edit.makeUnique (RawDub::VoiceId::Skank);
        refreshSkankPitchViewport (true);
        refreshPatternSharingIndicators();
        refreshGlobalPatternButtons();
        for (auto& row : skankCurveRows)
            refreshCurveRow (row);
        resized();
    };

    pageContent.addAndMakeVisible (skankCopyButton);
    skankCopyButton.onClick = [this]
    {
        edit.copyPattern (RawDub::VoiceId::Skank);
        refreshCopyPasteButtons();
    };
    pageContent.addAndMakeVisible (skankPasteButton);
    skankPasteButton.onClick = [this]
    {
        edit.pastePattern (RawDub::VoiceId::Skank);
        refreshSkankPitchViewport (true);
        refreshStepColours();
        for (auto& row : skankCurveRows)
            refreshCurveRow (row);
        resized();
    };

    pageContent.addAndMakeVisible (skankMajorButton);
    pageContent.addAndMakeVisible (skankMinorButton);
    skankMajorButton.setClickingTogglesState (true);
    skankMinorButton.setClickingTogglesState (true);
    skankMajorButton.setRadioGroupId (6001);
    skankMinorButton.setRadioGroupId (6001);
    skankMajorButton.setToggleState (true, juce::dontSendNotification);
    skankMajorButton.onClick = [this] { edit.setValue (engine.skank.minorChord, false); };
    skankMinorButton.onClick = [this] { edit.setValue (engine.skank.minorChord, true); };

    {
        using RawDub::SkankParamID;
        auto skankPattern = [this]() -> RawDub::StepPattern& { return engine.skankPattern(); };
        auto skankOverrides = [this]() -> RawDub::AudioEngine::OverrideSlots& { return engine.globalPatterns[(size_t) engine.getCurrentGlobalPatternSlot()].overrides[(size_t) RawDub::VoiceId::Skank]; };

        // currentInstrumentTab 2 = Skank, see switchInstrumentTab.
        setupCurveableParam (skankCurveRows[0], "Tune",  engine.skank.tuneHz,  200.0, 800.0, 1.0,  (int) SkankParamID::Tune,  2, skankPattern, skankOverrides);
        setupCurveableParam (skankCurveRows[1], "Decay", engine.skank.decayMs, 30.0, 500.0, 1.0,  (int) SkankParamID::Decay, 2, skankPattern, skankOverrides);
        setupCurveableParam (skankCurveRows[2], "Drive", engine.skank.drive,   0.0,  1.0,   0.01, (int) SkankParamID::Drive, 2, skankPattern, skankOverrides);
        setupCurveableParam (skankCurveRows[3], "Delay Send", engine.mix[(size_t) RawDub::VoiceId::Skank].sends[0], 0.0, 1.0, 0.01, RawDub::voiceParamId (RawDub::VoiceParamID::Send0), 2, skankPattern, skankOverrides);
        setupCurveableParam (skankCurveRows[4], "SawMix", engine.skank.sawMix, 0.0, 1.0, 0.01, (int) SkankParamID::SawMix, 2, skankPattern, skankOverrides);
        // ranges must match resolveSkankVoicingOverrides
        setupCurveableParam (skankEngineRows[0], "Cutoff",    engine.skank.cutoffHz,  200.0, 20000.0, 10.0, (int) SkankParamID::Cutoff,    2, skankPattern, skankOverrides);
        setupCurveableParam (skankEngineRows[1], "Resonance", engine.skank.resonance, 0.0,   0.95,    0.01, (int) SkankParamID::Resonance, 2, skankPattern, skankOverrides);
        setupCurveableParam (skankEngineRows[2], "Color",     engine.skank.color,     0.0,   1.0,     0.01, (int) SkankParamID::Color,     2, skankPattern, skankOverrides);

        pageContent.addAndMakeVisible (skankEngineLabel);
        const char* skankEngineNames[] = { "Classic", "Sampler", "FM", "Organ" };
        for (int i = 0; i < (int) skankEngineButtons.size(); ++i)
        {
            auto& btn = skankEngineButtons[(size_t) i];
            btn.setButtonText (skankEngineNames[i]);
            pageContent.addAndMakeVisible (btn);
            btn.onClick = [this, i]
            {
                edit.setValue (engine.skank.engine, i);
                refreshSkankEngine();
            };
        }
        pageContent.addAndMakeVisible (skankOpenButton);
        skankOpenButton.onClick = [this]
        {
            edit.setValue (engine.skank.openVoicing, ! engine.skank.openVoicing.load());
            refreshSkankEngine();
        };
        pageContent.addAndMakeVisible (skankPresetLabel);
        for (const auto& preset : RawDub::skankPresets())
        {
            auto button = std::make_unique<juce::TextButton> (preset.name);
            pageContent.addAndMakeVisible (*button);
            button->onClick = [this, &preset]
            {
                edit.applyPreset (engine.skank, preset);
                for (auto& row : skankCurveRows)
                    refreshOverrideControls (row);
                for (auto& row : skankEngineRows)
                    refreshOverrideControls (row);
                refreshSkankEngine();
            };
            skankPresetButtons.push_back (std::move (button));
        }
        setupSampleRow (skankSampleRow, engine.skank.sample);

        // Volume - continuously-read mixing control, plain row, see
        // skankPlainRows' comment in MainComponent.h.
        ParamSpec plainSpecs[1] = {
            { "Volume", &engine.mix[(size_t) RawDub::VoiceId::Skank].level, 0.0, 1.0, 0.01 },
        };
        for (int i = 0; i < 1; ++i)
        {
            auto& row = skankPlainRows[(size_t) i];

            pageContent.addAndMakeVisible (row.label);
            row.label.setText (plainSpecs[i].name, juce::dontSendNotification);

            pageContent.addAndMakeVisible (row.slider);
            row.slider.setSliderStyle (juce::Slider::LinearHorizontal);
            row.slider.setScrollWheelEnabled (false);
            row.slider.setTextBoxStyle (juce::Slider::TextBoxRight, false, 70, 22);
            row.slider.setRange (plainSpecs[i].minV, plainSpecs[i].maxV, plainSpecs[i].step);
            row.slider.setValue ((double) plainSpecs[i].param->load(), juce::dontSendNotification);

            auto* param = plainSpecs[i].param;
            auto* slider = &row.slider;
            row.slider.onValueChange = [this, param, slider] { edit.setValue (*param, (float) slider->getValue()); };
            gestureOnDrag (row.slider);
        }
    }

    // --- Snare ---
    pageContent.addAndMakeVisible (snareTriggerButton);
    snareTriggerButton.onClick = [this] { engine.requestManualSnareTrigger(); };

    pageContent.addAndMakeVisible (snareClearButton);
    snareClearButton.onClick = [this]
    {
        edit.clearPattern (RawDub::VoiceId::Snare);
        refreshStepColours();
    };

    pageContent.addAndMakeVisible (snareMuteButton);
    snareMuteButton.onClick = [this]
    {
        bool newMuted = ! engine.mix[(size_t) RawDub::VoiceId::Snare].mute.load();
        edit.setMuted (RawDub::VoiceId::Snare, newMuted);   // the button colour follows the engine state (timerCallback)
    };

    for (int s = 0; s < RawDub::numSteps; ++s)
    {
        auto& btn = snareStepButtons[(size_t) s];
        btn.onGestureBegin = [this] { grabKeyboardFocus(); edit.beginGesture ("Step edit"); };
        btn.onGestureEnd   = [this] { edit.endGesture(); };
        pageContent.addAndMakeVisible (btn);
        btn.onToggle = [this, s]
        {
            edit.toggleStep (RawDub::VoiceId::Snare, snareViewPage * RawDub::numSteps + s);
            auditionStep (RawDub::VoiceId::Snare, snareViewPage * RawDub::numSteps + s, true);   // a step switched on sounds (a step switched off is not on: silent)
            refreshStepColours();
        };
        btn.onLevelDrag = [this, s] (RawDub::StepLevel lvl)
        {
            edit.setStepLevel (RawDub::VoiceId::Snare, snareViewPage * RawDub::numSteps + s, lvl);
        };
    }

    pageContent.addAndMakeVisible (snareLengthLabel);
    for (int i = 0; i < 4; ++i)
    {
        auto& btn = snareLengthButtons[(size_t) i];
        btn.setButtonText (juce::String (lengthOptions[i]));
        pageContent.addAndMakeVisible (btn);
        btn.onClick = [this, i] { setVoiceLength (RawDub::VoiceId::Snare, lengthOptions[i], snareViewPage); };
    }

    for (int p = 0; p < maxPages; ++p)
    {
        auto& btn = snarePageButtons[(size_t) p];
        btn.setButtonText (juce::String (p * RawDub::numSteps + 1) + "-" + juce::String ((p + 1) * RawDub::numSteps));
        pageContent.addAndMakeVisible (btn);
        btn.onClick = [this, p]
        {
            snareViewPage = p;
            refreshStepColours();
        };
    }

    pageContent.addAndMakeVisible (snarePatternBankLabel);
    for (int i = 0; i < RawDub::AudioEngine::bankSize; ++i)
    {
        auto& btn = snarePatternBankButtons[(size_t) i];
        btn.setButtonText (juce::String (i + 1));
        pageContent.addAndMakeVisible (btn);
        btn.onClick = [this, i]
        {
            edit.selectPattern (RawDub::VoiceId::Snare, i);
            snareViewPage = 0;
            refreshStepColours();
            refreshPatternSharingIndicators();
            resized();
        };
    }

    pageContent.addAndMakeVisible (snareSharedLabel);
    pageContent.addAndMakeVisible (snareMakeUniqueButton);
    snareMakeUniqueButton.onClick = [this]
    {
        edit.makeUnique (RawDub::VoiceId::Snare);
        refreshPatternSharingIndicators();
        refreshGlobalPatternButtons();
    };

    pageContent.addAndMakeVisible (snareCopyButton);
    snareCopyButton.onClick = [this]
    {
        edit.copyPattern (RawDub::VoiceId::Snare);
        refreshCopyPasteButtons();
    };
    pageContent.addAndMakeVisible (snarePasteButton);
    snarePasteButton.onClick = [this]
    {
        edit.pastePattern (RawDub::VoiceId::Snare);
        refreshStepColours();
        for (auto& row : snareCurveRows)
            refreshCurveRow (row);
        resized();
    };

    pageContent.addAndMakeVisible (snareTitleLabel);
    snareTitleLabel.setFont (juce::Font (20.0f, juce::Font::bold));

    {
        using RawDub::SnareParamID;
        auto snarePattern = [this]() -> RawDub::StepPattern& { return focusedPattern(); };
        auto snareOverrides = [this]() -> RawDub::AudioEngine::OverrideSlots& { return engine.globalPatterns[(size_t) engine.getCurrentGlobalPatternSlot()].overrides[(size_t) focusedDrum]; };

        // currentInstrumentTab 3 = Snare, see switchInstrumentTab.
        setupCurveableParam (snareCurveRows[0], "Tune",      engine.snare.tuneHz,    50.0,  500.0,  1.0,  (int) SnareParamID::Tune,      3, snarePattern, snareOverrides);
        setupCurveableParam (snareCurveRows[1], "Noise Mix", engine.snare.noiseMix,  0.0,   1.0,    0.01, (int) SnareParamID::NoiseMix,  3, snarePattern, snareOverrides);
        setupCurveableParam (snareCurveRows[2], "Cutoff",    engine.snare.cutoffHz,  200.0, 8000.0, 10.0, (int) SnareParamID::Cutoff,    3, snarePattern, snareOverrides);
        setupCurveableParam (snareCurveRows[3], "Resonance", engine.snare.resonance, 0.0,   0.95,   0.01, (int) SnareParamID::Resonance, 3, snarePattern, snareOverrides);
        setupCurveableParam (snareCurveRows[4], "Decay",     engine.snare.decayMs,   30.0,  500.0,  1.0,  (int) SnareParamID::Decay,     3, snarePattern, snareOverrides);
        setupCurveableParam (snareCurveRows[5], "Drive",     engine.snare.drive,     0.0,   1.0,    0.01, (int) SnareParamID::Drive,     3, snarePattern, snareOverrides);
        setupCurveableParam (snareCurveRows[6], "Delay Send", engine.mix[(size_t) RawDub::VoiceId::Snare].sends[0], 0.0,  1.0,    0.01, RawDub::voiceParamId (RawDub::VoiceParamID::Send0), 3, snarePattern, snareOverrides);
        // ranges must match resolveSnareVoicingOverrides
        setupCurveableParam (snareModalRows[0], "Ring",  engine.snare.ringMs, 5.0, 1500.0, 1.0,  (int) SnareParamID::Ring,  3, snarePattern, snareOverrides);
        setupCurveableParam (snareModalRows[1], "Crack", engine.snare.crack,  0.0, 1.0,    0.01, (int) SnareParamID::Crack, 3, snarePattern, snareOverrides);
        setupCurveableParam (snareSweepRows[0], "Drop",      engine.snare.dropSt, 0.0, 24.0,  0.1, (int) SnareParamID::Drop,     3, snarePattern, snareOverrides);
        setupCurveableParam (snareSweepRows[1], "Drop Time", engine.snare.dropMs, 5.0, 400.0, 1.0, (int) SnareParamID::DropTime, 3, snarePattern, snareOverrides);
        setupChoiceRow (snareEngineRow, "Engine", { "Classic", "Modal", "Sweep" }, [this] (int i) { edit.setValue (fdv().snare.engine, i); refreshSnareEngine(); });
        juce::StringArray modeNames;
        for (const auto& set : RawDub::modeSets)
            modeNames.add (set.name);
        setupChoiceRow (snareModeRow, "Modes", modeNames, [this] (int i) { edit.setValue (fdv().snare.modeSet, i); refreshSnareEngine(); });
        juce::StringArray snarePresetNames;
        for (const auto& preset : RawDub::snarePresets())
            snarePresetNames.add (preset.name);
        setupChoiceRow (snarePresetRow, "Preset", snarePresetNames, [this] (int i)
        {
            edit.applyPreset (fdv().snare, RawDub::snarePresets()[(size_t) i]);
            for (auto& row : snareCurveRows)
                refreshOverrideControls (row);
            for (auto& row : snareModalRows)
                refreshOverrideControls (row);
            for (auto& row : snareSweepRows)
                refreshOverrideControls (row);
            refreshSnareEngine();
        });
        setupLayerPanel (snareLayerPanel, engine.snare.layers,
                         { RawDub::voiceParamId (RawDub::VoiceParamID::SampleLevel), RawDub::voiceParamId (RawDub::VoiceParamID::SampleTune), RawDub::voiceParamId (RawDub::VoiceParamID::SynthLevel),
                           RawDub::voiceParamId (RawDub::VoiceParamID::Bits), RawDub::voiceParamId (RawDub::VoiceParamID::Crush) },
                         3, snarePattern, snareOverrides);

        // Volume - continuously-read mixing control, plain row, see
        // snarePlainRows' comment in MainComponent.h.
        ParamSpec plainSpecs[1] = {
            { "Volume", &engine.mix[(size_t) RawDub::VoiceId::Snare].level, 0.0, 1.0, 0.01 },
        };
        for (int i = 0; i < 1; ++i)
        {
            auto& row = snarePlainRows[(size_t) i];

            pageContent.addAndMakeVisible (row.label);
            row.label.setText (plainSpecs[i].name, juce::dontSendNotification);

            pageContent.addAndMakeVisible (row.slider);
            row.slider.setSliderStyle (juce::Slider::LinearHorizontal);
            row.slider.setScrollWheelEnabled (false);
            row.slider.setTextBoxStyle (juce::Slider::TextBoxRight, false, 70, 22);
            row.slider.setRange (plainSpecs[i].minV, plainSpecs[i].maxV, plainSpecs[i].step);
            row.slider.setValue ((double) plainSpecs[i].param->load(), juce::dontSendNotification);

            auto* param = plainSpecs[i].param;
            auto* slider = &row.slider;
            (void) param;
            row.slider.onValueChange = [this, slider] { edit.setValue (engine.mix[(size_t) focusedDrum].level, (float) slider->getValue()); };
            gestureOnDrag (row.slider);
        }
    }

    // --- Perc (tuned percussion, Phase 6) ---
    pageContent.addAndMakeVisible (percTriggerButton);
    percTriggerButton.onClick = [this] { engine.requestManualPercTrigger(); };

    pageContent.addAndMakeVisible (percClearButton);
    percClearButton.onClick = [this]
    {
        edit.clearPattern (RawDub::VoiceId::Perc);
        refreshStepColours();
    };

    pageContent.addAndMakeVisible (percMuteButton);
    percMuteButton.onClick = [this]
    {
        bool newMuted = ! engine.mix[(size_t) RawDub::VoiceId::Perc].mute.load();
        edit.setMuted (RawDub::VoiceId::Perc, newMuted);   // the button colour follows the engine state (timerCallback)
    };

    for (int s = 0; s < RawDub::numSteps; ++s)
    {
        auto& btn = percStepButtons[(size_t) s];
        btn.onGestureBegin = [this] { grabKeyboardFocus(); edit.beginGesture ("Step edit"); };
        btn.onGestureEnd   = [this] { edit.endGesture(); };
        pageContent.addAndMakeVisible (btn);
        btn.onToggle = [this, s]
        {
            edit.toggleStep (RawDub::VoiceId::Perc, percViewPage * RawDub::numSteps + s);
            auditionStep (RawDub::VoiceId::Perc, percViewPage * RawDub::numSteps + s, true);   // a step switched on sounds (a step switched off is not on: silent)
            refreshStepColours();
        };
        btn.onLevelDrag = [this, s] (RawDub::StepLevel lvl)
        {
            edit.setStepLevel (RawDub::VoiceId::Perc, percViewPage * RawDub::numSteps + s, lvl);
        };
    }

    pageContent.addAndMakeVisible (percLengthLabel);
    for (int i = 0; i < 4; ++i)
    {
        auto& btn = percLengthButtons[(size_t) i];
        btn.setButtonText (juce::String (lengthOptions[i]));
        pageContent.addAndMakeVisible (btn);
        btn.onClick = [this, i] { setVoiceLength (RawDub::VoiceId::Perc, lengthOptions[i], percViewPage); };
    }

    for (int p = 0; p < maxPages; ++p)
    {
        auto& btn = percPageButtons[(size_t) p];
        btn.setButtonText (juce::String (p * RawDub::numSteps + 1) + "-" + juce::String ((p + 1) * RawDub::numSteps));
        pageContent.addAndMakeVisible (btn);
        btn.onClick = [this, p]
        {
            percViewPage = p;
            refreshStepColours();
        };
    }

    pageContent.addAndMakeVisible (percPatternBankLabel);
    for (int i = 0; i < RawDub::AudioEngine::bankSize; ++i)
    {
        auto& btn = percPatternBankButtons[(size_t) i];
        btn.setButtonText (juce::String (i + 1));
        pageContent.addAndMakeVisible (btn);
        btn.onClick = [this, i]
        {
            edit.selectPattern (RawDub::VoiceId::Perc, i);
            percViewPage = 0;
            refreshStepColours();
            refreshPatternSharingIndicators();
            resized();
        };
    }

    pageContent.addAndMakeVisible (percSharedLabel);
    pageContent.addAndMakeVisible (percMakeUniqueButton);
    percMakeUniqueButton.onClick = [this]
    {
        edit.makeUnique (RawDub::VoiceId::Perc);
        refreshPatternSharingIndicators();
        refreshGlobalPatternButtons();
    };

    pageContent.addAndMakeVisible (percCopyButton);
    percCopyButton.onClick = [this]
    {
        edit.copyPattern (RawDub::VoiceId::Perc);
        refreshCopyPasteButtons();
    };
    pageContent.addAndMakeVisible (percPasteButton);
    percPasteButton.onClick = [this]
    {
        edit.pastePattern (RawDub::VoiceId::Perc);
        refreshStepColours();
        for (auto& row : percCurveRows)
            refreshCurveRow (row);
        resized();
    };

    pageContent.addAndMakeVisible (percTitleLabel);
    percTitleLabel.setFont (juce::Font (20.0f, juce::Font::bold));

    {
        using RawDub::PercParamID;
        auto percPattern = [this]() -> RawDub::StepPattern& { return focusedPattern(); };
        auto percOverrides = [this]() -> RawDub::AudioEngine::OverrideSlots& { return engine.globalPatterns[(size_t) engine.getCurrentGlobalPatternSlot()].overrides[(size_t) focusedDrum]; };

        // currentInstrumentTab 7 = Perc. Ranges must match resolvePercVoicingOverrides.
        struct PercRowSpec { const char* name; PercParamID id; double minV, maxV, step; };
        const PercRowSpec specs[] = {
            { "Tune",       PercParamID::Tune,      60.0,  4000.0,  1.0 },
            { "Ring",       PercParamID::Ring,      3.0,   1500.0,  0.5 },
            { "Crack",      PercParamID::Crack,     0.0,   1.0,     0.01 },
            { "Noise Mix",  PercParamID::NoiseMix,  0.0,   1.0,     0.01 },
            { "Decay",      PercParamID::Decay,     5.0,   500.0,   1.0 },
            { "Drive",      PercParamID::Drive,     0.0,   1.0,     0.01 },
            { "Cutoff",     PercParamID::Cutoff,    200.0, 20000.0, 10.0 },
        };
        // the last row (Delay Send) is voice-scope, set up below; specs holds the engine-scope rows
        static_assert (std::size (specs) + 1 == std::tuple_size<decltype (percCurveRows)>::value);
        for (size_t i = 0; i < std::size (specs); ++i)
            setupCurveableParam (percCurveRows[i], specs[i].name, *engine.perc.getParam (specs[i].id),
                                 specs[i].minV, specs[i].maxV, specs[i].step, (int) specs[i].id, 7, percPattern, percOverrides);
        setupCurveableParam (percCurveRows[std::size (specs)], "Delay Send", engine.mix[(size_t) RawDub::VoiceId::Perc].sends[0], 0.0, 1.0, 0.01,
                             RawDub::voiceParamId (RawDub::VoiceParamID::Send0), 7, percPattern, percOverrides);

        juce::StringArray modeNames;
        for (const auto& set : RawDub::modeSets)
            modeNames.add (set.name);
        setupChoiceRow (percModeRow, "Modes", modeNames, [this] (int i) { edit.setValue (fdv().perc.modeSet, i); refreshPercModes(); });
        juce::StringArray percPresetNames;
        for (const auto& preset : RawDub::percPresets())
            percPresetNames.add (preset.name);
        setupChoiceRow (percPresetRow, "Preset", percPresetNames, [this] (int i)
        {
            edit.applyPreset (fdv().perc, RawDub::percPresets()[(size_t) i]);
            for (auto& row : percCurveRows)
                refreshOverrideControls (row);
            refreshPercModes();
        });

        {
            using RawDub::ClapParamID;
            struct ClapRowSpec { const char* name; ClapParamID id; double minV, maxV, step; };
            const ClapRowSpec clapSpecs[] = {
                { "Color",       ClapParamID::Color,   -1.0, 1.0,   0.01 },
                { "Hands",       ClapParamID::Hands,   1.0,  6.0,   1.0 },
                { "Spread",      ClapParamID::Spread,  3.0,  25.0,  0.1 },
                { "Body",        ClapParamID::Body,    1.0,  20.0,  0.1 },
                { "Tail",        ClapParamID::Tail,    0.0,  1.0,   0.01 },
                { "Tail Length", ClapParamID::TailLen, 10.0, 400.0, 1.0 },
                { "Gate",        ClapParamID::Gate,    40.0, 500.0, 1.0 },
                { "Drive",       ClapParamID::Drive,   0.0,  1.0,   0.01 },
            };
            static_assert (std::size (clapSpecs) == std::tuple_size<decltype (clapCurveRows)>::value);
            for (size_t i = 0; i < std::size (clapSpecs); ++i)
            {
                setupCurveableParam (clapCurveRows[i], clapSpecs[i].name, *engine.drumSlot (RawDub::VoiceId::Perc).clap.getParam (clapSpecs[i].id),
                                     clapSpecs[i].minV, clapSpecs[i].maxV, clapSpecs[i].step, (int) clapSpecs[i].id, 7, percPattern, percOverrides);
                clapCurveRows[i].hidden = true;   // until the focused voice runs the Clap engine
            }
            setupChoiceRow (clapCharacterRow, "Character", { "Clap", "Gated" }, [this] (int i) { edit.setValue (fdv().clap.character, i); refreshClapEngine(); });
            juce::StringArray clapPresetNames;
            for (const auto& preset : RawDub::clapPresets())
                clapPresetNames.add (preset.name);
            setupChoiceRow (clapPresetRow, "Preset", clapPresetNames, [this] (int i)
            {
                edit.applyPreset (fdv().clap, RawDub::clapPresets()[(size_t) i]);
                for (auto& row : clapCurveRows)
                    refreshOverrideControls (row);
                refreshClapEngine();
            });
        }

        {
            using RawDub::BlockParamID;
            struct BlockRowSpec { const char* name; BlockParamID id; double minV, maxV, step; };
            const BlockRowSpec blockSpecs[] = {
                { "Pitch", BlockParamID::Pitch, -12.0, 12.0, 0.1 },
                { "Decay", BlockParamID::Decay, 0.25,  4.0,  0.01 },
                { "Click", BlockParamID::Click, 0.0,   2.0,  0.01 },
                { "Noise", BlockParamID::Noise, 0.0,   2.0,  0.01 },
                { "Drive", BlockParamID::Drive, 0.0,   1.0,  0.01 },
            };
            static_assert (std::size (blockSpecs) == std::tuple_size<decltype (blockCurveRows)>::value);
            for (size_t i = 0; i < std::size (blockSpecs); ++i)
            {
                setupCurveableParam (blockCurveRows[i], blockSpecs[i].name, *engine.drumSlot (RawDub::VoiceId::Perc).block.getParam (blockSpecs[i].id),
                                     blockSpecs[i].minV, blockSpecs[i].maxV, blockSpecs[i].step, (int) blockSpecs[i].id, 7, percPattern, percOverrides);
                blockCurveRows[i].hidden = true;   // until the focused voice runs the Block engine
            }
            setupChoiceRow (blockCharacterRow, "Character", { "Loblock", "Hiblock", "Jam Block", "Synth Block", "Rim", "Sidestick", "Gated Side", "Hi Picolo Rim", "Hicow", "Locow", "Clave", "Hicon", "Locon", "Open Conga", "Conga Slap", "Ambient Bongo" }, [this] (int i) { edit.setValue (fdv().block.character, i); refreshClapEngine(); });
            juce::StringArray blockPresetNames;
            for (const auto& preset : RawDub::blockPresets())
                blockPresetNames.add (preset.name);
            setupChoiceRow (blockPresetRow, "Preset", blockPresetNames, [this] (int i)
            {
                edit.applyPreset (fdv().block, RawDub::blockPresets()[(size_t) i]);
                for (auto& row : blockCurveRows)
                    refreshOverrideControls (row);
                refreshClapEngine();
            });
        }

        {
            using RawDub::ShakerParamID;
            struct ShakerRowSpec { const char* name; ShakerParamID id; double minV, maxV, step; };
            const ShakerRowSpec shakerSpecs[] = {
                { "Color",  ShakerParamID::Color,  -1.0, 1.0, 0.01 },
                { "Attack", ShakerParamID::Attack, 0.25, 4.0, 0.01 },
                { "Decay",  ShakerParamID::Decay,  0.25, 4.0, 0.01 },
                { "Drive",  ShakerParamID::Drive,  0.0,  1.0, 0.01 },
            };
            static_assert (std::size (shakerSpecs) == std::tuple_size<decltype (shakerCurveRows)>::value);
            for (size_t i = 0; i < std::size (shakerSpecs); ++i)
            {
                setupCurveableParam (shakerCurveRows[i], shakerSpecs[i].name, *engine.drumSlot (RawDub::VoiceId::Perc).shaker.getParam (shakerSpecs[i].id),
                                     shakerSpecs[i].minV, shakerSpecs[i].maxV, shakerSpecs[i].step, (int) shakerSpecs[i].id, 7, percPattern, percOverrides);
                shakerCurveRows[i].hidden = true;   // until the focused voice runs the Shaker engine
            }
            setupChoiceRow (shakerCharacterRow, "Character", { "Shaker", "Mara1", "Mara2", "Cabasa A", "Cabasa B", "Fast Cabasa", "Tamb", "Tambourine" }, [this] (int i) { edit.setValue (fdv().shaker.character, i); refreshClapEngine(); });
            juce::StringArray shakerPresetNames;
            for (const auto& preset : RawDub::shakerPresets())
                shakerPresetNames.add (preset.name);
            setupChoiceRow (shakerPresetRow, "Preset", shakerPresetNames, [this] (int i)
            {
                edit.applyPreset (fdv().shaker, RawDub::shakerPresets()[(size_t) i]);
                for (auto& row : shakerCurveRows)
                    refreshOverrideControls (row);
                refreshClapEngine();
            });
        }

        {
            using RawDub::HatParamID;
            struct HatRowSpec { const char* name; HatParamID id; double minV, maxV, step; };
            const HatRowSpec hatSpecs[] = {
                { "Color",  HatParamID::Color,  -1.0, 1.0, 0.01 },
                { "Attack", HatParamID::Attack, 0.25, 4.0, 0.01 },
                { "Decay",  HatParamID::Decay,  0.25, 4.0, 0.01 },
                { "Drive",  HatParamID::Drive,  0.0,  1.0, 0.01 },
            };
            static_assert (std::size (hatSpecs) == std::tuple_size<decltype (hatCurveRows)>::value);
            for (size_t i = 0; i < std::size (hatSpecs); ++i)
            {
                setupCurveableParam (hatCurveRows[i], hatSpecs[i].name, *engine.drumSlot (RawDub::VoiceId::Perc).hat.getParam (hatSpecs[i].id),
                                     hatSpecs[i].minV, hatSpecs[i].maxV, hatSpecs[i].step, (int) hatSpecs[i].id, 7, percPattern, percOverrides);
                hatCurveRows[i].hidden = true;   // until the focused voice runs the Hat engine
            }
            setupChoiceRow (hatCharacterRow, "Character", { "Chh1", "Chh2", "Halfhat", "Ohh1", "Ohh2", "Closed Hihat", "R&B Closed", "Mid Hihat", "Rock Hihat", "Open Hihat" }, [this] (int i) { edit.setValue (fdv().hat.character, i); refreshClapEngine(); });
            juce::StringArray hatPresetNames;
            for (const auto& preset : RawDub::hatPresets())
                hatPresetNames.add (preset.name);
            setupChoiceRow (hatPresetRow, "Preset", hatPresetNames, [this] (int i)
            {
                edit.applyPreset (fdv().hat, RawDub::hatPresets()[(size_t) i]);
                for (auto& row : hatCurveRows)
                    refreshOverrideControls (row);
                refreshClapEngine();
            });
        }

        {
            using RawDub::CymbalParamID;
            struct CymbalRowSpec { const char* name; CymbalParamID id; double minV, maxV, step; };
            const CymbalRowSpec cymbalSpecs[] = {
                { "Color",  CymbalParamID::Color,  -1.0, 1.0, 0.01 },
                { "Attack", CymbalParamID::Attack, 0.25, 4.0, 0.01 },
                { "Decay",  CymbalParamID::Decay,  0.25, 4.0, 0.01 },
                { "Drive",  CymbalParamID::Drive,  0.0,  1.0, 0.01 },
            };
            static_assert (std::size (cymbalSpecs) == std::tuple_size<decltype (cymbalCurveRows)>::value);
            for (size_t i = 0; i < std::size (cymbalSpecs); ++i)
            {
                setupCurveableParam (cymbalCurveRows[i], cymbalSpecs[i].name, *engine.drumSlot (RawDub::VoiceId::Perc).cymbal.getParam (cymbalSpecs[i].id),
                                     cymbalSpecs[i].minV, cymbalSpecs[i].maxV, cymbalSpecs[i].step, (int) cymbalSpecs[i].id, 7, percPattern, percOverrides);
                cymbalCurveRows[i].hidden = true;   // until the focused voice runs the Cymbal engine
            }
            setupChoiceRow (cymbalCharacterRow, "Character", { "Ride Cymbal", "Ride1", "Ride2", "Crash", "Crash Cymbal" }, [this] (int i) { edit.setValue (fdv().cymbal.character, i); refreshClapEngine(); });
            juce::StringArray cymbalPresetNames;
            for (const auto& preset : RawDub::cymbalPresets())
                cymbalPresetNames.add (preset.name);
            setupChoiceRow (cymbalPresetRow, "Preset", cymbalPresetNames, [this] (int i)
            {
                edit.applyPreset (fdv().hat, RawDub::cymbalPresets()[(size_t) i]);
                for (auto& row : cymbalCurveRows)
                    refreshOverrideControls (row);
                refreshClapEngine();
            });
        }

        setupLayerPanel (percLayerPanel, engine.perc.layers,
                         { RawDub::voiceParamId (RawDub::VoiceParamID::SampleLevel), RawDub::voiceParamId (RawDub::VoiceParamID::SampleTune), RawDub::voiceParamId (RawDub::VoiceParamID::SynthLevel),
                           RawDub::voiceParamId (RawDub::VoiceParamID::Bits), RawDub::voiceParamId (RawDub::VoiceParamID::Crush) },
                         7, percPattern, percOverrides);

        auto& row = percPlainRows[0];
        pageContent.addAndMakeVisible (row.label);
        row.label.setText ("Volume", juce::dontSendNotification);
        pageContent.addAndMakeVisible (row.slider);
        row.slider.setSliderStyle (juce::Slider::LinearHorizontal);
        row.slider.setScrollWheelEnabled (false);
        row.slider.setTextBoxStyle (juce::Slider::TextBoxRight, false, 70, 22);
        row.slider.setRange (0.0, 1.0, 0.01);
        row.slider.setValue ((double) engine.mix[(size_t) RawDub::VoiceId::Perc].level.load(), juce::dontSendNotification);
        row.slider.onValueChange = [this] { edit.setValue (engine.mix[(size_t) focusedDrum].level, (float) percPlainRows[0].slider.getValue()); };
        gestureOnDrag (row.slider);
    }

    // --- Lead (melody voice, Phase 7) ---
    pageContent.addAndMakeVisible (leadTriggerButton);
    leadTriggerButton.onClick = [this] { engine.requestManualLeadTrigger(); };

    pageContent.addAndMakeVisible (leadClearButton);
    leadClearButton.onClick = [this]
    {
        edit.clearPattern (RawDub::VoiceId::Lead);
        refreshStepColours();
    };

    pageContent.addAndMakeVisible (leadMuteButton);
    leadMuteButton.onClick = [this]
    {
        bool newMuted = ! engine.mix[(size_t) RawDub::VoiceId::Lead].mute.load();
        edit.setMuted (RawDub::VoiceId::Lead, newMuted);   // the button colour follows the engine state (timerCallback)
    };

    for (int s = 0; s < RawDub::numSteps; ++s)
    {
        auto& btn = leadStepButtons[(size_t) s];
        btn.onGestureBegin = [this] { grabKeyboardFocus(); edit.beginGesture ("Step edit"); };
        btn.onGestureEnd   = [this] { edit.endGesture(); };
        btn.setHasPitch (true); // fixed +/-12 view, StepButton's default viewport
        pageContent.addAndMakeVisible (btn);
        btn.onToggle = [this, s]
        {
            edit.toggleStep (RawDub::VoiceId::Lead, leadViewPage * RawDub::numSteps + s);
            auditionStep (RawDub::VoiceId::Lead, leadViewPage * RawDub::numSteps + s, true);   // a step switched on sounds (a step switched off is not on: silent)
            refreshStepColours();
        };
        btn.onPlaceAt = [this, s] (int offset)
        {
            const int stepIndex = leadViewPage * RawDub::numSteps + s;
            edit.toggleStep (RawDub::VoiceId::Lead, stepIndex);
            if (engine.leadPattern().isOn (stepIndex))
            {
                edit.setStepPitch (RawDub::VoiceId::Lead, stepIndex, juce::jlimit (-12, 12, offset));
                auditionStep (RawDub::VoiceId::Lead, stepIndex, true);
            }
            refreshStepColours();
        };
        btn.onPitchDrag = [this, s] (int offset, int)
        {
            edit.setStepPitch (RawDub::VoiceId::Lead, leadViewPage * RawDub::numSteps + s, juce::jlimit (-12, 12, offset));
            auditionStep (RawDub::VoiceId::Lead, leadViewPage * RawDub::numSteps + s);
            refreshStepColours();
        };
        btn.onLevelDrag = [this, s] (RawDub::StepLevel lvl)
        {
            edit.setStepLevel (RawDub::VoiceId::Lead, leadViewPage * RawDub::numSteps + s, lvl);
        };
    }

    pageContent.addAndMakeVisible (leadLengthLabel);
    for (int i = 0; i < 4; ++i)
    {
        auto& btn = leadLengthButtons[(size_t) i];
        btn.setButtonText (juce::String (lengthOptions[i]));
        pageContent.addAndMakeVisible (btn);
        btn.onClick = [this, i] { setVoiceLength (RawDub::VoiceId::Lead, lengthOptions[i], leadViewPage); };
    }

    for (int p = 0; p < maxPages; ++p)
    {
        auto& btn = leadPageButtons[(size_t) p];
        btn.setButtonText (juce::String (p * RawDub::numSteps + 1) + "-" + juce::String ((p + 1) * RawDub::numSteps));
        pageContent.addAndMakeVisible (btn);
        btn.onClick = [this, p]
        {
            leadViewPage = p;
            refreshStepColours();
        };
    }

    pageContent.addAndMakeVisible (leadPatternBankLabel);
    for (int i = 0; i < RawDub::AudioEngine::bankSize; ++i)
    {
        auto& btn = leadPatternBankButtons[(size_t) i];
        btn.setButtonText (juce::String (i + 1));
        pageContent.addAndMakeVisible (btn);
        btn.onClick = [this, i]
        {
            edit.selectPattern (RawDub::VoiceId::Lead, i);
            leadViewPage = 0;
            refreshStepColours();
            refreshPatternSharingIndicators();
            resized();
        };
    }

    pageContent.addAndMakeVisible (leadSharedLabel);
    pageContent.addAndMakeVisible (leadMakeUniqueButton);
    leadMakeUniqueButton.onClick = [this]
    {
        edit.makeUnique (RawDub::VoiceId::Lead);
        refreshPatternSharingIndicators();
        refreshGlobalPatternButtons();
    };

    pageContent.addAndMakeVisible (leadCopyButton);
    leadCopyButton.onClick = [this]
    {
        edit.copyPattern (RawDub::VoiceId::Lead);
        refreshCopyPasteButtons();
    };
    pageContent.addAndMakeVisible (leadPasteButton);
    leadPasteButton.onClick = [this]
    {
        edit.pastePattern (RawDub::VoiceId::Lead);
        refreshStepColours();
        for (auto& row : leadCurveRows)
            refreshCurveRow (row);
        resized();
    };

    pageContent.addAndMakeVisible (leadTitleLabel);
    leadTitleLabel.setFont (juce::Font (20.0f, juce::Font::bold));

    {
        using RawDub::LeadParamID;
        auto leadPattern = [this]() -> RawDub::StepPattern& { return engine.leadPattern(); };
        auto leadOverrides = [this]() -> RawDub::AudioEngine::OverrideSlots& { return engine.globalPatterns[(size_t) engine.getCurrentGlobalPatternSlot()].overrides[(size_t) RawDub::VoiceId::Lead]; };

        // currentInstrumentTab 8 = Lead. Ranges must match resolveLeadVoicingOverrides.
        struct LeadRowSpec { const char* name; LeadParamID id; double minV, maxV, step; };
        const LeadRowSpec specs[] = {
            { "Tune",       LeadParamID::Tune,         100.0, 1000.0,  0.5 },
            { "Color",      LeadParamID::Color,        0.0,   1.0,     0.01 },
            { "Color Env",  LeadParamID::ColorEnv,     0.0,   1.0,     0.01 },
            { "Ratio",      LeadParamID::Ratio,        0.5,   8.0,     0.5 },
            { "Cutoff",     LeadParamID::Cutoff,       100.0, 20000.0, 10.0 },
            { "Resonance",  LeadParamID::Resonance,    0.0,   0.95,    0.01 },
            { "Filter Env", LeadParamID::FilterEnv,    0.0,   8000.0,  10.0 },
            { "Attack",     LeadParamID::Attack,       1.0,   500.0,   1.0 },
            { "Length",     LeadParamID::Length,       10.0,  3000.0,  5.0 },
            { "Release",    LeadParamID::Release,      5.0,   1000.0,  5.0 },
            { "Glide",      LeadParamID::Glide,        0.0,   300.0,   1.0 },
            { "Vibrato",    LeadParamID::VibratoDepth, 0.0,   100.0,   0.5 },
            { "Vib Rate",   LeadParamID::VibratoRate,  0.5,   10.0,    0.1 },
            { "Drive",      LeadParamID::Drive,        0.0,   1.0,     0.01 },
        };
        // the last row (Delay Send) is voice-scope, set up below; specs holds the engine-scope rows
        static_assert (std::size (specs) + 1 == std::tuple_size<decltype (leadCurveRows)>::value);
        for (size_t i = 0; i < std::size (specs); ++i)
            setupCurveableParam (leadCurveRows[i], specs[i].name, *engine.lead.getParam (specs[i].id),
                                 specs[i].minV, specs[i].maxV, specs[i].step, (int) specs[i].id, 8, leadPattern, leadOverrides);
        setupCurveableParam (leadCurveRows[std::size (specs)], "Delay Send", engine.mix[(size_t) RawDub::VoiceId::Lead].sends[0], 0.0, 1.0, 0.01,
                             RawDub::voiceParamId (RawDub::VoiceParamID::Send0), 8, leadPattern, leadOverrides);

        setupChoiceRow (leadEngineRow, "Engine", { "Analog", "FM", "Sampler" }, [this] (int i) { edit.setValue (engine.lead.engine, i); refreshLeadEngine(); });
        pageContent.addAndMakeVisible (leadLegatoButton);
        leadLegatoButton.onClick = [this]
        {
            edit.setValue (engine.lead.legato, ! engine.lead.legato.load());
            refreshLeadEngine();
        };
        juce::StringArray leadPresetNames;
        for (const auto& preset : RawDub::leadPresets())
            leadPresetNames.add (preset.name);
        setupChoiceRow (leadPresetRow, "Preset", leadPresetNames, [this] (int i)
        {
            edit.applyPreset (engine.lead, RawDub::leadPresets()[(size_t) i]);
            for (auto& row : leadCurveRows)
                refreshOverrideControls (row);
            refreshLeadEngine();
        });
        setupSampleRow (leadSampleRow, engine.lead.sample);

        auto& row = leadPlainRows[0];
        pageContent.addAndMakeVisible (row.label);
        row.label.setText ("Volume", juce::dontSendNotification);
        pageContent.addAndMakeVisible (row.slider);
        row.slider.setSliderStyle (juce::Slider::LinearHorizontal);
        row.slider.setScrollWheelEnabled (false);
        row.slider.setTextBoxStyle (juce::Slider::TextBoxRight, false, 70, 22);
        row.slider.setRange (0.0, 1.0, 0.01);
        row.slider.setValue ((double) engine.mix[(size_t) RawDub::VoiceId::Lead].level.load(), juce::dontSendNotification);
        row.slider.onValueChange = [this] { edit.setValue (engine.mix[(size_t) RawDub::VoiceId::Lead].level, (float) leadPlainRows[0].slider.getValue()); };
        gestureOnDrag (row.slider);
    }

    // --- Hi-Hat (closed) ---
    pageContent.addAndMakeVisible (hihatTriggerButton);
    hihatTriggerButton.onClick = [this] { engine.requestManualHiHatTrigger(); };

    pageContent.addAndMakeVisible (hihatClearButton);
    hihatClearButton.onClick = [this]
    {
        edit.clearPattern (RawDub::VoiceId::HiHat);
        refreshStepColours();
    };

    pageContent.addAndMakeVisible (hihatMuteButton);
    hihatMuteButton.onClick = [this]
    {
        bool newMuted = ! engine.mix[(size_t) RawDub::VoiceId::HiHat].mute.load();
        edit.setMuted (RawDub::VoiceId::HiHat, newMuted);   // the button colour follows the engine state (timerCallback)
    };

    for (int s = 0; s < RawDub::numSteps; ++s)
    {
        auto& btn = hihatStepButtons[(size_t) s];
        btn.onGestureBegin = [this] { grabKeyboardFocus(); edit.beginGesture ("Step edit"); };
        btn.onGestureEnd   = [this] { edit.endGesture(); };
        pageContent.addAndMakeVisible (btn);
        btn.onToggle = [this, s]
        {
            edit.toggleStep (RawDub::VoiceId::HiHat, hihatViewPage * RawDub::numSteps + s);
            auditionStep (RawDub::VoiceId::HiHat, hihatViewPage * RawDub::numSteps + s, true);   // a step switched on sounds (a step switched off is not on: silent)
            refreshStepColours();
        };
        btn.onLevelDrag = [this, s] (RawDub::StepLevel lvl)
        {
            edit.setStepLevel (RawDub::VoiceId::HiHat, hihatViewPage * RawDub::numSteps + s, lvl);
        };
    }

    pageContent.addAndMakeVisible (hihatLengthLabel);
    for (int i = 0; i < 4; ++i)
    {
        auto& btn = hihatLengthButtons[(size_t) i];
        btn.setButtonText (juce::String (lengthOptions[i]));
        pageContent.addAndMakeVisible (btn);
        btn.onClick = [this, i] { setVoiceLength (RawDub::VoiceId::HiHat, lengthOptions[i], hihatViewPage); };
    }

    for (int p = 0; p < maxPages; ++p)
    {
        auto& btn = hihatPageButtons[(size_t) p];
        btn.setButtonText (juce::String (p * RawDub::numSteps + 1) + "-" + juce::String ((p + 1) * RawDub::numSteps));
        pageContent.addAndMakeVisible (btn);
        btn.onClick = [this, p]
        {
            hihatViewPage = p;
            refreshStepColours();
        };
    }

    pageContent.addAndMakeVisible (hihatPatternBankLabel);
    for (int i = 0; i < RawDub::AudioEngine::bankSize; ++i)
    {
        auto& btn = hihatPatternBankButtons[(size_t) i];
        btn.setButtonText (juce::String (i + 1));
        pageContent.addAndMakeVisible (btn);
        btn.onClick = [this, i]
        {
            edit.selectPattern (RawDub::VoiceId::HiHat, i);
            hihatViewPage = 0;
            refreshStepColours();
            refreshPatternSharingIndicators();
            resized();
        };
    }

    pageContent.addAndMakeVisible (hihatSharedLabel);
    pageContent.addAndMakeVisible (hihatMakeUniqueButton);
    hihatMakeUniqueButton.onClick = [this]
    {
        edit.makeUnique (RawDub::VoiceId::HiHat);
        refreshPatternSharingIndicators();
        refreshGlobalPatternButtons();
    };

    pageContent.addAndMakeVisible (hihatCopyButton);
    hihatCopyButton.onClick = [this]
    {
        edit.copyPattern (RawDub::VoiceId::HiHat);
        refreshCopyPasteButtons();
    };
    pageContent.addAndMakeVisible (hihatPasteButton);
    hihatPasteButton.onClick = [this]
    {
        edit.pastePattern (RawDub::VoiceId::HiHat);
        refreshStepColours();
        for (auto& row : hihatCurveRows)
            refreshCurveRow (row);
        resized();
    };

    pageContent.addAndMakeVisible (hihatTitleLabel);
    hihatTitleLabel.setFont (juce::Font (20.0f, juce::Font::bold));

    {
        using RawDub::HiHatParamID;
        auto hihatPattern = [this]() -> RawDub::StepPattern& { return focusedPattern(); };
        auto hihatOverrides = [this]() -> RawDub::AudioEngine::OverrideSlots& { return engine.globalPatterns[(size_t) engine.getCurrentGlobalPatternSlot()].overrides[(size_t) focusedDrum]; };

        // currentInstrumentTab 4 = Hi-Hat, see switchInstrumentTab.
        setupCurveableParam (hihatCurveRows[0], "Cutoff",    engine.hihat.cutoffHz,  2000.0, 14000.0, 10.0, (int) HiHatParamID::Cutoff,    4, hihatPattern, hihatOverrides);
        setupCurveableParam (hihatCurveRows[1], "Resonance", engine.hihat.resonance, 0.0,    0.95,    0.01, (int) HiHatParamID::Resonance, 4, hihatPattern, hihatOverrides);
        setupCurveableParam (hihatCurveRows[2], "Decay",     engine.hihat.decayMs,   20.0,   400.0,   1.0,  (int) HiHatParamID::Decay,     4, hihatPattern, hihatOverrides);
        setupCurveableParam (hihatCurveRows[3], "Drive",     engine.hihat.drive,     0.0,    1.0,     0.01, (int) HiHatParamID::Drive,     4, hihatPattern, hihatOverrides);
        setupCurveableParam (hihatCurveRows[4], "Delay Send", engine.mix[(size_t) RawDub::VoiceId::HiHat].sends[0], 0.0,   1.0,     0.01, RawDub::voiceParamId (RawDub::VoiceParamID::Send0), 4, hihatPattern, hihatOverrides);
        setupLayerPanel (hihatLayerPanel, engine.hihat.layers,
                         { RawDub::voiceParamId (RawDub::VoiceParamID::SampleLevel), RawDub::voiceParamId (RawDub::VoiceParamID::SampleTune), RawDub::voiceParamId (RawDub::VoiceParamID::SynthLevel),
                           RawDub::voiceParamId (RawDub::VoiceParamID::Bits), RawDub::voiceParamId (RawDub::VoiceParamID::Crush) },
                         4, hihatPattern, hihatOverrides);

        // Volume - continuously-read mixing control, plain row, see
        // hihatPlainRows' comment in MainComponent.h.
        ParamSpec plainSpecs[1] = {
            { "Volume", &engine.mix[(size_t) RawDub::VoiceId::HiHat].level, 0.0, 1.0, 0.01 },
        };
        for (int i = 0; i < 1; ++i)
        {
            auto& row = hihatPlainRows[(size_t) i];

            pageContent.addAndMakeVisible (row.label);
            row.label.setText (plainSpecs[i].name, juce::dontSendNotification);

            pageContent.addAndMakeVisible (row.slider);
            row.slider.setSliderStyle (juce::Slider::LinearHorizontal);
            row.slider.setScrollWheelEnabled (false);
            row.slider.setTextBoxStyle (juce::Slider::TextBoxRight, false, 70, 22);
            row.slider.setRange (plainSpecs[i].minV, plainSpecs[i].maxV, plainSpecs[i].step);
            row.slider.setValue ((double) plainSpecs[i].param->load(), juce::dontSendNotification);

            auto* param = plainSpecs[i].param;
            auto* slider = &row.slider;
            (void) param;
            row.slider.onValueChange = [this, slider] { edit.setValue (engine.mix[(size_t) focusedDrum].level, (float) slider->getValue()); };
            gestureOnDrag (row.slider);
        }
    }

    // --- Delay (send effect on the whole mix, not sequenced - see DubDelay.h) ---
    pageContent.addAndMakeVisible (delayTitleLabel);
    delayTitleLabel.setFont (juce::Font (20.0f, juce::Font::bold));

    // Length - delayPattern is a curve+Length container, not a
    // sequenced pattern (see AudioEngine::delayPattern's comment) -
    // same 4/16/32/64 options every instrument's Length row already
    // offers, no separate paging UI since there's no step grid to page
    // through.
    pageContent.addAndMakeVisible (delayLengthLabel);
    for (int i = 0; i < 4; ++i)
    {
        auto& btn = delayLengthButtons[(size_t) i];
        btn.setButtonText (juce::String (lengthOptions[i]));
        pageContent.addAndMakeVisible (btn);
        btn.onClick = [this, i]
        {
            edit.setDelayLength (lengthOptions[i]);
            refreshStepColours();
            for (auto& row : delayCurveRows)
                refreshCurveRow (row);
            resized();
        };
    }

    // Time stays a plain slider - see ParamID.h's DelayParamID comment
    // on why it isn't curve/override-capable yet.
    pageContent.addAndMakeVisible (delayTimeRow.label);
    delayTimeRow.label.setText ("Time", juce::dontSendNotification);
    pageContent.addAndMakeVisible (delayTimeRow.slider);
    delayTimeRow.slider.setSliderStyle (juce::Slider::LinearHorizontal);
    delayTimeRow.slider.setScrollWheelEnabled (false);
    delayTimeRow.slider.setTextBoxStyle (juce::Slider::TextBoxRight, false, 70, 22);
    delayTimeRow.slider.setRange (10.0, (double) RawDub::DubDelay::maxTimeMs, 5.0);
    delayTimeRow.slider.setValue ((double) engine.delay.timeMs.load(), juce::dontSendNotification);
    delayTimeRow.slider.onValueChange = [this] { edit.setValue (engine.delay.timeMs, (float) delayTimeRow.slider.getValue()); };
    gestureOnDrag (delayTimeRow.slider);

    pageContent.addAndMakeVisible (delaySyncLabel);
    for (int i = 0; i < RawDub::DubDelay::numSyncDivisions; ++i)
    {
        auto& btn = delaySyncButtons[(size_t) i];
        btn.setButtonText (RawDub::DubDelay::syncDivisionNames[i]);
        pageContent.addAndMakeVisible (btn);
        btn.onClick = [this, i]
        {
            edit.setValue (engine.delay.syncDivision, i);
            refreshDelaySync();
        };
    }
    refreshDelaySync();

    {
        using RawDub::DelayParamID;
        auto delayPattern = [this]() -> RawDub::StepPattern& { return engine.delayPattern; };
        auto delayOverrides = [this]() -> RawDub::AudioEngine::OverrideSlots& { return engine.globalPatterns[(size_t) engine.getCurrentGlobalPatternSlot()].delayOverrides; };

        // currentInstrumentTab 5 = Delay, see switchInstrumentTab.
        setupCurveableParam (delayCurveRows[0], "Feedback", engine.delay.feedback, 0.0, (double) RawDub::DubDelay::maxFeedback, 0.01, (int) DelayParamID::Feedback, 5, delayPattern, delayOverrides);
        setupCurveableParam (delayCurveRows[1], "Tone",     engine.delay.toneHz,   200.0, 8000.0, 10.0, (int) DelayParamID::Tone,     5, delayPattern, delayOverrides);
        setupCurveableParam (delayCurveRows[2], "Drive",    engine.delay.drive,    0.0,   1.0,    0.01, (int) DelayParamID::Drive,    5, delayPattern, delayOverrides);
        setupCurveableParam (delayCurveRows[3], "Wet",      engine.delay.wet,      0.0,   1.0,    0.01, (int) DelayParamID::Wet,      5, delayPattern, delayOverrides);
    }

    // A/B comparison toggle, same black/white language as the rest of
    // the app - not a permanent "feature," just makes evaluating the
    // loop's contribution to the mix practical during voicing.
    pageContent.addAndMakeVisible (delayBypassButton);
    delayBypassButton.onClick = [this]
    {
        bool newBypass = ! engine.delay.bypass.load();
        edit.setValue (engine.delay.bypass, newBypass);
        delayBypassButton.setColour (juce::TextButton::buttonColourId, newBypass ? juce::Colours::black : juce::Colours::white);
        delayBypassButton.setColour (juce::TextButton::textColourOffId, newBypass ? juce::Colours::white : juce::Colours::black);
    };

    // --- Song (see project_raw_dub_song_architecture memory and
    // AudioEngine::SongSection) - an ordered, reorderable list of plain
    // references to existing Global Patterns, nothing else. No new
    // musical data or overrides live here - see the header comment on
    // songSectionRows for why. ---
    pageContent.addAndMakeVisible (playSongButton);
    playSongButton.onClick = [this] { engine.requestPlaySong(); };

    pageContent.addAndMakeVisible (addSongSectionButton);
    addSongSectionButton.onClick = [this]
    {
        // seeds the new row with whichever Global Pattern is currently
        // selected - never a jump to an arbitrary default, matches
        // "never a silent surprise" precedent used everywhere else.
        edit.addSongSection (engine.getCurrentGlobalPatternSlot());
        refreshSongSection();
        resized();
    };

    pageContent.addAndMakeVisible (songStatusLabel);
    songStatusLabel.setJustificationType (juce::Justification::centredLeft);

    for (int i = 0; i < maxSongSectionRows; ++i)
    {
        auto& row = songSectionRows[(size_t) i];

        pageContent.addAndMakeVisible (row.upButton);
        row.upButton.onClick = [this, i] { edit.moveSongSectionUp (i); refreshSongSection(); resized(); };

        pageContent.addAndMakeVisible (row.downButton);
        row.downButton.onClick = [this, i] { edit.moveSongSectionDown (i); refreshSongSection(); resized(); };

        pageContent.addAndMakeVisible (row.labelEditor);
        row.labelEditor.setEditable (false, true, false); // double-click only, matches this app's "double-click to type an exact value" convention elsewhere
        row.labelEditor.setJustificationType (juce::Justification::centredLeft);
        row.labelEditor.onTextChange = [this, i]
        {
            edit.setSongSectionLabel (i, songSectionRows[(size_t) i].labelEditor.getText());
        };

        pageContent.addAndMakeVisible (row.globalPatternSlider);
        row.globalPatternSlider.setSliderStyle (juce::Slider::LinearHorizontal);
        row.globalPatternSlider.setScrollWheelEnabled (false);
        row.globalPatternSlider.setTextBoxStyle (juce::Slider::TextBoxRight, false, 50, 22);
        row.globalPatternSlider.setRange (1.0, (double) RawDub::AudioEngine::globalPatternBankSize, 1.0);
        gestureOnDrag (row.globalPatternSlider);
        row.globalPatternSlider.onValueChange = [this, i]
        {
            // stored 0-indexed internally, shown 1-indexed - same convention as every Global Pattern button elsewhere
            edit.setSongSectionPattern (i, (int) songSectionRows[(size_t) i].globalPatternSlider.getValue() - 1);
        };

        pageContent.addAndMakeVisible (row.repeatSlider);
        row.repeatSlider.setSliderStyle (juce::Slider::LinearHorizontal);
        row.repeatSlider.setScrollWheelEnabled (false);
        row.repeatSlider.setTextBoxStyle (juce::Slider::TextBoxRight, false, 50, 22);
        row.repeatSlider.setRange (1.0, 99.0, 1.0);
        gestureOnDrag (row.repeatSlider);
        row.repeatSlider.onValueChange = [this, i]
        {
            edit.setSongSectionRepeats (i, (int) songSectionRows[(size_t) i].repeatSlider.getValue());
        };

        pageContent.addAndMakeVisible (row.deleteButton);
        row.deleteButton.onClick = [this, i] { edit.removeSongSection (i); refreshSongSection(); resized(); };
    }

    // --- component groups for the instrument tabs (see switchInstrumentTab) ---
    setupDrumEngineBoxes();
    wireRollGestures();
    kickComponents = { &kickTriggerButton, &kickClearButton, &kickMuteButton, &kickTitleLabel, &kickLengthLabel, &kickPatternBankLabel,
                        &kickSharedLabel, &kickMakeUniqueButton, &kickCopyButton, &kickPasteButton, &kickPresetLabel };
    for (auto& label : kickSectionLabels) kickComponents.push_back (&label);
    for (auto& button : kickPresetButtons) kickComponents.push_back (button.get());
    addChoiceRowComponents (kickEngineRow, kickComponents);
    kickComponents.push_back (&drumEngineBoxes[0]);
    addLayerPanelComponents (kickLayerPanel, kickComponents);
    for (auto& btn : kickStepButtons) kickComponents.push_back (&btn);
    for (auto& row : kickCurveRows)
    {
        kickComponents.push_back (&row.label);
        kickComponents.push_back (&row.slider);
        kickComponents.push_back (&row.curveEditor);
    }
    for (auto& row : kickPlainRows) { kickComponents.push_back (&row.label); kickComponents.push_back (&row.slider); }
    for (auto& btn : kickLengthButtons) kickComponents.push_back (&btn);
    for (auto& btn : kickPageButtons) kickComponents.push_back (&btn);
    for (auto& btn : kickPatternBankButtons) kickComponents.push_back (&btn);

    bassComponents = { &bassTriggerButton, &bassClearButton, &bassMuteButton, &bassTitleLabel, &bassLengthLabel, &bassPatternBankLabel,
                        &bassSharedLabel, &bassMakeUniqueButton, &bassCopyButton, &bassPasteButton, &bassPitchRangeLabel };
    for (auto& btn : bassStepButtons) bassComponents.push_back (&btn);
    for (auto& row : bassCurveRows)
    {
        bassComponents.push_back (&row.label);
        bassComponents.push_back (&row.slider);
        bassComponents.push_back (&row.curveEditor);
    }
    for (auto& row : bassPlainRows) { bassComponents.push_back (&row.label); bassComponents.push_back (&row.slider); }
    for (auto& btn : bassLengthButtons) bassComponents.push_back (&btn);
    for (auto& btn : bassPageButtons) bassComponents.push_back (&btn);
    for (auto& btn : bassPatternBankButtons) bassComponents.push_back (&btn);
    for (auto* c : std::initializer_list<juce::Component*> { &bassLegatoButton, &bassPresetLabel, &bassSoundHeading, &bassMotionHeading })
        bassComponents.push_back (c);
    for (auto& btn : bassPresetButtons) bassComponents.push_back (btn.get());

    skankComponents = { &skankTriggerButton, &skankClearButton, &skankMuteButton, &skankTitleLabel, &skankMajorButton, &skankMinorButton,
                         &skankLengthLabel, &skankPatternBankLabel,
                         &skankSharedLabel, &skankMakeUniqueButton, &skankCopyButton, &skankPasteButton, &skankPitchRangeLabel,
                         &skankEngineLabel, &skankOpenButton, &skankPresetLabel,
                         &skankSampleRow.loadButton, &skankSampleRow.clearButton, &skankSampleRow.nameLabel };
    for (auto& btn : skankEngineButtons) skankComponents.push_back (&btn);
    for (auto& btn : skankPresetButtons) skankComponents.push_back (btn.get());
    for (auto& row : skankEngineRows)
    {
        skankComponents.push_back (&row.label);
        skankComponents.push_back (&row.slider);
        skankComponents.push_back (&row.curveEditor);
    }
    for (auto& btn : skankStepButtons) skankComponents.push_back (&btn);
    for (auto& btn : skankChordQualityButtons) skankComponents.push_back (&btn);
    for (auto& row : skankCurveRows)
    {
        skankComponents.push_back (&row.label);
        skankComponents.push_back (&row.slider);
        skankComponents.push_back (&row.curveEditor);
    }
    for (auto& row : skankPlainRows) { skankComponents.push_back (&row.label); skankComponents.push_back (&row.slider); }
    for (auto& btn : skankLengthButtons) skankComponents.push_back (&btn);
    for (auto& btn : skankPageButtons) skankComponents.push_back (&btn);
    for (auto& btn : skankPatternBankButtons) skankComponents.push_back (&btn);

    snareComponents = { &snareTriggerButton, &snareClearButton, &snareMuteButton, &snareTitleLabel, &snareLengthLabel, &snarePatternBankLabel,
                         &snareSharedLabel, &snareMakeUniqueButton, &snareCopyButton, &snarePasteButton };
    for (auto& btn : snareStepButtons) snareComponents.push_back (&btn);
    for (auto& row : snareCurveRows)
    {
        snareComponents.push_back (&row.label);
        snareComponents.push_back (&row.slider);
        snareComponents.push_back (&row.curveEditor);
    }
    for (auto& row : snarePlainRows) { snareComponents.push_back (&row.label); snareComponents.push_back (&row.slider); }
    snareComponents.push_back (&drumEngineBoxes[1]);
    addLayerPanelComponents (snareLayerPanel, snareComponents);
    for (auto* choice : { &snareEngineRow, &snareModeRow, &snarePresetRow })
        addChoiceRowComponents (*choice, snareComponents);
    for (auto& row : snareModalRows)
    {
        snareComponents.push_back (&row.label);
        snareComponents.push_back (&row.slider);
        snareComponents.push_back (&row.curveEditor);
    }
    for (auto& row : snareSweepRows)
    {
        snareComponents.push_back (&row.label);
        snareComponents.push_back (&row.slider);
        snareComponents.push_back (&row.curveEditor);
    }
    for (auto& btn : snareLengthButtons) snareComponents.push_back (&btn);
    for (auto& btn : snarePageButtons) snareComponents.push_back (&btn);
    for (auto& btn : snarePatternBankButtons) snareComponents.push_back (&btn);

    percComponents = { &percTriggerButton, &percClearButton, &percMuteButton, &percTitleLabel, &percLengthLabel, &percPatternBankLabel,
                        &percSharedLabel, &percMakeUniqueButton, &percCopyButton, &percPasteButton };
    for (auto& btn : percStepButtons) percComponents.push_back (&btn);
    for (auto& row : percCurveRows)
    {
        percComponents.push_back (&row.label);
        percComponents.push_back (&row.slider);
        percComponents.push_back (&row.curveEditor);
    }
    for (auto& row : percPlainRows) { percComponents.push_back (&row.label); percComponents.push_back (&row.slider); }
    percComponents.push_back (&drumEngineBoxes[3]);
    addLayerPanelComponents (percLayerPanel, percComponents);
    addChoiceRowComponents (percModeRow, percComponents);
    addChoiceRowComponents (percPresetRow, percComponents);
    addChoiceRowComponents (clapCharacterRow, percComponents);
    addChoiceRowComponents (clapPresetRow, percComponents);
    addChoiceRowComponents (blockCharacterRow, percComponents);
    addChoiceRowComponents (blockPresetRow, percComponents);
    addChoiceRowComponents (shakerCharacterRow, percComponents);
    addChoiceRowComponents (shakerPresetRow, percComponents);
    addChoiceRowComponents (hatCharacterRow, percComponents);
    addChoiceRowComponents (hatPresetRow, percComponents);
    addChoiceRowComponents (cymbalCharacterRow, percComponents);
    addChoiceRowComponents (cymbalPresetRow, percComponents);
    for (auto& row : shakerCurveRows)
    {
        percComponents.push_back (&row.label);
        percComponents.push_back (&row.slider);
        percComponents.push_back (&row.curveEditor);
    }
    for (auto& row : cymbalCurveRows)
    {
        percComponents.push_back (&row.label);
        percComponents.push_back (&row.slider);
        percComponents.push_back (&row.curveEditor);
    }
    for (auto& row : hatCurveRows)
    {
        percComponents.push_back (&row.label);
        percComponents.push_back (&row.slider);
        percComponents.push_back (&row.curveEditor);
    }
    for (auto& row : blockCurveRows)
    {
        percComponents.push_back (&row.label);
        percComponents.push_back (&row.slider);
        percComponents.push_back (&row.curveEditor);
    }
    for (auto& row : clapCurveRows)
    {
        percComponents.push_back (&row.label);
        percComponents.push_back (&row.slider);
        percComponents.push_back (&row.curveEditor);
    }
    for (auto& btn : percLengthButtons) percComponents.push_back (&btn);
    for (auto& btn : percPageButtons) percComponents.push_back (&btn);
    for (auto& btn : percPatternBankButtons) percComponents.push_back (&btn);

    leadComponents = { &leadTriggerButton, &leadClearButton, &leadMuteButton, &leadTitleLabel, &leadLengthLabel, &leadPatternBankLabel,
                        &leadSharedLabel, &leadMakeUniqueButton, &leadCopyButton, &leadPasteButton, &leadLegatoButton,
                        &leadSampleRow.loadButton, &leadSampleRow.clearButton, &leadSampleRow.nameLabel };
    for (auto& btn : leadStepButtons) leadComponents.push_back (&btn);
    for (auto& row : leadCurveRows)
    {
        leadComponents.push_back (&row.label);
        leadComponents.push_back (&row.slider);
        leadComponents.push_back (&row.curveEditor);
    }
    for (auto& row : leadPlainRows) { leadComponents.push_back (&row.label); leadComponents.push_back (&row.slider); }
    addChoiceRowComponents (leadEngineRow, leadComponents);
    addChoiceRowComponents (leadPresetRow, leadComponents);
    for (auto& btn : leadLengthButtons) leadComponents.push_back (&btn);
    for (auto& btn : leadPageButtons) leadComponents.push_back (&btn);
    for (auto& btn : leadPatternBankButtons) leadComponents.push_back (&btn);

    hihatComponents = { &hihatTriggerButton, &hihatClearButton, &hihatMuteButton, &hihatTitleLabel, &hihatLengthLabel, &hihatPatternBankLabel,
                         &hihatSharedLabel, &hihatMakeUniqueButton, &hihatCopyButton, &hihatPasteButton };
    for (auto& btn : hihatStepButtons) hihatComponents.push_back (&btn);
    for (auto& row : hihatCurveRows)
    {
        hihatComponents.push_back (&row.label);
        hihatComponents.push_back (&row.slider);
        hihatComponents.push_back (&row.curveEditor);
    }
    for (auto& row : hihatPlainRows) { hihatComponents.push_back (&row.label); hihatComponents.push_back (&row.slider); }
    hihatComponents.push_back (&drumEngineBoxes[2]);
    addLayerPanelComponents (hihatLayerPanel, hihatComponents);
    for (auto& btn : hihatLengthButtons) hihatComponents.push_back (&btn);
    for (auto& btn : hihatPageButtons) hihatComponents.push_back (&btn);
    for (auto& btn : hihatPatternBankButtons) hihatComponents.push_back (&btn);

    delayComponents = { &delayTitleLabel, &delayBypassButton, &delayLengthLabel, &delayTimeRow.label, &delayTimeRow.slider, &delaySyncLabel };
    for (auto& btn : delaySyncButtons) delayComponents.push_back (&btn);
    for (auto& btn : delayLengthButtons) delayComponents.push_back (&btn);
    for (auto& row : delayCurveRows)
    {
        delayComponents.push_back (&row.label);
        delayComponents.push_back (&row.slider);
        delayComponents.push_back (&row.curveEditor);
    }

    songComponents = { &playSongButton, &addSongSectionButton, &songStatusLabel };
    for (auto& row : songSectionRows)
    {
        songComponents.push_back (&row.upButton);
        songComponents.push_back (&row.downButton);
        songComponents.push_back (&row.labelEditor);
        songComponents.push_back (&row.globalPatternSlider);
        songComponents.push_back (&row.repeatSlider);
        songComponents.push_back (&row.deleteButton);
    }

    setupDrumsPage();
    switchInstrumentTab (engineTabOf (engine.getDrumEngine (focusedDrum)));

    for (auto& row : stepRows())          // right-click on a page button: copy another page here
        for (int p = 0; p < maxPages; ++p)
            if (auto* b = pageButton (row.voice, p))
                b->addMouseListener (&pageMenuListener, false);

    refreshBassPitchViewport (false);
    refreshSkankPitchViewport (false);
    refreshStepColours();
    // syncs every toggle-style button's visual state (Mute, Bypass, AM
    // Ratio, Major/Minor...) to whatever the legacy auto-load above may
    // have set - none of those were previously re-synced until the
    // first explicit Open/New, a latent display-only mismatch (engine
    // state was always correct, only the button colour lagged) that
    // adding Mute made worth finally closing here.
    refreshParamSlidersFromEngine();
    refreshCopyPasteButtons(); // nothing copied yet this session - every Paste starts disabled
    refreshSongSection(); // syncs rows to whatever the legacy auto-load above may have set
    updatePlayButtonText();

    setAudioChannels (0, 2);
    // Raised from 900 - Bass's 3 independent Transient modules (12 param
    // rows + 3 headings) need more vertical room than the original size
    // comfortably gave; window is resizable (see Main.cpp) so this is
    // only the first-launch default, not a hard limit.
    setSize (820, 1000);
    startTimerHz (30);
}

void MainComponent::switchInstrumentTab (int tab, bool keepScroll)
{
    currentInstrumentTab = tab;

    for (auto* c : kickComponents)  c->setVisible (tab == 0);
    for (auto* c : bassComponents)  c->setVisible (tab == 1);
    for (auto* c : skankComponents) c->setVisible (tab == 2);
    for (auto* c : snareComponents) c->setVisible (tab == 3);
    for (auto* c : percComponents)  c->setVisible (tab == 7);
    for (auto* c : leadComponents)  c->setVisible (tab == 8);
    for (auto* c : hihatComponents) c->setVisible (tab == 4);
    for (auto* c : delayComponents) c->setVisible (tab == 5);
    for (auto* c : drumsComponents) c->setVisible (isDrumTab (tab));
    for (auto* c : songComponents)  c->setVisible (tab == 6);

    for (int i = 0; i < 9; ++i)
    {
        bool isActive = (i == tab) || (i == 0 && isDrumTab (tab));
        instrumentTabButtons[(size_t) i].setColour (juce::TextButton::buttonColourId, isActive ? juce::Colours::black : juce::Colours::white);
        instrumentTabButtons[(size_t) i].setColour (juce::TextButton::textColourOffId, isActive ? juce::Colours::white : juce::Colours::black);
    }

    resized();
    // each tab starts scrolled to the top - a scroll position from
    // whichever tab was showing before has no meaning on this one
    if (! keepScroll)
        pageViewport.setViewPosition (0, 0);
    refreshStepColours();
    // sharing indicators have their own conditional visibility (only
    // shown when actually shared) that the blanket show/hide above
    // doesn't know about - re-correct it now
    refreshPatternSharingIndicators();
    refreshSongSection();
    refreshDrumsPage();
    // same problem for every instrument's curve rows: the blanket show
    // above just force-showed every row's curveEditor regardless of
    // whether that row's curve is actually active/expanded - re-correct
    // it now, same pattern as sharing indicators. refreshCurveRow itself
    // gates visibility on currentInstrumentTab == row.ownerTab, so this
    // is safe to run over every row regardless of which tab is now active.
    for (auto* row : allCurveableRows)
        refreshCurveRow (*row);
}

MainComponent::~MainComponent()
{
    keyMonitor.reset();
    releaseDelayThrows();
    stopTimer();
    setLookAndFeel (nullptr);
    shutdownAudio();
}

// A slider drag is one edit gesture (one undo step): the edits made by
// onValueChange between drag start and end are merged by the controller.
void MainComponent::gestureOnDrag (juce::Slider& slider)
{
    slider.onDragStart = [this] { grabKeyboardFocus(); edit.beginGesture ("Drag"); };
    slider.onDragEnd   = [this] { edit.endGesture(); };
}

bool MainComponent::keyPressed (const juce::KeyPress& key)
{
    const auto mods = key.getModifiers();
    if (mods.isCommandDown() && (key.getKeyCode() == 'Z' || key.getKeyCode() == 'z'))
    {
        if (mods.isShiftDown())
            edit.redo();
        else
            edit.undo();
        return true;
    }
    return false;
}

void MainComponent::prepareToPlay (int samplesPerBlockExpected, double sampleRate)
{
    engine.prepare (sampleRate, samplesPerBlockExpected);
}

void MainComponent::getNextAudioBlock (const juce::AudioSourceChannelInfo& bufferToFill)
{
    juce::AudioBuffer<float> block (bufferToFill.buffer->getArrayOfWritePointers(),
                                     bufferToFill.buffer->getNumChannels(),
                                     bufferToFill.startSample,
                                     bufferToFill.numSamples);
    engine.renderNextBlock (block, bufferToFill.numSamples);
}

void MainComponent::releaseResources() {}

void MainComponent::paint (juce::Graphics& g)
{
    g.fillAll (juce::Colours::white);
}

void MainComponent::layoutStepRow (juce::Rectangle<int> stepRow, std::array<RawDub::StepButton, RawDub::numSteps>& buttons,
                                    int activeLength, int viewPage)
{
    int stepsOnThisPage = juce::jlimit (0, RawDub::numSteps, activeLength - viewPage * RawDub::numSteps);
    int stepWidth = stepsOnThisPage > 0 ? stepRow.getWidth() / stepsOnThisPage : 0;

    for (int s = 0; s < RawDub::numSteps; ++s)
    {
        if (s < stepsOnThisPage)
        {
            buttons[(size_t) s].setVisible (true);
            buttons[(size_t) s].setBounds (stepRow.removeFromLeft (stepWidth).reduced (2));
        }
        else
        {
            buttons[(size_t) s].setVisible (false);
        }
    }
}

// Positions each step's chord-quality button in the same columns as
// skankStepButtons above it (see layoutStepRow) - visibility/text itself
// is refreshed separately in refreshStepColours since it needs to
// change on every toggle, not just on layout.
void MainComponent::layoutSkankChordQualityLane (juce::Rectangle<int> laneRow)
{
    int activeLength = engine.skankPattern().getActiveLength();
    int stepsOnThisPage = juce::jlimit (0, RawDub::numSteps, activeLength - skankViewPage * RawDub::numSteps);
    int stepWidth = stepsOnThisPage > 0 ? laneRow.getWidth() / stepsOnThisPage : 0;

    for (int s = 0; s < RawDub::numSteps; ++s)
    {
        if (s < stepsOnThisPage)
            skankChordQualityButtons[(size_t) s].setBounds (laneRow.removeFromLeft (stepWidth).reduced (2, 0));
    }
}

void MainComponent::resized()
{
    auto area = getLocalBounds().reduced (16);

    auto transport = area.removeFromTop (44);
    playStopButton.setBounds (transport.removeFromLeft (90));
    transport.removeFromLeft (100); // space for the tempo label
    tempoSlider.setBounds (transport.removeFromLeft (260));
    transport.removeFromLeft (16);
    saveButton.setBounds (transport.removeFromLeft (55));
    transport.removeFromLeft (4);
    saveAsButton.setBounds (transport.removeFromLeft (85));
    transport.removeFromLeft (4);
    openButton.setBounds (transport.removeFromLeft (70));
    transport.removeFromLeft (4);
    newProjectButton.setBounds (transport.removeFromLeft (55));

    area.removeFromTop (12);

    auto globalPatternsRow = area.removeFromTop (28);
    globalPatternsLabel.setBounds (globalPatternsRow.removeFromLeft (90));
    for (auto& btn : globalPatternButtons)
    {
        btn.setBounds (globalPatternsRow.removeFromLeft (24));
        globalPatternsRow.removeFromLeft (2);
    }
    globalPatternsRow.removeFromLeft (8);
    saveGlobalPatternButton.setBounds (globalPatternsRow.removeFromLeft (60));
    globalPatternsRow.removeFromLeft (4);
    duplicateGlobalPatternButton.setBounds (globalPatternsRow.removeFromLeft (70));
    globalPatternsRow.removeFromLeft (4);
    clearGlobalPatternButton.setBounds (globalPatternsRow.removeFromLeft (50));

    area.removeFromTop (20);

    auto tabsRow = area.removeFromTop (32);
    // display order: instruments grouped (Lead = tab 8 after Skank, Perc =
    // tab 7 with the drums), then Delay and Song - indices are historical
    for (int tab : { 0, 1, 2, 8, 3, 4, 7, 5, 6 })
    {
        instrumentTabButtons[(size_t) tab].setBounds (tabsRow.removeFromLeft (84));
        tabsRow.removeFromLeft (6);
    }

    area.removeFromTop (16);

    // Only the active instrument's section is shown - each lays out into
    // pageContent starting from y=0, not stacking with the others. What
    // used to be handed `area` directly now goes through pageViewport
    // instead, so a tab whose content is taller than the window (Bass,
    // with several curves/transient rows expanded) scrolls rather than
    // clipping silently at the bottom - see pageContent's comment in
    // MainComponent.h.
    pageViewport.setBounds (area);
    // Width is deliberately narrower than the viewport itself, by the
    // scrollbar's own thickness plus a clear gap - a fixed gutter on the
    // right for it, rather than letting it sit flush against (or
    // overlap) the rightmost slider/value box. Without the extra gap the
    // thumb reads as touching the value boxes rather than as a separate
    // strip of its own.
    constexpr int scrollbarGap = 20;
    int contentWidth = juce::jmax (200, area.getWidth() - pageViewport.getScrollBarThickness() - scrollbarGap);
    // Height is generous and gets trimmed to whatever the layout
    // function actually used (its return value) right after - avoids
    // needing a two-pass layout just to know the height up front.
    juce::Rectangle<int> contentArea (0, 0, contentWidth, 4000);
    int usedHeight = 0;
    if (currentInstrumentTab == 0)
        usedHeight = layoutKickSection (contentArea);
    else if (currentInstrumentTab == 1)
        usedHeight = layoutBassSection (contentArea);
    else if (currentInstrumentTab == 2)
        usedHeight = layoutSkankSection (contentArea);
    else if (currentInstrumentTab == 3)
        usedHeight = layoutSnareSection (contentArea);
    else if (currentInstrumentTab == 4)
        usedHeight = layoutHiHatSection (contentArea);
    else if (currentInstrumentTab == 7)
        usedHeight = layoutPercSection (contentArea);
    else if (currentInstrumentTab == 8)
        usedHeight = layoutLeadSection (contentArea);
    else if (currentInstrumentTab == 5)
        usedHeight = layoutDelaySection (contentArea);
    else
        usedHeight = layoutSongSection (contentArea);
    pageContent.setSize (contentWidth, usedHeight);
}

int MainComponent::layoutKickSection (juce::Rectangle<int> area)
{
    layoutDrumsHead (area, kickPlainRows[0], kickCurveRows.back());
    area.removeFromTop (10);

    const bool kickSweep = fdv().kick.engine.load() == 1;
    layoutChoiceRow (kickEngineRow, area.removeFromTop (28));
    area.removeFromTop (8);
    auto kickPresetRow = area.removeFromTop (28);
    kickPresetLabel.setBounds (kickPresetRow.removeFromLeft (60));
    {
        const auto& presets = RawDub::kickPresets();
        for (size_t i = 0; i < kickPresetButtons.size(); ++i)
        {
            const bool shown = (presets[i].engine == 1) == kickSweep;
            kickPresetButtons[i]->setVisible (shown && currentInstrumentTab == 0);
            if (! shown)
                continue;
            kickPresetButtons[i]->setBounds (kickPresetRow.removeFromLeft (80));
            kickPresetRow.removeFromLeft (6);
        }
    }

    area.removeFromTop (10);

    auto layoutCurveRow = [&] (CurveableParamRow& row)
    {
        auto rowArea = area.removeFromTop (36);
        row.label.setBounds (rowArea.removeFromLeft (90));
        row.slider.setBounds (rowArea);
        area.removeFromTop (8);

        if (activeCurveExists (row) && row.curveExpanded)
        {
            row.curveEditor.setBounds (area.removeFromTop (70));
            area.removeFromTop (6);
        }
    };
    // a section heading before rows 0 (Body), 4 (Sweep), 6 (Knock), 9 (Click), 10 (Character) - see kickCurveRows' comment
    for (auto& label : kickSectionLabels)
        label.setVisible (! kickSweep && currentInstrumentTab == 0);
    for (auto& row : kickCurveRows)   // rows the engine does not use are neither shown nor laid out
    {
        row.label.setVisible (! row.hidden && currentInstrumentTab == 0);
        row.slider.setVisible (! row.hidden && currentInstrumentTab == 0);
    }
    if (kickSweep)
    {
        // Pitch, Drop, Drop Time, Tail, Body, Body Shape, Overtone, Overtone Lvl, Click, Noise, Noise Decay, Noise Color, Drive
        for (size_t i : { (size_t) 14, (size_t) 4, (size_t) 5, (size_t) 17, (size_t) 3, (size_t) 20, (size_t) 18, (size_t) 19, (size_t) 21, (size_t) 22, (size_t) 23, (size_t) 9, (size_t) 15, (size_t) 16, (size_t) 12, (size_t) 10 })
            layoutCurveRow (kickCurveRows[i]);
    }
    else
    {
        const size_t sectionStarts[] = { 0, 4, 6, 9, 10 };
        size_t nextSection = 0;
        for (size_t i = 0; i < kickCurveRows.size(); ++i)
        {
            if (nextSection < std::size (sectionStarts) && sectionStarts[nextSection] == i)
            {
                if (i > 0)
                    area.removeFromTop (6);
                kickSectionLabels[nextSection++].setBounds (area.removeFromTop (22));
                area.removeFromTop (4);
            }
            if (i + 1 < kickCurveRows.size() && ! kickCurveRows[i].hidden)      // the last row (Delay Send) is laid out at the top of the page
                layoutCurveRow (kickCurveRows[i]);
        }
    }

    layoutLayerPanel (kickLayerPanel, area);

    return area.getY();
}

int MainComponent::layoutBassSection (juce::Rectangle<int> area)
{
    auto bassHeader = area.removeFromTop (28);
    bassPitchRangeLabel.setBounds (bassHeader.removeFromRight (100));
    bassTitleLabel.setBounds (bassHeader.removeFromLeft (200));
    bassTriggerButton.setBounds (bassHeader.removeFromLeft (90));
    bassHeader.removeFromLeft (6);
    bassClearButton.setBounds (bassHeader.removeFromLeft (70));
    bassHeader.removeFromLeft (6);
    bassMuteButton.setBounds (bassHeader.removeFromLeft (70));

    area.removeFromTop (8);

    auto bassLengthRow = area.removeFromTop (28);
    bassLengthLabel.setBounds (bassLengthRow.removeFromLeft (60));
    for (auto& btn : bassLengthButtons)
    {
        btn.setBounds (bassLengthRow.removeFromLeft (44));
        bassLengthRow.removeFromLeft (6);
    }
    bassLengthRow.removeFromLeft (20);
    int bassNumPages = (engine.bassPattern().getActiveLength() + RawDub::numSteps - 1) / RawDub::numSteps;
    for (int p = 0; p < maxPages; ++p)
    {
        bassPageButtons[(size_t) p].setVisible (p < bassNumPages && bassNumPages > 1);
        bassPageButtons[(size_t) p].setBounds (bassLengthRow.removeFromLeft (64));
        bassLengthRow.removeFromLeft (6);
    }

    area.removeFromTop (8);

    auto bassPatternBankRow = area.removeFromTop (28);
    bassPatternBankLabel.setBounds (bassPatternBankRow.removeFromLeft (50));
    for (auto& btn : bassPatternBankButtons)
    {
        btn.setBounds (bassPatternBankRow.removeFromLeft (22));
        bassPatternBankRow.removeFromLeft (2);
    }
    bassPatternBankRow.removeFromLeft (8);
    bassSharedLabel.setBounds (bassPatternBankRow.removeFromLeft (130));
    bassMakeUniqueButton.setBounds (bassPatternBankRow.removeFromLeft (90));
    bassPatternBankRow.removeFromLeft (8);
    bassCopyButton.setBounds (bassPatternBankRow.removeFromLeft (60));
    bassPatternBankRow.removeFromLeft (6);
    bassPasteButton.setBounds (bassPatternBankRow.removeFromLeft (60));

    area.removeFromTop (8);

    auto bassEngineRow = area.removeFromTop (28);
    bassLegatoButton.setBounds (bassEngineRow.removeFromLeft (80));

    area.removeFromTop (8);

    auto bassPresetRow = area.removeFromTop (28);
    bassPresetLabel.setBounds (bassPresetRow.removeFromLeft (60));
    for (auto& btn : bassPresetButtons)
    {
        btn->setBounds (bassPresetRow.removeFromLeft (80));
        bassPresetRow.removeFromLeft (6);
    }

    area.removeFromTop (8);

    // Bass needs real vertical room: it's the only voice with pitch, and at
    // 50px (Kick's height) each semitone gets under 2px - indistinguishable.
    // 160px gives ~6px/semitone across the +/-12 range, enough to actually
    // read a contour.
    auto bassStepRow = area.removeFromTop (160);
    layoutStepRow (bassStepRow, bassStepButtons, engine.bassPattern().getActiveLength(), bassViewPage);

    area.removeFromTop (10);

    // Each row, by default: label + slider, nothing else - identical
    // footprint to a plain ParamRow (see CurveableParamRow's comment in
    // MainComponent.h, "calm by default"). No separate indicator
    // component to position - the title text and value-box colour ARE
    // the indicator (see refreshCurveRow). The curve editor only
    // reserves space while row.curveExpanded is true for a row that
    // actually has a curve - most rows, most of the time, take zero
    // extra height. Interleaved with bassPlainRows (Volume/Delay Send) and
    // the three Transient module headings, same visual order as before
    // this became curveable.
    auto layoutCurveRow = [&] (CurveableParamRow& row)
    {
        // hidden rows take no space
        row.label.setVisible (! row.hidden && currentInstrumentTab == 1);
        row.slider.setVisible (! row.hidden && currentInstrumentTab == 1);
        if (row.hidden)
            return;
        auto rowArea = area.removeFromTop (36);
        row.label.setBounds (rowArea.removeFromLeft (90));
        row.slider.setBounds (rowArea);
        area.removeFromTop (8);

        bool showEditor = activeCurveExists (row) && row.curveExpanded;
        if (showEditor)
        {
            row.curveEditor.setBounds (area.removeFromTop (70));
            area.removeFromTop (6);
        }
    };

    using RawDub::BassParamID;
    auto row = [&] (BassParamID id) { layoutCurveRow (bassCurveRows[(size_t) id]); };
    bassSoundHeading.setBounds (area.removeFromTop (22));
    area.removeFromTop (4);
    for (auto id : { BassParamID::Engine, BassParamID::Weight, BassParamID::Grit, BassParamID::Focus, BassParamID::Fold, BassParamID::Metal, BassParamID::MetalRatio, BassParamID::Instability, BassParamID::Tone, BassParamID::RegisterWeight, BassParamID::RegisterGrit })
        row (id);

    area.removeFromTop (6);
    bassMotionHeading.setBounds (area.removeFromTop (22));
    area.removeFromTop (4);
    for (auto id : { BassParamID::Tune, BassParamID::Length, BassParamID::Glide, BassParamID::Drift,
                     BassParamID::Settle, BassParamID::Speed, BassParamID::Decay, BassParamID::Release, BassParamID::AccentMetalFold, BassParamID::AccentFocus, BassParamID::AccentDecay })
        row (id);

    area.removeFromTop (6);
    for (auto& r : bassPlainRows)
    {
        auto rowArea = area.removeFromTop (36);
        r.label.setBounds (rowArea.removeFromLeft (90));
        r.slider.setBounds (rowArea);
        area.removeFromTop (8);
    }
    layoutCurveRow (bassCurveRows[(size_t) BassParamID::Count]); // Delay Send

    return area.getY();
}

int MainComponent::layoutSkankSection (juce::Rectangle<int> area)
{
    auto skankHeader = area.removeFromTop (28);
    skankPitchRangeLabel.setBounds (skankHeader.removeFromRight (100));
    skankTitleLabel.setBounds (skankHeader.removeFromLeft (150));
    skankTriggerButton.setBounds (skankHeader.removeFromLeft (90));
    skankHeader.removeFromLeft (6);
    skankClearButton.setBounds (skankHeader.removeFromLeft (70));
    skankHeader.removeFromLeft (6);
    skankMuteButton.setBounds (skankHeader.removeFromLeft (70));

    area.removeFromTop (8);

    auto skankLengthRow = area.removeFromTop (28);
    skankLengthLabel.setBounds (skankLengthRow.removeFromLeft (60));
    for (auto& btn : skankLengthButtons)
    {
        btn.setBounds (skankLengthRow.removeFromLeft (44));
        skankLengthRow.removeFromLeft (6);
    }
    skankLengthRow.removeFromLeft (20);
    int skankNumPages = (engine.skankPattern().getActiveLength() + RawDub::numSteps - 1) / RawDub::numSteps;
    for (int p = 0; p < maxPages; ++p)
    {
        skankPageButtons[(size_t) p].setVisible (p < skankNumPages && skankNumPages > 1);
        skankPageButtons[(size_t) p].setBounds (skankLengthRow.removeFromLeft (64));
        skankLengthRow.removeFromLeft (6);
    }

    area.removeFromTop (8);

    auto skankPatternBankRow = area.removeFromTop (28);
    skankPatternBankLabel.setBounds (skankPatternBankRow.removeFromLeft (50));
    for (auto& btn : skankPatternBankButtons)
    {
        btn.setBounds (skankPatternBankRow.removeFromLeft (22));
        skankPatternBankRow.removeFromLeft (2);
    }
    skankPatternBankRow.removeFromLeft (8);
    skankSharedLabel.setBounds (skankPatternBankRow.removeFromLeft (130));
    skankMakeUniqueButton.setBounds (skankPatternBankRow.removeFromLeft (90));
    skankPatternBankRow.removeFromLeft (8);
    skankCopyButton.setBounds (skankPatternBankRow.removeFromLeft (60));
    skankPatternBankRow.removeFromLeft (6);
    skankPasteButton.setBounds (skankPatternBankRow.removeFromLeft (60));

    area.removeFromTop (8);

    auto skankStepRow = area.removeFromTop (120);
    layoutStepRow (skankStepRow, skankStepButtons, engine.skankPattern().getActiveLength(), skankViewPage);

    area.removeFromTop (4);

    auto skankChordQualityRow = area.removeFromTop (22);
    layoutSkankChordQualityLane (skankChordQualityRow);

    area.removeFromTop (10);

    auto skankChordRow = area.removeFromTop (28);
    skankMajorButton.setBounds (skankChordRow.removeFromLeft (70));
    skankChordRow.removeFromLeft (6);
    skankMinorButton.setBounds (skankChordRow.removeFromLeft (70));

    area.removeFromTop (8);

    auto skankEngineRow = area.removeFromTop (28);
    skankEngineLabel.setBounds (skankEngineRow.removeFromLeft (60));
    for (auto& btn : skankEngineButtons)
    {
        btn.setBounds (skankEngineRow.removeFromLeft (70));
        skankEngineRow.removeFromLeft (6);
    }
    skankEngineRow.removeFromLeft (14);
    skankOpenButton.setBounds (skankEngineRow.removeFromLeft (70));

    area.removeFromTop (8);

    auto skankPresetRow = area.removeFromTop (28);
    skankPresetLabel.setBounds (skankPresetRow.removeFromLeft (60));
    for (auto& btn : skankPresetButtons)
    {
        btn->setBounds (skankPresetRow.removeFromLeft (80));
        skankPresetRow.removeFromLeft (6);
    }

    area.removeFromTop (8);

    bool skankSampler = engine.skank.engine.load() == (int) RawDub::SkankEngine::Sampler;
    for (juce::Component* c : { (juce::Component*) &skankSampleRow.loadButton, (juce::Component*) &skankSampleRow.clearButton, (juce::Component*) &skankSampleRow.nameLabel })
        c->setVisible (skankSampler && currentInstrumentTab == 2);
    if (skankSampler)
    {
        layoutSampleRow (skankSampleRow, area.removeFromTop (28));
        area.removeFromTop (8);
    }

    auto layoutCurveRow = [&] (CurveableParamRow& row)
    {
        row.label.setVisible (! row.hidden && currentInstrumentTab == 2);
        row.slider.setVisible (! row.hidden && currentInstrumentTab == 2);
        if (row.hidden)
            return;
        auto rowArea = area.removeFromTop (36);
        row.label.setBounds (rowArea.removeFromLeft (90));
        row.slider.setBounds (rowArea);
        area.removeFromTop (8);

        if (activeCurveExists (row) && row.curveExpanded)
        {
            row.curveEditor.setBounds (area.removeFromTop (70));
            area.removeFromTop (6);
        }
    };

    layoutCurveRow (skankCurveRows[0]); // Tune
    layoutCurveRow (skankCurveRows[1]); // Decay
    layoutCurveRow (skankCurveRows[2]); // Drive
    layoutCurveRow (skankCurveRows[3]); // Delay Send
    layoutCurveRow (skankCurveRows[4]); // SawMix
    for (auto& row : skankEngineRows)
        layoutCurveRow (row);

    for (auto& row : skankPlainRows)
    {
        auto rowArea = area.removeFromTop (36);
        row.label.setBounds (rowArea.removeFromLeft (90));
        row.slider.setBounds (rowArea);
        area.removeFromTop (8);
    }

    return area.getY();
}

int MainComponent::layoutLeadSection (juce::Rectangle<int> area)
{
    auto leadHeader = area.removeFromTop (28);
    leadTitleLabel.setBounds (leadHeader.removeFromLeft (200));
    leadTriggerButton.setBounds (leadHeader.removeFromLeft (90));
    leadHeader.removeFromLeft (6);
    leadClearButton.setBounds (leadHeader.removeFromLeft (70));
    leadHeader.removeFromLeft (6);
    leadMuteButton.setBounds (leadHeader.removeFromLeft (70));

    area.removeFromTop (8);

    auto leadLengthRow = area.removeFromTop (28);
    leadLengthLabel.setBounds (leadLengthRow.removeFromLeft (60));
    for (auto& btn : leadLengthButtons)
    {
        btn.setBounds (leadLengthRow.removeFromLeft (44));
        leadLengthRow.removeFromLeft (6);
    }
    leadLengthRow.removeFromLeft (20);
    int leadNumPages = (engine.leadPattern().getActiveLength() + RawDub::numSteps - 1) / RawDub::numSteps;
    for (int p = 0; p < maxPages; ++p)
    {
        leadPageButtons[(size_t) p].setVisible (p < leadNumPages && leadNumPages > 1);
        leadPageButtons[(size_t) p].setBounds (leadLengthRow.removeFromLeft (64));
        leadLengthRow.removeFromLeft (6);
    }

    area.removeFromTop (8);

    auto leadPatternBankRow = area.removeFromTop (28);
    leadPatternBankLabel.setBounds (leadPatternBankRow.removeFromLeft (50));
    for (auto& btn : leadPatternBankButtons)
    {
        btn.setBounds (leadPatternBankRow.removeFromLeft (22));
        leadPatternBankRow.removeFromLeft (2);
    }
    leadPatternBankRow.removeFromLeft (8);
    leadSharedLabel.setBounds (leadPatternBankRow.removeFromLeft (130));
    leadMakeUniqueButton.setBounds (leadPatternBankRow.removeFromLeft (90));
    leadPatternBankRow.removeFromLeft (8);
    leadCopyButton.setBounds (leadPatternBankRow.removeFromLeft (60));
    leadPatternBankRow.removeFromLeft (6);
    leadPasteButton.setBounds (leadPatternBankRow.removeFromLeft (60));

    area.removeFromTop (8);

    // taller than the drums' rows, like Bass: room to read a melody's contour
    auto leadStepRow = area.removeFromTop (160);
    layoutStepRow (leadStepRow, leadStepButtons, engine.leadPattern().getActiveLength(), leadViewPage);

    area.removeFromTop (10);
    auto engineArea = area.removeFromTop (28);
    layoutChoiceRow (leadEngineRow, engineArea.removeFromLeft (60 + 3 * 76));
    engineArea.removeFromLeft (14);
    leadLegatoButton.setBounds (engineArea.removeFromLeft (80));
    area.removeFromTop (8);
    layoutChoiceRow (leadPresetRow, area.removeFromTop (28), 80);
    area.removeFromTop (8);

    bool sampler = engine.lead.engine.load() == (int) RawDub::LeadEngine::Sampler;
    for (juce::Component* c : { (juce::Component*) &leadSampleRow.loadButton, (juce::Component*) &leadSampleRow.clearButton, (juce::Component*) &leadSampleRow.nameLabel })
        c->setVisible (sampler && currentInstrumentTab == 8);
    if (sampler)
    {
        layoutSampleRow (leadSampleRow, area.removeFromTop (28));
        area.removeFromTop (8);
    }

    for (auto& row : leadCurveRows)
    {
        row.label.setVisible (! row.hidden && currentInstrumentTab == 8);
        row.slider.setVisible (! row.hidden && currentInstrumentTab == 8);
        if (! row.hidden)
            layoutCurveRowInto (row, area);
    }

    for (auto& row : leadPlainRows)
    {
        auto rowArea = area.removeFromTop (36);
        row.label.setBounds (rowArea.removeFromLeft (90));
        row.slider.setBounds (rowArea);
        area.removeFromTop (8);
    }

    return area.getY();
}

int MainComponent::layoutPercSection (juce::Rectangle<int> area)
{
    layoutDrumsHead (area, percPlainRows[0], percCurveRows.back());
    area.removeFromTop (10);
    const bool clap = engine.getDrumEngine (focusedDrum) == DrumEngine::Clap;
    const bool blk = engine.getDrumEngine (focusedDrum) == DrumEngine::Block;
    const bool shk = engine.getDrumEngine (focusedDrum) == DrumEngine::Shaker;
    const bool hts = engine.getDrumEngine (focusedDrum) == DrumEngine::Hat;
    const bool cym = engine.getDrumEngine (focusedDrum) == DrumEngine::Cymbal;
    auto showChoice = [this] (ChoiceRow& row, bool on)
    {
        row.label.setVisible (on && currentInstrumentTab == 7);
        for (auto& b : row.buttons)
            b->setVisible (on && currentInstrumentTab == 7);
    };
    showChoice (percPresetRow, ! clap && ! blk && ! shk && ! hts && ! cym);
    showChoice (percModeRow, ! clap && ! blk && ! shk && ! hts && ! cym);
    showChoice (clapCharacterRow, clap);
    showChoice (clapPresetRow, clap);
    showChoice (blockCharacterRow, blk);
    showChoice (blockPresetRow, blk);
    showChoice (shakerCharacterRow, shk);
    showChoice (shakerPresetRow, shk);
    showChoice (hatCharacterRow, hts);
    showChoice (hatPresetRow, hts);
    showChoice (cymbalCharacterRow, cym);
    showChoice (cymbalPresetRow, cym);
    for (size_t i = 0; i + 1 < percCurveRows.size(); ++i)
    {
        percCurveRows[i].label.setVisible (! clap && ! blk && ! shk && ! hts && ! cym && currentInstrumentTab == 7);
        percCurveRows[i].slider.setVisible (! clap && ! blk && ! shk && ! hts && ! cym && currentInstrumentTab == 7);
    }
    for (auto& row : shakerCurveRows)
    {
        row.label.setVisible (shk && currentInstrumentTab == 7);
        row.slider.setVisible (shk && currentInstrumentTab == 7);
    }
    for (auto& row : hatCurveRows)
    {
        row.label.setVisible (hts && currentInstrumentTab == 7);
        row.slider.setVisible (hts && currentInstrumentTab == 7);
    }
    for (auto& row : cymbalCurveRows)
    {
        row.label.setVisible (cym && currentInstrumentTab == 7);
        row.slider.setVisible (cym && currentInstrumentTab == 7);
    }
    for (auto& row : blockCurveRows)
    {
        row.label.setVisible (blk && currentInstrumentTab == 7);
        row.slider.setVisible (blk && currentInstrumentTab == 7);
    }
    for (auto& row : clapCurveRows)
    {
        row.label.setVisible (clap && currentInstrumentTab == 7);
        row.slider.setVisible (clap && currentInstrumentTab == 7);
    }
    if (clap)
    {
        layoutChoiceRow (clapPresetRow, area.removeFromTop (28), 80);
        area.removeFromTop (8);
        layoutChoiceRow (clapCharacterRow, area.removeFromTop (28), 80);
        area.removeFromTop (10);
        for (auto& row : clapCurveRows)
            layoutCurveRowInto (row, area);
    }
    else if (shk)
    {
        layoutChoiceRow (shakerPresetRow, area.removeFromTop (28), 80);
        area.removeFromTop (8);
        layoutChoiceRow (shakerCharacterRow, area.removeFromTop (28), 80);
        area.removeFromTop (10);
        for (auto& row : shakerCurveRows)
            layoutCurveRowInto (row, area);
    }
    else if (cym)
    {
        layoutChoiceRow (cymbalPresetRow, area.removeFromTop (28), 80);
        area.removeFromTop (8);
        layoutChoiceRow (cymbalCharacterRow, area.removeFromTop (28), 80);
        area.removeFromTop (10);
        for (auto& row : cymbalCurveRows)
            layoutCurveRowInto (row, area);
    }
    else if (hts)
    {
        layoutChoiceRow (hatPresetRow, area.removeFromTop (28), 80);
        area.removeFromTop (8);
        layoutChoiceRow (hatCharacterRow, area.removeFromTop (28), 80);
        area.removeFromTop (10);
        for (auto& row : hatCurveRows)
            layoutCurveRowInto (row, area);
    }
    else if (blk)
    {
        layoutChoiceRow (blockPresetRow, area.removeFromTop (28), 80);
        area.removeFromTop (8);
        layoutChoiceRow (blockCharacterRow, area.removeFromTop (28), 80);
        area.removeFromTop (10);
        for (auto& row : blockCurveRows)
            layoutCurveRowInto (row, area);
    }
    else
    {
        layoutChoiceRow (percPresetRow, area.removeFromTop (28), 80);
        area.removeFromTop (8);
        layoutChoiceRow (percModeRow, area.removeFromTop (28));
        area.removeFromTop (10);

        for (size_t i = 0; i + 1 < percCurveRows.size(); ++i)
            layoutCurveRowInto (percCurveRows[i], area);
    }

    layoutLayerPanel (percLayerPanel, area);

    return area.getY();
}

int MainComponent::layoutSnareSection (juce::Rectangle<int> area)
{
    layoutDrumsHead (area, snarePlainRows[0], snareCurveRows.back());
    area.removeFromTop (10);

    layoutChoiceRow (snareEngineRow, area.removeFromTop (28));
    area.removeFromTop (8);
    layoutChoiceRow (snarePresetRow, area.removeFromTop (28), 80);
    area.removeFromTop (8);
    bool snareModal = fdv().snare.engine.load() == 1;
    setChoiceRowVisible (snareModeRow, snareModal && currentInstrumentTab == 3);
    if (snareModal)
    {
        layoutChoiceRow (snareModeRow, area.removeFromTop (28));
        area.removeFromTop (8);
    }

    auto layoutCurveRow = [&] (CurveableParamRow& row)
    {
        auto rowArea = area.removeFromTop (36);
        row.label.setBounds (rowArea.removeFromLeft (90));
        row.slider.setBounds (rowArea);
        area.removeFromTop (8);

        if (activeCurveExists (row) && row.curveExpanded)
        {
            row.curveEditor.setBounds (area.removeFromTop (70));
            area.removeFromTop (6);
        }
    };
    for (size_t i = 0; i + 1 < snareCurveRows.size(); ++i)
    {
        auto& row = snareCurveRows[i];
        if (i == 3)   // Resonance: the Sweep engine has none
        {
            row.label.setVisible (! row.hidden && currentInstrumentTab == 3);
            row.slider.setVisible (! row.hidden && currentInstrumentTab == 3);
            if (row.hidden)
                continue;
        }
        layoutCurveRow (row);
    }
    for (auto* rows : { &snareModalRows, &snareSweepRows })
        for (auto& row : *rows)
        {
            row.label.setVisible (! row.hidden && currentInstrumentTab == 3);
            row.slider.setVisible (! row.hidden && currentInstrumentTab == 3);
            if (! row.hidden)
                layoutCurveRow (row);
        }

    layoutLayerPanel (snareLayerPanel, area);

    return area.getY();
}

int MainComponent::layoutHiHatSection (juce::Rectangle<int> area)
{
    layoutDrumsHead (area, hihatPlainRows[0], hihatCurveRows.back());
    area.removeFromTop (10);

    auto layoutCurveRow = [&] (CurveableParamRow& row)
    {
        auto rowArea = area.removeFromTop (36);
        row.label.setBounds (rowArea.removeFromLeft (90));
        row.slider.setBounds (rowArea);
        area.removeFromTop (8);

        if (activeCurveExists (row) && row.curveExpanded)
        {
            row.curveEditor.setBounds (area.removeFromTop (70));
            area.removeFromTop (6);
        }
    };
    for (size_t i = 0; i + 1 < hihatCurveRows.size(); ++i)
        layoutCurveRow (hihatCurveRows[i]);

    layoutLayerPanel (hihatLayerPanel, area);

    return area.getY();
}

int MainComponent::layoutDelaySection (juce::Rectangle<int> area)
{
    auto delayHeader = area.removeFromTop (28);
    delayTitleLabel.setBounds (delayHeader.removeFromLeft (150));
    delayBypassButton.setBounds (delayHeader.removeFromLeft (90));

    area.removeFromTop (8);

    auto delayLengthRow = area.removeFromTop (28);
    delayLengthLabel.setBounds (delayLengthRow.removeFromLeft (60));
    for (auto& btn : delayLengthButtons)
    {
        btn.setBounds (delayLengthRow.removeFromLeft (44));
        delayLengthRow.removeFromLeft (6);
    }

    area.removeFromTop (16);

    auto delaySyncRow = area.removeFromTop (28);
    delaySyncLabel.setBounds (delaySyncRow.removeFromLeft (60));
    for (auto& btn : delaySyncButtons)
    {
        btn.setBounds (delaySyncRow.removeFromLeft (50));
        delaySyncRow.removeFromLeft (6);
    }

    area.removeFromTop (8);

    {
        auto rowArea = area.removeFromTop (36);
        delayTimeRow.label.setBounds (rowArea.removeFromLeft (90));
        delayTimeRow.slider.setBounds (rowArea);
        area.removeFromTop (8);
    }

    auto layoutCurveRow = [&] (CurveableParamRow& row)
    {
        auto rowArea = area.removeFromTop (36);
        row.label.setBounds (rowArea.removeFromLeft (90));
        row.slider.setBounds (rowArea);
        area.removeFromTop (8);

        if (activeCurveExists (row) && row.curveExpanded)
        {
            row.curveEditor.setBounds (area.removeFromTop (70));
            area.removeFromTop (6);
        }
    };
    for (auto& row : delayCurveRows)
        layoutCurveRow (row);

    return area.getY();
}

int MainComponent::layoutSongSection (juce::Rectangle<int> area)
{
    auto header = area.removeFromTop (28);
    songStatusLabel.setBounds (header.removeFromLeft (400));
    addSongSectionButton.setBounds (header.removeFromRight (120));
    header.removeFromRight (8);
    playSongButton.setBounds (header.removeFromRight (100));

    area.removeFromTop (12);

    int len = engine.getSongLength();
    for (int i = 0; i < maxSongSectionRows; ++i)
    {
        if (i >= len)
            break; // invisible rows past the end don't consume layout space

        auto& row = songSectionRows[(size_t) i];
        auto rowArea = area.removeFromTop (32);
        row.upButton.setBounds (rowArea.removeFromLeft (40));
        rowArea.removeFromLeft (4);
        row.downButton.setBounds (rowArea.removeFromLeft (50));
        rowArea.removeFromLeft (8);
        row.labelEditor.setBounds (rowArea.removeFromLeft (140));
        rowArea.removeFromLeft (8);
        row.globalPatternSlider.setBounds (rowArea.removeFromLeft (160));
        rowArea.removeFromLeft (8);
        row.repeatSlider.setBounds (rowArea.removeFromLeft (160));
        rowArea.removeFromLeft (8);
        row.deleteButton.setBounds (rowArea.removeFromLeft (70));

        area.removeFromTop (6);
    }

    return area.getY();
}

void MainComponent::timerCallback()
{
    if (! juce::Process::isForegroundProcess())
        releaseDelayThrows();                 // never leave a send raised when the app loses the keyboard
    updatePlayButtonText();

    // Mute lands in the engine at the next audio block (live-event queue),
    // and undo/redo queue it too, so the buttons follow the engine state.
    {
        juce::TextButton* const muteButtons[] = { &kickMuteButton, &bassMuteButton, &skankMuteButton, &snareMuteButton,
                                                  &hihatMuteButton, &percMuteButton, &leadMuteButton };
        const RawDub::VoiceId ids[] = { RawDub::VoiceId::Kick, RawDub::VoiceId::Bass, RawDub::VoiceId::Skank, RawDub::VoiceId::Snare,
                                        RawDub::VoiceId::HiHat, RawDub::VoiceId::Perc, RawDub::VoiceId::Lead };
        for (size_t i = 0; i < 7; ++i)
        {
            const bool muted = engine.mix[(size_t) ids[i]].mute.load();
            if (muted != lastShownMute[i])
            {
                lastShownMute[i] = muted;
                muteButtons[i]->setColour (juce::TextButton::buttonColourId, muted ? juce::Colours::black : juce::Colours::white);
                muteButtons[i]->setColour (juce::TextButton::textColourOffId, muted ? juce::Colours::white : juce::Colours::black);
            }
        }
    }

    int kickStep = engine.isPlaying() ? engine.getCurrentKickStep() : -1;
    int bassStep = engine.isPlaying() ? engine.getCurrentBassStep() : -1;
    int skankStep = engine.isPlaying() ? engine.getCurrentSkankStep() : -1;
    int snareStep = engine.isPlaying() ? engine.getCurrentSnareStep() : -1;
    int hihatStep = engine.isPlaying() ? engine.getCurrentHiHatStep() : -1;
    int percStep = engine.isPlaying() ? engine.getCurrentPercStep() : -1;
    int leadStep = engine.isPlaying() ? engine.getCurrentLeadStep() : -1;
    int delayStep = engine.isPlaying() ? engine.getCurrentDelayStep() : -1;

    if (kickStep != kickPlayheadStep || bassStep != bassPlayheadStep || skankStep != skankPlayheadStep
        || snareStep != snarePlayheadStep || hihatStep != hihatPlayheadStep || delayStep != delayPlayheadStep
        || percStep != percPlayheadStep || leadStep != leadPlayheadStep)
    {
        kickPlayheadStep = kickStep;
        bassPlayheadStep = bassStep;
        skankPlayheadStep = skankStep;
        snarePlayheadStep = snareStep;
        hihatPlayheadStep = hihatStep;
        percPlayheadStep = percStep;
        leadPlayheadStep = leadStep;
        delayPlayheadStep = delayStep;
        refreshStepColours();
    }

    if (const auto sig = drumBoardSignature(); sig != lastDrumBoardSignature)
    {
        lastDrumBoardSignature = sig;
        drumBoard.repaint();
    }

    int songIndex = engine.isSongModeEngaged() ? engine.getCurrentSongSectionIndex() : -1;
    int songRepeats = engine.isSongModeEngaged() ? engine.getCurrentSongSectionRepeats() : -1;
    if (songIndex != songPlayheadIndex || songRepeats != songPlayheadRepeats)
    {
        songPlayheadIndex = songIndex;
        songPlayheadRepeats = songRepeats;
        refreshSongSection();
    }

    // edge-scroll while a pitch drag holds in the top/bottom band - see
    // bassPitchEdgeScrollDirection/StepButton::edgeZonePx
    if (bassPitchEdgeScrollDirection != 0)
    {
        tickPitchEdgeScroll (RawDub::VoiceId::Bass, bassPitchViewportMin, bassPitchEdgeScrollDirection, bassPitchEdgeScrollStepIndex);
        refreshBassPitchViewport (false);
        refreshStepColours();
    }
    if (skankPitchEdgeScrollDirection != 0)
    {
        tickPitchEdgeScroll (RawDub::VoiceId::Skank, skankPitchViewportMin, skankPitchEdgeScrollDirection, skankPitchEdgeScrollStepIndex);
        refreshSkankPitchViewport (false);
        refreshStepColours();
    }
}

void MainComponent::refreshStepColours()
{
    drumBoard.repaint();
    for (auto& row : stepRows())
    {
        const auto& pattern = edit.currentSteps (row.voice);
        for (int s = 0; s < RawDub::numSteps; ++s)
        {
            const int index = *row.page * RawDub::numSteps + s;
            if (index >= pattern.getActiveLength())
                continue;
            (*row.buttons)[(size_t) s].setRoll (pattern.getRoll (index));
            (*row.buttons)[(size_t) s].setDecayScale (pattern.getDecayScale (index));
        }
    }

    int kickLength = engine.kickPattern().getActiveLength();
    for (int s = 0; s < RawDub::numSteps; ++s)
    {
        int kickIndex = kickViewPage * RawDub::numSteps + s;
        if (kickIndex >= kickLength)
            continue;

        auto& kickBtn = kickStepButtons[(size_t) s];
        kickBtn.setOn (engine.kickPattern().isOn (kickIndex));
        kickBtn.setLevel (engine.kickPattern().getLevel (kickIndex));
        kickBtn.setPlayhead (kickIndex == kickPlayheadStep);
    }

    int bassLength = engine.bassPattern().getActiveLength();
    for (int s = 0; s < RawDub::numSteps; ++s)
    {
        int bassIndex = bassViewPage * RawDub::numSteps + s;
        if (bassIndex >= bassLength)
            continue;

        auto& bassBtn = bassStepButtons[(size_t) s];
        bassBtn.setOn (engine.bassPattern().isOn (bassIndex));
        bassBtn.setLevel (engine.bassPattern().getLevel (bassIndex));
        bassBtn.setSemitoneOffset (engine.bassPattern().getSemitoneOffset (bassIndex));
        bassBtn.setPlayhead (bassIndex == bassPlayheadStep);
    }
    refreshBassGuideLines();

    int skankLength = engine.skankPattern().getActiveLength();
    for (int s = 0; s < RawDub::numSteps; ++s)
    {
        auto& qualityBtn = skankChordQualityButtons[(size_t) s];
        int skankIndex = skankViewPage * RawDub::numSteps + s;
        if (skankIndex >= skankLength)
        {
            qualityBtn.setVisible (false);
            continue;
        }

        auto& skankBtn = skankStepButtons[(size_t) s];
        skankBtn.setOn (engine.skankPattern().isOn (skankIndex));
        skankBtn.setLevel (engine.skankPattern().getLevel (skankIndex));
        skankBtn.setSemitoneOffset (engine.skankPattern().getSemitoneOffset (skankIndex));
        skankBtn.setPlayhead (skankIndex == skankPlayheadStep);

        // chord quality only means anything for an active step - and
        // only when Skank is actually the tab being viewed. This runs
        // every timer tick regardless of which tab is active (same as
        // the rest of this function), so without the tab check it would
        // force these buttons back on over whatever switchInstrumentTab
        // just hid, the moment any Skank step happens to be on.
        if (currentInstrumentTab == 2 && engine.skankPattern().isOn (skankIndex))
        {
            bool minor = engine.skankPatternSlot().getChordIsMinor (skankIndex);
            qualityBtn.setVisible (true);
            qualityBtn.setButtonText (minor ? "min" : "Maj");
            qualityBtn.setColour (juce::TextButton::buttonColourId, minor ? juce::Colours::black : juce::Colours::white);
            qualityBtn.setColour (juce::TextButton::textColourOffId, minor ? juce::Colours::white : juce::Colours::black);
        }
        else
        {
            qualityBtn.setVisible (false);
        }
    }
    refreshSkankGuideLines();

    int snareLength = engine.snarePattern().getActiveLength();
    for (int s = 0; s < RawDub::numSteps; ++s)
    {
        int snareIndex = snareViewPage * RawDub::numSteps + s;
        if (snareIndex >= snareLength)
            continue;

        auto& snareBtn = snareStepButtons[(size_t) s];
        snareBtn.setOn (engine.snarePattern().isOn (snareIndex));
        snareBtn.setLevel (engine.snarePattern().getLevel (snareIndex));
        snareBtn.setPlayhead (snareIndex == snarePlayheadStep);
    }

    int hihatLength = engine.hihatPattern().getActiveLength();
    for (int s = 0; s < RawDub::numSteps; ++s)
    {
        int hihatIndex = hihatViewPage * RawDub::numSteps + s;
        if (hihatIndex >= hihatLength)
            continue;

        auto& hihatBtn = hihatStepButtons[(size_t) s];
        hihatBtn.setOn (engine.hihatPattern().isOn (hihatIndex));
        hihatBtn.setLevel (engine.hihatPattern().getLevel (hihatIndex));
        hihatBtn.setPlayhead (hihatIndex == hihatPlayheadStep);
    }

    int percLength = engine.percPattern().getActiveLength();
    for (int s = 0; s < RawDub::numSteps; ++s)
    {
        int percIndex = percViewPage * RawDub::numSteps + s;
        if (percIndex >= percLength)
            continue;

        auto& percBtn = percStepButtons[(size_t) s];
        percBtn.setOn (engine.percPattern().isOn (percIndex));
        percBtn.setLevel (engine.percPattern().getLevel (percIndex));
        percBtn.setPlayhead (percIndex == percPlayheadStep);
    }
    for (auto& row : percCurveRows)
        row.curveEditor.setPlayheadStep (percPlayheadStep);
    for (auto& row : clapCurveRows)
        row.curveEditor.setPlayheadStep (percPlayheadStep);
    for (auto& row : blockCurveRows)
        row.curveEditor.setPlayheadStep (percPlayheadStep);
    for (auto& row : shakerCurveRows)
        row.curveEditor.setPlayheadStep (percPlayheadStep);
    for (auto& row : hatCurveRows)
        row.curveEditor.setPlayheadStep (percPlayheadStep);
    for (auto& row : cymbalCurveRows)
        row.curveEditor.setPlayheadStep (percPlayheadStep);

    int leadLength = engine.leadPattern().getActiveLength();
    for (int s = 0; s < RawDub::numSteps; ++s)
    {
        int leadIndex = leadViewPage * RawDub::numSteps + s;
        if (leadIndex >= leadLength)
            continue;

        auto& leadBtn = leadStepButtons[(size_t) s];
        leadBtn.setOn (engine.leadPattern().isOn (leadIndex));
        leadBtn.setSemitoneOffset (engine.leadPattern().getSemitoneOffset (leadIndex));
        leadBtn.setLevel (engine.leadPattern().getLevel (leadIndex));
        leadBtn.setPlayhead (leadIndex == leadPlayheadStep);
    }
    for (auto& row : leadCurveRows)
        row.curveEditor.setPlayheadStep (leadPlayheadStep);

    for (auto& row : kickCurveRows)
        row.curveEditor.setPlayheadStep (kickPlayheadStep);
    for (auto& row : bassCurveRows)
        row.curveEditor.setPlayheadStep (bassPlayheadStep);
    for (auto& row : skankCurveRows)
        row.curveEditor.setPlayheadStep (skankPlayheadStep);
    for (auto& row : snareCurveRows)
        row.curveEditor.setPlayheadStep (snarePlayheadStep);
    for (auto& row : hihatCurveRows)
        row.curveEditor.setPlayheadStep (hihatPlayheadStep);
    for (auto& row : delayCurveRows)
        row.curveEditor.setPlayheadStep (delayPlayheadStep);

    // page buttons: black = the page you're viewing/editing, grey = the
    // page currently playing (if different) - same black/white/grey
    // language used everywhere else, just applied to page selection
    auto refreshPageButtons = [] (std::array<juce::TextButton, MainComponent::maxPages>& pageButtons,
                                   int viewPage, int playheadStep)
    {
        int playingPage = playheadStep >= 0 ? playheadStep / RawDub::numSteps : -1;
        for (int p = 0; p < (int) pageButtons.size(); ++p)
        {
            auto colour = juce::Colours::white;
            if (p == viewPage)
                colour = juce::Colours::black;
            else if (p == playingPage)
                colour = juce::Colours::lightgrey;

            auto textColour = (p == viewPage) ? juce::Colours::white : juce::Colours::black;

            pageButtons[(size_t) p].setColour (juce::TextButton::buttonColourId, colour);
            pageButtons[(size_t) p].setColour (juce::TextButton::textColourOffId, textColour);
        }
    };

    refreshPageButtons (kickPageButtons, kickViewPage, kickPlayheadStep);
    refreshPageButtons (bassPageButtons, bassViewPage, bassPlayheadStep);
    refreshPageButtons (skankPageButtons, skankViewPage, skankPlayheadStep);
    refreshPageButtons (snarePageButtons, snareViewPage, snarePlayheadStep);
    refreshPageButtons (hihatPageButtons, hihatViewPage, hihatPlayheadStep);
    refreshPageButtons (percPageButtons, percViewPage, percPlayheadStep);
    refreshPageButtons (leadPageButtons, leadViewPage, leadPlayheadStep);

    // length buttons: black = the length currently active for that voice -
    // same convention as page buttons, so you can tell each voice's
    // length at a glance instead of inferring it from the step row
    auto refreshLengthButtons = [] (std::array<juce::TextButton, 4>& lengthButtons, int activeLength)
    {
        for (int i = 0; i < 4; ++i)
        {
            bool isActive = (lengthOptions[i] == activeLength);
            lengthButtons[(size_t) i].setColour (juce::TextButton::buttonColourId, isActive ? juce::Colours::black : juce::Colours::white);
            lengthButtons[(size_t) i].setColour (juce::TextButton::textColourOffId, isActive ? juce::Colours::white : juce::Colours::black);
        }
    };

    refreshLengthButtons (kickLengthButtons, engine.kickPattern().getActiveLength());
    refreshLengthButtons (bassLengthButtons, engine.bassPattern().getActiveLength());
    refreshLengthButtons (skankLengthButtons, engine.skankPattern().getActiveLength());
    refreshLengthButtons (snareLengthButtons, engine.snarePattern().getActiveLength());
    refreshLengthButtons (hihatLengthButtons, engine.hihatPattern().getActiveLength());
    refreshLengthButtons (percLengthButtons, engine.percPattern().getActiveLength());
    refreshLengthButtons (leadLengthButtons, engine.leadPattern().getActiveLength());
    refreshLengthButtons (delayLengthButtons, engine.delayPattern.getActiveLength());

    // pattern bank buttons: black = the pattern slot currently selected
    // for that instrument - same convention as Length/page buttons
    auto refreshBankButtons = [] (std::array<juce::TextButton, RawDub::AudioEngine::bankSize>& bankButtons, int currentIndex)
    {
        for (int i = 0; i < RawDub::AudioEngine::bankSize; ++i)
        {
            bool isActive = (i == currentIndex);
            bankButtons[(size_t) i].setColour (juce::TextButton::buttonColourId, isActive ? juce::Colours::black : juce::Colours::white);
            bankButtons[(size_t) i].setColour (juce::TextButton::textColourOffId, isActive ? juce::Colours::white : juce::Colours::black);
        }
    };

    refreshBankButtons (kickPatternBankButtons, engine.getCurrentKickPatternIndex());
    refreshBankButtons (bassPatternBankButtons, engine.getCurrentBassPatternIndex());
    refreshBankButtons (skankPatternBankButtons, engine.getCurrentSkankPatternIndex());
    refreshBankButtons (snarePatternBankButtons, engine.getCurrentSnarePatternIndex());
    refreshBankButtons (hihatPatternBankButtons, engine.getCurrentHiHatPatternIndex());
    refreshBankButtons (percPatternBankButtons, engine.getCurrentPercPatternIndex());
    refreshBankButtons (leadPatternBankButtons, engine.getCurrentLeadPatternIndex());

    refreshGlobalPatternButtons();
}

// black = the currently recalled/saved-to slot; unused (never-saved)
// slots read visibly different (grey text) from saved-but-not-current
// ones, so it's clear at a glance which numbers actually hold anything
void MainComponent::refreshGlobalPatternButtons()
{
    for (int i = 0; i < RawDub::AudioEngine::globalPatternBankSize; ++i)
    {
        auto& btn = globalPatternButtons[(size_t) i];
        bool isCurrent = (i == engine.getCurrentGlobalPatternSlot());
        bool isUsed = engine.isGlobalPatternUsed (i);

        auto bg = isCurrent ? juce::Colours::black : juce::Colours::white;
        auto fg = isCurrent ? juce::Colours::white : (isUsed ? juce::Colours::black : juce::Colours::lightgrey);

        btn.setColour (juce::TextButton::buttonColourId, bg);
        btn.setColour (juce::TextButton::textColourOffId, fg);
    }
}

void MainComponent::updatePlayButtonText()
{
    playStopButton.setButtonText (engine.isPlaying() ? "Stop" : "Play");
}

// Every CurveableParamRow's slider value/curve/override state is
// resynced generically by refreshAllOverrideControls (loops
// allCurveableRows) - only the plain (non-curveable) rows and the
// handful of non-slider controls (AM mode/ratio, chord quality, delay
// bypass) need touching individually here.
std::array<MainComponent::StepRow, RawDub::numLegacyVoices> MainComponent::stepRows()
{
    using V = RawDub::VoiceId;
    return { { { V::Kick, &kickStepButtons, &kickViewPage }, { V::Bass, &bassStepButtons, &bassViewPage },
               { V::Skank, &skankStepButtons, &skankViewPage }, { V::Snare, &snareStepButtons, &snareViewPage },
               { V::HiHat, &hihatStepButtons, &hihatViewPage }, { V::Perc, &percStepButtons, &percViewPage },
               { V::Lead, &leadStepButtons, &leadViewPage } } };
}

void MainComponent::wireRollGestures()
{
    for (auto& row : stepRows())
        for (int s = 0; s < RawDub::numSteps; ++s)
        {
            auto& btn = (*row.buttons)[(size_t) s];
            const auto voice = row.voice;
            auto* page = row.page;
            btn.onRollDrag = [this, voice, page, s] (int roll) { edit.setStepRoll (voice, *page * RawDub::numSteps + s, roll); };
            btn.onDecayScaleDrag = [this, voice, page, s] (float scale) { edit.setStepDecayScale (voice, *page * RawDub::numSteps + s, scale); };
        }
}

void MainComponent::setupDrumEngineBoxes()
{
    static const char* const names[RawDub::numDrumEngines] = { "Kick engine", "Snare engine", "Hi-Hat engine", "Perc engine", "Clap engine", "Block engine", "Shaker engine", "Hat engine", "Cymbal engine" };
    // the UI still has the four drum tabs; slots 4-15 have no controls until the DRUMS page
    for (int slot = 0; slot < (int) drumEngineBoxes.size(); ++slot)
    {
        auto& box = drumEngineBoxes[(size_t) slot];
        for (int e = 0; e < RawDub::numDrumEngines; ++e)
            box.addItem (names[e], e + 1);
        box.setSelectedId ((int) engine.getDrumEngine (RawDub::drumSlotVoice (slot)) + 1, juce::dontSendNotification);
        box.onChange = [this, slot]
        {
            edit.changeDrumEngine (RawDub::drumSlotVoice (slot), (RawDub::DrumEngine) (drumEngineBoxes[(size_t) slot].getSelectedId() - 1));
            refreshParamSlidersFromEngine();
        };
        pageContent.addAndMakeVisible (box);
    }
}

void MainComponent::refreshDrumEngineBoxes()
{
    for (int slot = 0; slot < (int) drumEngineBoxes.size(); ++slot)
        drumEngineBoxes[(size_t) slot].setSelectedId ((int) engine.getDrumEngine (RawDub::drumSlotVoice (slot)) + 1, juce::dontSendNotification);
}

void MainComponent::refreshParamSlidersFromEngine()
{
    validateDrumFocus();
    bindDrumRows();
    refreshDrumEngineBoxes();
    refreshAllOverrideControls();
    refreshLayerPanel (kickLayerPanel);
    refreshLayerPanel (snareLayerPanel);
    refreshLayerPanel (hihatLayerPanel);
    refreshBassEngine();
    refreshSkankEngine();
    refreshSampleRow (skankSampleRow);
    refreshSnareEngine();
    refreshKickEngine();
    refreshClapEngine();

    auto refreshMuteButton = [] (juce::TextButton& btn, bool muted)
    {
        btn.setColour (juce::TextButton::buttonColourId, muted ? juce::Colours::black : juce::Colours::white);
        btn.setColour (juce::TextButton::textColourOffId, muted ? juce::Colours::white : juce::Colours::black);
    };

    kickPlainRows[0].slider.setValue ((double) engine.mix[(size_t) focusedDrum].level.load(), juce::dontSendNotification);
    refreshMuteButton (kickMuteButton, engine.mix[(size_t) RawDub::VoiceId::Kick].mute.load());

    bassPlainRows[0].slider.setValue ((double) engine.mix[(size_t) RawDub::VoiceId::Bass].level.load(), juce::dontSendNotification);
    refreshMuteButton (bassMuteButton, engine.mix[(size_t) RawDub::VoiceId::Bass].mute.load());

    skankPlainRows[0].slider.setValue ((double) engine.mix[(size_t) RawDub::VoiceId::Skank].level.load(), juce::dontSendNotification);
    refreshMuteButton (skankMuteButton, engine.mix[(size_t) RawDub::VoiceId::Skank].mute.load());
    refreshPatternSharingIndicators();
    bool isMinor = engine.skank.minorChord.load();
    skankMajorButton.setToggleState (! isMinor, juce::dontSendNotification);
    skankMinorButton.setToggleState (isMinor, juce::dontSendNotification);

    snarePlainRows[0].slider.setValue ((double) engine.mix[(size_t) focusedDrum].level.load(), juce::dontSendNotification);
    refreshMuteButton (snareMuteButton, engine.mix[(size_t) RawDub::VoiceId::Snare].mute.load());
    percPlainRows[0].slider.setValue ((double) engine.mix[(size_t) focusedDrum].level.load(), juce::dontSendNotification);
    refreshMuteButton (percMuteButton, engine.mix[(size_t) RawDub::VoiceId::Perc].mute.load());
    refreshLayerPanel (percLayerPanel);
    refreshPercModes();
    leadPlainRows[0].slider.setValue ((double) engine.mix[(size_t) RawDub::VoiceId::Lead].level.load(), juce::dontSendNotification);
    refreshMuteButton (leadMuteButton, engine.mix[(size_t) RawDub::VoiceId::Lead].mute.load());
    refreshSampleRow (leadSampleRow);
    refreshLeadEngine();

    hihatPlainRows[0].slider.setValue ((double) engine.mix[(size_t) focusedDrum].level.load(), juce::dontSendNotification);
    refreshMuteButton (hihatMuteButton, engine.mix[(size_t) RawDub::VoiceId::HiHat].mute.load());

    delayTimeRow.slider.setValue ((double) engine.delay.timeMs.load(), juce::dontSendNotification);
    refreshDelaySync();
    bool bypassed = engine.delay.bypass.load();
    delayBypassButton.setColour (juce::TextButton::buttonColourId, bypassed ? juce::Colours::black : juce::Colours::white);
    delayBypassButton.setColour (juce::TextButton::textColourOffId, bypassed ? juce::Colours::white : juce::Colours::black);
}

void MainComponent::layoutCurveRowInto (CurveableParamRow& row, juce::Rectangle<int>& area)
{
    auto rowArea = area.removeFromTop (36);
    row.label.setBounds (rowArea.removeFromLeft (90));
    row.slider.setBounds (rowArea);
    area.removeFromTop (8);

    if (activeCurveExists (row) && row.curveExpanded)
    {
        row.curveEditor.setBounds (area.removeFromTop (70));
        area.removeFromTop (6);
    }
}

void MainComponent::setupLayerPanel (LayerPanel& panel, RawDub::DrumLayers& layers, std::array<int, 5> paramIds, int ownerTab,
                                      std::function<RawDub::StepPattern& ()> getPattern,
                                      std::function<RawDub::AudioEngine::OverrideSlots& ()> getOverrideSlots)
{
    panel.layers = &layers;
    for (auto* heading : { &panel.sampleHeading, &panel.machineHeading })
    {
        pageContent.addAndMakeVisible (*heading);
        heading->setFont (juce::Font (14.0f, juce::Font::bold));
    }
    pageContent.addAndMakeVisible (panel.loadButton);
    pageContent.addAndMakeVisible (panel.clearButton);
    pageContent.addAndMakeVisible (panel.nameLabel);

    panel.loadButton.onClick = [this, &panel]
    {
        chooseSample ([this, &panel] (const juce::File& picked)
        {
            panel.layers->loadSample (engine.samples, picked);
            refreshLayerPanel (panel);
        });
    };
    panel.clearButton.onClick = [this, &panel]
    {
        panel.layers->clearSample();
        refreshLayerPanel (panel);
    };

    // ranges must match each instrument's resolve*VoicingOverrides in AudioEngine.cpp
    setupCurveableParam (panel.rows[0], "Level", layers.sampleLevel, 0.0,    1.0,     0.01,  paramIds[0], ownerTab, getPattern, getOverrideSlots);
    setupCurveableParam (panel.rows[1], "Tune",  layers.sampleTune,  -24.0,  24.0,    0.1,   paramIds[1], ownerTab, getPattern, getOverrideSlots);
    setupCurveableParam (panel.rows[2], "Synth", layers.synthLevel,  0.0,    1.0,     0.01,  paramIds[2], ownerTab, getPattern, getOverrideSlots);
    setupCurveableParam (panel.rows[3], "Bits",  layers.bits,        4.0,    16.0,    0.1,   paramIds[3], ownerTab, getPattern, getOverrideSlots);
    setupCurveableParam (panel.rows[4], "Crush", layers.crushHz,     2000.0, 48000.0, 100.0, paramIds[4], ownerTab, getPattern, getOverrideSlots);
    refreshLayerPanel (panel);
}

void MainComponent::chooseSample (std::function<void (const juce::File&)> onPicked)
{
    // start where the last sample came from, else Ableton's installed
    // samples if present (Sampler.h: the user's own content, read in
    // place), else the Music folder
    auto start = lastSampleFolder;
    if (! start.isDirectory())
        for (auto& app : juce::File ("/Applications").findChildFiles (juce::File::findDirectories, false, "Ableton Live*"))
            if (auto samples = app.getChildFile ("Contents/App-Resources/Core Library/Samples"); samples.isDirectory())
                start = samples;
    if (! start.isDirectory())
        start = juce::File::getSpecialLocation (juce::File::userMusicDirectory);

    sampleChooser = std::make_unique<juce::FileChooser> ("Load a sample (a file, or a folder of notes for a multisample)", start,
                                                         "*.wav;*.aif;*.aiff;*.flac");
    sampleChooser->launchAsync (juce::FileBrowserComponent::openMode | juce::FileBrowserComponent::canSelectFiles
                                    | juce::FileBrowserComponent::canSelectDirectories,
                                [this, onPicked] (const juce::FileChooser& fc)
                                {
                                    auto picked = fc.getResult();
                                    if (picked == juce::File())
                                        return;
                                    lastSampleFolder = picked.getParentDirectory();
                                    onPicked (picked);
                                });
}

void MainComponent::setupSampleRow (SampleRow& row, RawDub::SampleSlot& slot)
{
    row.slot = &slot;
    pageContent.addAndMakeVisible (row.loadButton);
    pageContent.addAndMakeVisible (row.clearButton);
    pageContent.addAndMakeVisible (row.nameLabel);
    row.loadButton.onClick = [this, &row]
    {
        chooseSample ([this, &row] (const juce::File& picked)
        {
            row.slot->load (engine.samples, picked);
            refreshSampleRow (row);
        });
    };
    row.clearButton.onClick = [this, &row]
    {
        row.slot->clear();
        refreshSampleRow (row);
    };
    refreshSampleRow (row);
}

void MainComponent::refreshSampleRow (SampleRow& row)
{
    if (row.slot == nullptr)
        return;
    juce::String text = "No sample - Load... a file, or a folder of noted files";
    if (row.slot->error.isNotEmpty())
        text = "Missing: " + juce::File (row.slot->path).getFileName();
    else if (const auto* set = row.slot->set.load())
        text = set->displayName + (set->zones.size() > 1 ? " (" + juce::String ((int) set->zones.size()) + " notes)" : juce::String());
    row.nameLabel.setText (text, juce::dontSendNotification);
    row.clearButton.setEnabled (row.slot->path.isNotEmpty());
}

void MainComponent::layoutSampleRow (SampleRow& row, juce::Rectangle<int> area)
{
    row.loadButton.setBounds (area.removeFromLeft (80));
    area.removeFromLeft (6);
    row.clearButton.setBounds (area.removeFromLeft (60));
    area.removeFromLeft (10);
    row.nameLabel.setBounds (area);
}

void MainComponent::addLayerPanelComponents (LayerPanel& panel, std::vector<juce::Component*>& components)
{
    for (juce::Component* c : { (juce::Component*) &panel.sampleHeading, (juce::Component*) &panel.machineHeading,
                                (juce::Component*) &panel.loadButton, (juce::Component*) &panel.clearButton, (juce::Component*) &panel.nameLabel })
        components.push_back (c);
    for (auto& row : panel.rows)
    {
        components.push_back (&row.label);
        components.push_back (&row.slider);
        components.push_back (&row.curveEditor);
    }
}

void MainComponent::layoutLayerPanel (LayerPanel& panel, juce::Rectangle<int>& area)
{
    area.removeFromTop (6);
    panel.sampleHeading.setBounds (area.removeFromTop (22));
    area.removeFromTop (4);
    auto fileRow = area.removeFromTop (28);
    panel.loadButton.setBounds (fileRow.removeFromLeft (80));
    fileRow.removeFromLeft (6);
    panel.clearButton.setBounds (fileRow.removeFromLeft (60));
    fileRow.removeFromLeft (10);
    panel.nameLabel.setBounds (fileRow);
    area.removeFromTop (8);
    for (int i = 0; i < 3; ++i)
        layoutCurveRowInto (panel.rows[(size_t) i], area);

    area.removeFromTop (6);
    panel.machineHeading.setBounds (area.removeFromTop (22));
    area.removeFromTop (4);
    for (int i = 3; i < 5; ++i)
        layoutCurveRowInto (panel.rows[(size_t) i], area);
}

void MainComponent::refreshLayerPanel (LayerPanel& panel)
{
    if (panel.layers == nullptr)
        return;
    auto& layers = *panel.layers;
    juce::String text = "No sample";
    if (layers.sampleError.isNotEmpty())
        text = "Missing: " + juce::File (layers.samplePath).getFileName();
    else if (const auto* set = layers.sampleSet.load())
        text = set->displayName + (set->zones.size() > 1 ? " (" + juce::String ((int) set->zones.size()) + " notes)" : juce::String());
    panel.nameLabel.setText (text, juce::dontSendNotification);
    panel.clearButton.setEnabled (layers.samplePath.isNotEmpty());
}

// The rows that engines read differently (the six timbre rows, Metal Ratio, Speed and the two accent amounts) are remembered per engine, so switching engine by hand brings back what
// that engine had instead of reinterpreting the previous engine's values (Instability 0.86 is a gentle sweep on D and an extreme on A). An engine not visited yet starts from its first
// preset (A: its defaults). The memory is the app's, not the project's: a loaded project holds the live values only.
const std::array<RawDub::BassParamID, 10>& MainComponent::bassEngineRowIds()
{
    using B = RawDub::BassParamID;
    static const std::array<B, 10> ids { B::Weight, B::Grit, B::Focus, B::Fold, B::Metal, B::MetalRatio, B::Instability, B::Speed, B::AccentMetalFold, B::AccentFocus };
    return ids;
}

void MainComponent::rememberBassEngineRows()
{
    auto& slot = bassEngineMemory[(size_t) bassShownEngine];
    const auto& ids = bassEngineRowIds();
    for (size_t i = 0; i < ids.size(); ++i)
        slot.values[i] = engine.bass.getParam (ids[i])->load();
    slot.valid = true;
}

void MainComponent::changeBassEngineRows()
{
    const int to = RawDub::bassv2::engineIndex (engine.bass.getParam (RawDub::BassParamID::Engine)->load());
    if (to == bassShownEngine)
        return;
    rememberBassEngineRows();
    const auto& ids = bassEngineRowIds();
    RawDub::InstrumentPreset incoming { "Engine rows", {} };
    const auto& slot = bassEngineMemory[(size_t) to];
    if (slot.valid)
        for (size_t i = 0; i < ids.size(); ++i)
            incoming.values.push_back ({ (int) ids[i], slot.values[i] });
    else
    {
        static const char* const first[] = { nullptr, "D Sub", "F Truth", "C Illbient", "E Sub" };
        const RawDub::InstrumentPreset* source = nullptr;
        for (const auto& p : RawDub::bassPresets())
            if (first[to] != nullptr && juce::String (p.name) == first[to])
                source = &p;
        for (auto id : ids)
        {
            float v = RawDub::BassVoice::defaultOf (id);
            if (source != nullptr)
                for (const auto& pv : source->values)
                    if (pv.paramId == (int) id)
                        v = pv.value;
            incoming.values.push_back ({ (int) id, v });
        }
    }
    edit.applyPreset (engine.bass, incoming);
    for (auto& row : bassCurveRows)
        refreshOverrideControls (row);
}

void MainComponent::refreshBassEngine()
{
    using RawDub::BassParamID;
    // the live Engine value decides how the rows that every engine shares are named and displayed
    const int eng = RawDub::bassv2::engineIndex (engine.bass.getParam (BassParamID::Engine)->load());
    bassShownEngine = eng;
    for (auto id : { BassParamID::Weight, BassParamID::Grit, BassParamID::Focus, BassParamID::Fold, BassParamID::Metal, BassParamID::Instability, BassParamID::Speed, BassParamID::AccentMetalFold, BassParamID::AccentFocus })
    {
        auto& r = bassCurveRows[(size_t) id];
        const auto renamed = RawDub::paramtext::engineRowName (eng, (int) id);
        r.baseName = renamed.isNotEmpty() ? renamed : bassAName[(size_t) id];
        refreshCurveRow (r);
        r.slider.updateText();
    }
    bassCurveRows[(size_t) BassParamID::MetalRatio].hidden = eng != RawDub::bassv2::kEngineA;   // A's metal ratio does nothing on D, F or C
    bassCurveRows[(size_t) BassParamID::Instability].hidden = eng == RawDub::bassv2::kEngineC || eng == RawDub::bassv2::kEngineE;   // no pulse width to sweep on C, no instability on E
    bassCurveRows[(size_t) BassParamID::Speed].hidden = eng == RawDub::bassv2::kEngineE;                                            // E has no sweep time
    bassCurveRows[(size_t) BassParamID::AccentFocus].hidden = eng == RawDub::bassv2::kEngineE;                                      // E's accent is Accent Index only
    for (auto id : { BassParamID::RegisterWeight, BassParamID::RegisterGrit })
        bassCurveRows[(size_t) id].hidden = eng != RawDub::bassv2::kEngineA;   // Register belongs to engine A for now (the plan keeps it from spreading before it is heard)
    bool legato = engine.bass.legato.load();
    bassLegatoButton.setColour (juce::TextButton::buttonColourId, legato ? juce::Colours::black : juce::Colours::white);
    bassLegatoButton.setColour (juce::TextButton::textColourOffId, legato ? juce::Colours::white : juce::Colours::black);
    resized();
}

void MainComponent::setupChoiceRow (ChoiceRow& row, const juce::String& label, const juce::StringArray& names, std::function<void (int)> onPick)
{
    row.label.setText (label, juce::dontSendNotification);
    pageContent.addAndMakeVisible (row.label);
    for (int i = 0; i < names.size(); ++i)
    {
        auto button = std::make_unique<juce::TextButton> (names[i]);
        pageContent.addAndMakeVisible (*button);
        button->onClick = [onPick, i] { onPick (i); };
        row.buttons.push_back (std::move (button));
    }
}

void MainComponent::refreshChoiceRow (ChoiceRow& row, int selected)
{
    for (int i = 0; i < (int) row.buttons.size(); ++i)
    {
        bool isActive = (i == selected);
        row.buttons[(size_t) i]->setColour (juce::TextButton::buttonColourId, isActive ? juce::Colours::black : juce::Colours::white);
        row.buttons[(size_t) i]->setColour (juce::TextButton::textColourOffId, isActive ? juce::Colours::white : juce::Colours::black);
    }
}

void MainComponent::layoutChoiceRow (ChoiceRow& row, juce::Rectangle<int> area, int buttonWidth)
{
    row.label.setBounds (area.removeFromLeft (60));
    for (auto& button : row.buttons)
    {
        button->setBounds (area.removeFromLeft (buttonWidth));
        area.removeFromLeft (6);
    }
}

void MainComponent::addChoiceRowComponents (ChoiceRow& row, std::vector<juce::Component*>& components)
{
    components.push_back (&row.label);
    for (auto& button : row.buttons)
        components.push_back (button.get());
}

void MainComponent::setChoiceRowVisible (ChoiceRow& row, bool visible)
{
    row.label.setVisible (visible);
    for (auto& button : row.buttons)
        button->setVisible (visible);
}

void MainComponent::refreshLeadEngine()
{
    using RawDub::LeadEngine;
    int current = engine.lead.engine.load();
    refreshChoiceRow (leadEngineRow, current);
    refreshChoiceRow (leadPresetRow, -1);
    bool legato = engine.lead.legato.load();
    leadLegatoButton.setColour (juce::TextButton::buttonColourId, legato ? juce::Colours::black : juce::Colours::white);
    leadLegatoButton.setColour (juce::TextButton::textColourOffId, legato ? juce::Colours::white : juce::Colours::black);

    bool sampler = current == (int) LeadEngine::Sampler;
    leadCurveRows[1].hidden = sampler;                      // Color
    leadCurveRows[2].hidden = sampler;                      // Color Env
    leadCurveRows[3].hidden = current != (int) LeadEngine::FM; // Ratio
    resized();
    for (auto& row : leadCurveRows)
        refreshCurveRow (row);
    refreshSampleRow (leadSampleRow);
}

void MainComponent::refreshClapEngine()
{
    // the Clap and the Block engines share the Perc tab: this shows the rows of whichever the focused voice runs
    const bool clap = engine.getDrumEngine (focusedDrum) == DrumEngine::Clap;
    const bool blk = engine.getDrumEngine (focusedDrum) == DrumEngine::Block;
    const bool shk = engine.getDrumEngine (focusedDrum) == DrumEngine::Shaker;
    const bool hts = engine.getDrumEngine (focusedDrum) == DrumEngine::Hat;
    const bool cym = engine.getDrumEngine (focusedDrum) == DrumEngine::Cymbal;
    refreshChoiceRow (clapCharacterRow, fdv().clap.character.load());
    refreshChoiceRow (clapPresetRow, -1);
    refreshChoiceRow (blockCharacterRow, fdv().block.character.load());
    refreshChoiceRow (blockPresetRow, -1);
    refreshChoiceRow (shakerCharacterRow, fdv().shaker.character.load());
    refreshChoiceRow (shakerPresetRow, -1);
    refreshChoiceRow (hatCharacterRow, fdv().hat.character.load());
    refreshChoiceRow (hatPresetRow, -1);
    refreshChoiceRow (cymbalCharacterRow, fdv().cymbal.character.load());
    refreshChoiceRow (cymbalPresetRow, -1);
    for (size_t i = 0; i + 1 < percCurveRows.size(); ++i)
        percCurveRows[i].hidden = clap || blk || shk || hts || cym;
    for (auto& row : clapCurveRows)
        row.hidden = ! clap;
    for (auto& row : blockCurveRows)
        row.hidden = ! blk;
    for (auto& row : shakerCurveRows)
        row.hidden = ! shk;
    for (auto& row : hatCurveRows)
        row.hidden = ! hts;
    for (auto& row : cymbalCurveRows)
        row.hidden = ! cym;
    resized();
    for (size_t i = 0; i + 1 < percCurveRows.size(); ++i)
        refreshCurveRow (percCurveRows[i]);
    for (auto& row : clapCurveRows)
        refreshCurveRow (row);
    for (auto& row : blockCurveRows)
        refreshCurveRow (row);
    for (auto& row : shakerCurveRows)
        refreshCurveRow (row);
    for (auto& row : hatCurveRows)
        refreshCurveRow (row);
    for (auto& row : cymbalCurveRows)
        refreshCurveRow (row);
}

void MainComponent::refreshPercModes()
{
    refreshChoiceRow (percModeRow, fdv().perc.modeSet.load());
    refreshChoiceRow (percPresetRow, -1);
}

void MainComponent::refreshKickEngine()
{
    const bool sweep = fdv().kick.engine.load() == 1;
    refreshChoiceRow (kickEngineRow, fdv().kick.engine.load());
    // shared rows keep their knob but take the Sweep engine's names
    const size_t sweepOnly[] = { 14, 15, 16, 17, 18, 19, 20, 21, 22, 23 }, classicOnly[] = { 0, 1, 2, 6, 7, 8, 11, 13 };   // Click (9) is in both
    for (size_t i : sweepOnly)  kickCurveRows[i].hidden = ! sweep;
    for (size_t i : classicOnly) kickCurveRows[i].hidden = sweep;
    kickCurveRows[3].baseName = sweep ? "Body" : "Decay";
    kickCurveRows[4].baseName = sweep ? "Drop" : "Sweep";
    kickCurveRows[5].baseName = sweep ? "Drop Time" : "Sweep Time";
    kickCurveRows[12].baseName = sweep ? "Noise Color" : "Cutoff";
    resized();
    for (size_t i = 0; i + 1 < kickCurveRows.size(); ++i)
        refreshCurveRow (kickCurveRows[i]);
}

void MainComponent::refreshSnareEngine()
{
    const int snareEngineNow = fdv().snare.engine.load();
    const bool modal = snareEngineNow == 1, sweep = snareEngineNow == 2;
    refreshChoiceRow (snareEngineRow, snareEngineNow);
    refreshChoiceRow (snareModeRow, fdv().snare.modeSet.load());
    refreshChoiceRow (snarePresetRow, -1);
    // Ring is the body's length on Sweep (and the modes' ring on Modal); Crack is Modal only; Resonance is not on Sweep; Drop and Drop Time are Sweep only
    snareModalRows[0].hidden = ! (modal || sweep);
    snareModalRows[1].hidden = ! modal;
    snareCurveRows[3].hidden = sweep;
    for (auto& row : snareSweepRows)
        row.hidden = ! sweep;
    snareCurveRows[0].baseName = sweep ? "Pitch" : "Tune";
    snareCurveRows[1].baseName = sweep ? "Noise" : "Noise Mix";
    snareCurveRows[2].baseName = sweep ? "Noise Color" : "Cutoff";
    snareCurveRows[4].baseName = sweep ? "Noise Decay" : "Decay";
    snareModalRows[0].baseName = sweep ? "Body" : "Ring";
    resized();
    for (auto& row : snareCurveRows)
        refreshCurveRow (row);
    for (auto& row : snareModalRows)
        refreshCurveRow (row);
    for (auto& row : snareSweepRows)
        refreshCurveRow (row);
}

void MainComponent::refreshSkankEngine()
{
    using RawDub::SkankEngine;
    int current = engine.skank.engine.load();
    for (int i = 0; i < (int) skankEngineButtons.size(); ++i)
    {
        bool isActive = (i == current);
        skankEngineButtons[(size_t) i].setColour (juce::TextButton::buttonColourId, isActive ? juce::Colours::black : juce::Colours::white);
        skankEngineButtons[(size_t) i].setColour (juce::TextButton::textColourOffId, isActive ? juce::Colours::white : juce::Colours::black);
    }
    bool open = engine.skank.openVoicing.load();
    skankOpenButton.setColour (juce::TextButton::buttonColourId, open ? juce::Colours::black : juce::Colours::white);
    skankOpenButton.setColour (juce::TextButton::textColourOffId, open ? juce::Colours::white : juce::Colours::black);

    skankCurveRows[4].hidden = current != (int) SkankEngine::Classic;                                   // SawMix
    skankEngineRows[2].hidden = current != (int) SkankEngine::FM && current != (int) SkankEngine::Organ; // Color
    resized();
    refreshCurveRow (skankCurveRows[4]);
    for (auto& row : skankEngineRows)
        refreshCurveRow (row);
    refreshSampleRow (skankSampleRow);
}

void MainComponent::refreshDelaySync()
{
    int current = engine.delay.syncDivision.load();
    for (int i = 0; i < RawDub::DubDelay::numSyncDivisions; ++i)
    {
        bool isActive = (i == current);
        delaySyncButtons[(size_t) i].setColour (juce::TextButton::buttonColourId, isActive ? juce::Colours::black : juce::Colours::white);
        delaySyncButtons[(size_t) i].setColour (juce::TextButton::textColourOffId, isActive ? juce::Colours::white : juce::Colours::black);
    }
    delayTimeRow.slider.setEnabled (current == 0);
    delayTimeRow.slider.setAlpha (current == 0 ? 1.0f : 0.35f);
}

// Slider's numeric VALUE only - see MainComponent.h's comment on why
// this is separate from refreshCurveRow. Safe to call on a row with no
// override mechanism at all (early-returns, slider value untouched).
void MainComponent::refreshOverrideControls (CurveableParamRow& row)
{
    if (! row.getOverrideSlots)
        return;
    auto* ov = RawDub::AudioEngine::findOverride (row.getOverrideSlots(), row.paramId);
    bool active = ov != nullptr && ov->active.load();
    row.slider.setValue (active ? (double) ov->value.load() : (double) row.baseParam->load(), juce::dontSendNotification);
    refreshCurveRow (row);
}

void MainComponent::refreshAllOverrideControls()
{
    for (auto* row : allCurveableRows)
        refreshOverrideControls (*row);
}

// Wires one CurveableParamRow to a specific parameter, on any
// instrument - "any continuous parameter can become curve-capable" (see
// project_raw_dub_song_architecture memory) made concrete: this one
// function is what makes every row behave identically, regardless of
// which parameter or instrument it's for. Interaction model: title =
// phrase-level (curve), value box = section-level (override), slider =
// edit whichever is selected - see MainComponent.h's comment on
// CurveableParamRow for the full reasoning. getPattern/getOverrideSlots
// resolve dynamically (see CurveableParamRow's own comment) - a bare
// std::function, not a reference, since the actual pattern/GlobalPattern
// each points to can change independently of this row's own lifetime.
void MainComponent::showCurveShapeMenu (CurveableParamRow& row)
{
    using namespace RawDub::curveshapes;
    struct Item { Shape shape; int cycles, steps; };
    static std::vector<Item> items;          // the menu ids index this table (built once)
    if (items.empty())
    {
        for (int n : { 1, 2, 3, 4, 6, 8, 16, 32, 64 }) items.push_back ({ Shape::sawUp, n, 0 });
        for (int n : { 1, 2, 3, 4, 6, 8, 16, 32, 64 }) items.push_back ({ Shape::sawDown, n, 0 });
        for (auto [c, s] : { std::pair { 1, 4 }, std::pair { 1, 6 }, std::pair { 1, 8 }, std::pair { 2, 3 }, std::pair { 2, 4 }, std::pair { 4, 2 }, std::pair { 8, 4 }, std::pair { 16, 2 }, std::pair { 16, 4 } }) items.push_back ({ Shape::stairsUp, c, s });
        for (auto [c, s] : { std::pair { 1, 4 }, std::pair { 1, 6 }, std::pair { 1, 8 }, std::pair { 2, 3 }, std::pair { 2, 4 }, std::pair { 4, 2 }, std::pair { 8, 4 }, std::pair { 16, 2 }, std::pair { 16, 4 } }) items.push_back ({ Shape::stairsDown, c, s });
    }
    // menu ids: 1-4 depth, 10-13 shift, 20-21 level, 100+ shapes
    enum { depthFull = 1, depthHalf, depthQuarter, depthEighth, shiftStepBack = 10, shiftStepFwd, shiftCycleBack, shiftCycleFwd, levelFlatter = 20, levelSteeper };
    juce::PopupMenu menu, up, down, sUp, sDown, depth, shift, level;
    for (size_t i = 0; i < items.size(); ++i)
    {
        const auto& it = items[i];
        const bool stairs = it.shape == Shape::stairsUp || it.shape == Shape::stairsDown;
        const juce::String text = stairs ? (it.cycles == 1 ? juce::String (it.steps) + " steps" : juce::String (it.cycles) + " x " + juce::String (it.steps) + " steps")
                                         : (it.cycles == 1 ? juce::String ("1 cycle") : juce::String (it.cycles) + " cycles");
        auto& target = it.shape == Shape::sawUp ? up : it.shape == Shape::sawDown ? down : it.shape == Shape::stairsUp ? sUp : sDown;
        target.addItem (100 + (int) i, text);
    }
    menu.addSubMenu ("Saw up", up);
    menu.addSubMenu ("Saw down", down);
    menu.addSubMenu ("Stairs up", sUp);
    menu.addSubMenu ("Stairs down", sDown);
    menu.addSeparator();
    depth.addItem (depthFull, "Full range", true, curveFillDepth == 1.0f);
    depth.addItem (depthHalf, "Half range", true, curveFillDepth == 0.5f);
    depth.addItem (depthQuarter, "Quarter range", true, curveFillDepth == 0.25f);
    depth.addItem (depthEighth, "Eighth range", true, curveFillDepth == 0.125f);
    menu.addSubMenu ("Depth of the next shape", depth);
    menu.addSeparator();
    const bool hasCurve = activeCurve (row) != nullptr;
    shift.addItem (shiftStepBack, "1 step earlier", hasCurve);
    shift.addItem (shiftStepFwd, "1 step later", hasCurve);
    shift.addItem (shiftCycleBack, "1/4 cycle earlier", hasCurve && row.lastFillCycles > 0);
    shift.addItem (shiftCycleFwd, "1/4 cycle later", hasCurve && row.lastFillCycles > 0);
    menu.addSubMenu ("Shift this curve (wraps)", shift);
    level.addItem (levelFlatter, "Flatter (half)", hasCurve);
    level.addItem (levelSteeper, "Steeper (double)", hasCurve);
    menu.addSubMenu ("Level of this curve", level);
    menu.showMenuAsync (juce::PopupMenu::Options(), [this, &row] (int result)
    {
        if (result >= depthFull && result <= depthEighth)
        {
            curveFillDepth = result == depthFull ? 1.0f : result == depthHalf ? 0.5f : result == depthQuarter ? 0.25f : 0.125f;
            return;
        }
        const float v = (float) row.slider.getValue();
        const float centre = row.rangeMax > row.rangeMin ? (v - row.rangeMin) / (row.rangeMax - row.rangeMin) : 0.5f;
        if (result >= shiftStepBack && result <= levelSteeper)
        {
            auto* curve = activeCurve (row);
            if (curve == nullptr)
                return;
            RawDub::curveshapes::Points pts;
            for (int i = 0; i < curve->getPointCount(); ++i)
                pts.emplace_back (curve->getPointPosition (i), curve->getPointValue (i));
            const float step = 1.0f / (float) juce::jmax (1, row.getPattern().getActiveLength());
            const float quarter = row.lastFillCycles > 0 ? 0.25f / (float) row.lastFillCycles : 0.0f;
            const float delta = result == shiftStepBack ? -step : result == shiftStepFwd ? step : result == shiftCycleBack ? -quarter : quarter;
            const auto out = result >= levelFlatter ? RawDub::curveshapes::scaled (pts, result == levelFlatter ? 0.5f : 2.0f) : RawDub::curveshapes::shifted (pts, delta);
            if (out.empty() || ! edit.fillCurve (curveTarget (row), out, centre, result >= levelFlatter ? "Curve level" : "Curve shift"))
                return;
            refreshCurveRow (row);
            resized();
            row.curveEditor.repaint();
            return;
        }
        if (result < 100 || result - 100 >= (int) items.size())
            return;
        const auto& it = items[(size_t) (result - 100)];
        const auto [lo, hi] = RawDub::curveshapes::window (centre, curveFillDepth);
        const auto points = RawDub::curveshapes::make (it.shape, it.cycles, it.steps, lo, hi);
        if (points.empty() || ! edit.fillCurve (curveTarget (row), points, centre))
            return;
        row.lastFillCycles = it.cycles;
        row.curveExpanded = true;
        refreshCurveRow (row);
        resized();
        row.curveEditor.repaint();
    });
}

void MainComponent::setupCurveableParam (CurveableParamRow& row, const juce::String& name, std::atomic<float>& baseParam,
                                          double minV, double maxV, double step, int paramId, int ownerTab,
                                          std::function<RawDub::StepPattern& ()> getPattern,
                                          std::function<RawDub::AudioEngine::OverrideSlots& ()> getOverrideSlots)
{
    row.paramId = paramId;
    row.ownerTab = ownerTab;
    row.baseName = name;
    row.baseParam = &baseParam;
    row.rangeMin = (float) minV;
    row.rangeMax = (float) maxV;
    row.getPattern = std::move (getPattern);
    row.getOverrideSlots = std::move (getOverrideSlots);

    pageContent.addAndMakeVisible (row.label);
    row.label.setText (name, juce::dontSendNotification);

    pageContent.addAndMakeVisible (row.slider);
    row.slider.setSliderStyle (juce::Slider::LinearHorizontal);
    row.slider.setTextBoxStyle (juce::Slider::TextBoxRight, false, 70, 22);
    row.slider.setOverrideCapable (static_cast<bool> (row.getOverrideSlots));
    row.slider.setRange (minV, maxV, step);
    row.slider.setValue ((double) baseParam.load(), juce::dontSendNotification);
    row.slider.setScrollWheelEnabled (false); // page now scrolls under the mouse - a slider must never eat that wheel event

    pageContent.addChildComponent (row.curveEditor); // starts hidden - see refreshCurveRow

    // TITLE click - phrase-level. No curve yet: create one, seeded flat
    // at whatever the slider currently shows (never a silent jump in
    // sound - "a fixed value is simply a flat curve"), and expand it
    // immediately. Curve already exists: toggle the editor open/closed -
    // the curve itself stays fully active for playback either way.
    row.label.onLabelClick = [this, &row]
    {
        if (row.curveExpanded)
        {
            // collapsing - if nothing was ever actually drawn (still
            // just the flat seed from creation, or flattened back down
            // since), remove it outright rather than leave a title still
            // reading "~" for a curve nobody ever shaped - same "a
            // flattened curve is no curve" rule as the slider/point-edit
            // paths use.
            row.curveExpanded = false;
            if (auto* curve = activeCurve (row))
                if (curve->isFlat())
                    edit.removeActiveCurve (curveTarget (row));
        }
        else
        {
            // expanding - materialize into the active scope if it isn't
            // already there (idempotent: no-op if it already has its own
            // curve). This is what lets an active Override "pick up" a
            // dormant pattern curve the first time it's actually opened,
            // seeded from that curve's own shape (see
            // curveAvailableHere's comment) - never a silent jump, and
            // never leaves the editor showing default/blank data for a
            // curve curveAvailableHere just promised was there.
            float v = (float) row.slider.getValue();
            float normalized = row.rangeMax > row.rangeMin ? (v - row.rangeMin) / (row.rangeMax - row.rangeMin) : 0.0f;
            edit.createActiveCurve (curveTarget (row), normalized);
            row.curveExpanded = true;
        }
        refreshCurveRow (row);
        resized();
    };

    // VALUE BOX click - section-level. Only wired for rows that actually
    // have an override mechanism (ValueBoxSlider ignores this entirely
    // otherwise, per setOverrideCapable above).
    row.slider.onValueBoxClick = [this, &row]
    {
        if (! row.getOverrideSlots)
            return;
        // turning it on seeds it with the current base value so nothing
        // jumps - it starts as a no-op. Any curve the override already owns
        // is deliberately left alone either way: toggling off doesn't
        // discard it, so toggling back on picks up where you left it.
        if (! edit.toggleOverride (curveTarget (row), row.baseParam->load()))
            row.curveExpanded = false; // leaving this row's curve scope - nothing to show open
        refreshOverrideControls (row);
        resized();
    };

    // SLIDER - always just edits whichever value is currently selected
    // (section override if active, else the instrument's base value) -
    // unchanged from before curves existed. If a curve is ALSO active,
    // touching the slider REMOVES it outright rather than merely
    // flattening it - a flattened curve is behaviourally identical to no
    // curve, so it doesn't linger as a hidden object once the slider has
    // been used (see MainComponent.h's comment on CurveableParamRow).
    gestureOnDrag (row.slider);   // one drag of a knob = one undo step
    row.slider.onValueChange = [this, &row]
    {
        if (edit.setRowValue (curveTarget (row), *row.baseParam, (float) row.slider.getValue()))
        {
            row.curveExpanded = false;
            refreshCurveRow (row);
            resized();
        }
    };

    row.curveEditor.getPointCount = [this, &row] { auto* c = activeCurve (row); return c ? c->getPointCount() : 2; };
    row.curveEditor.getPointPosition = [this, &row] (int i) { auto* c = activeCurve (row); return c ? c->getPointPosition (i) : (float) i; };
    row.curveEditor.getPointValue = [this, &row] (int i) { auto* c = activeCurve (row); return c ? c->getPointValue (i) : 0.5f; };
    // Point-value edits and removals can flatten a curve too (dragging
    // points together, or removing all but two equal-value anchors) -
    // same auto-removal rule as the slider, checked here via isFlat()
    // since the curve is not reset on this path.
    row.curveEditor.onShowMenu = [this, &row] { showCurveShapeMenu (row); };
    row.curveEditor.onGestureBegin = [this] { edit.beginGesture ("Curve edit"); };
    row.curveEditor.onGestureEnd   = [this] { edit.endGesture(); };
    row.curveEditor.onPointValueChanged = [this, &row] (int i, float v)
    {
        if (edit.setCurvePointValue (curveTarget (row), i, v))
        {
            row.curveExpanded = false;
            refreshCurveRow (row);
            resized();
        }
    };
    row.curveEditor.onPointPositionChanged = [this, &row] (int i, float p) { edit.setCurvePointPosition (curveTarget (row), i, p); };
    row.curveEditor.onAddPoint = [this, &row] (float p, float v) { return edit.insertCurvePoint (curveTarget (row), p, v); };
    row.curveEditor.onRemovePoint = [this, &row] (int i)
    {
        if (edit.removeCurvePoint (curveTarget (row), i))
        {
            row.curveExpanded = false;
            refreshCurveRow (row);
            resized();
        }
    };

    refreshCurveRow (row);
    allCurveableRows.push_back (&row);
}

bool MainComponent::rowOverrideActive (const CurveableParamRow& row) const
{
    if (! row.getOverrideSlots)
        return false;
    auto* ov = RawDub::AudioEngine::findOverride (row.getOverrideSlots(), row.paramId);
    return ov != nullptr && ov->active.load();
}

RawDub::EditController::CurveTarget MainComponent::curveTarget (CurveableParamRow& row)
{
    RawDub::EditController::CurveTarget t;
    t.pattern = &row.getPattern();
    t.overrides = row.getOverrideSlots ? &row.getOverrideSlots() : nullptr;
    t.paramId = row.paramId;
    t.inOverride = rowOverrideActive (row);
    return t;
}

// Read access only: every curve mutation goes through edit.* (S7c).
RawDub::PointCurve* MainComponent::activeCurve (CurveableParamRow& row)
{
    return RawDub::EditController::activeCurve (curveTarget (row));
}

bool MainComponent::activeCurveExists (const CurveableParamRow& row) const
{
    if (rowOverrideActive (row))
    {
        auto* ov = RawDub::AudioEngine::findOverride (row.getOverrideSlots(), row.paramId);
        return ov != nullptr && ov->hasCurve.load();
    }
    return row.getPattern().hasCurve (row.paramId);
}

bool MainComponent::curveAvailableHere (const CurveableParamRow& row) const
{
    if (activeCurveExists (row))
        return true;
    // override active but has no curve of its own YET - the pattern's
    // curve is still there underneath, just dormant (see this function's
    // header comment). Only relevant when override is active: when it's
    // not, activeCurveExists above already checked the pattern directly.
    if (rowOverrideActive (row))
        return row.getPattern().hasCurve (row.paramId);
    return false;
}

// Resyncs one row's title text, value-box colour, and curve-editor
// visibility to its instrument's current pattern state - called
// whenever that state may have changed out from under the UI (pattern
// switch, project load, title/value-box click). Does NOT touch the
// slider's numeric value - that stays whoever last set it
// (refreshParamSlidersFromEngine / refreshOverrideControls), since
// the slider always represents "the last explicit value," independent
// of whatever the curve is doing during playback.
void MainComponent::refreshCurveRow (CurveableParamRow& row)
{
    // Label uses the broader "available here" check (includes a dormant
    // pattern curve sitting under an active override) so the indicator
    // never silently vanishes just because Override was switched on -
    // see curveAvailableHere's comment. Editor visibility below stays on
    // the STRICT in-scope check - a dormant curve isn't directly on
    // screen until the title is actually clicked to materialize it.
    bool hasCurve = activeCurveExists (row);
    row.label.setText (curveAvailableHere (row) ? ("~ " + row.baseName) : row.baseName, juce::dontSendNotification);

    // Gated on this row's OWN instrument tab actually being the one
    // showing - this runs from more than just that tab's local code
    // (e.g. switchInstrumentTab calls it to re-correct its own blanket
    // show/hide), so without this check it would happily re-show a
    // curve editor while a different instrument tab is active, the same
    // visibility bug this project has hit before with other per-tab
    // components.
    bool showEditor = hasCurve && row.curveExpanded && currentInstrumentTab == row.ownerTab && ! row.hidden;
    row.curveEditor.setVisible (showEditor);
    row.curveEditor.setGridDivisions (row.getPattern().getActiveLength());
    row.curveEditor.repaint();

    bool overrideActive = rowOverrideActive (row);
    row.slider.setColour (juce::Slider::textBoxBackgroundColourId, overrideActive ? juce::Colours::black : juce::Colours::white);
    row.slider.setColour (juce::Slider::textBoxTextColourId, overrideActive ? juce::Colours::white : juce::Colours::black);
    row.slider.setColour (juce::Slider::textBoxOutlineColourId, juce::Colours::black);
}

// "Make Unique" indicators - see AudioEngine::globalPatternsReferencingKick
// etc and project_raw_dub_song_architecture memory. Only shown when the
// current pattern is referenced by more than one Global Pattern - sharing
// by exactly one (or zero, e.g. never saved anywhere) isn't "shared" in
// any way that needs surfacing, editing in place is already safe.
void MainComponent::refreshPatternSharingIndicators()
{
    auto formatSharedWith = [] (const std::vector<int>& slots) -> juce::String
    {
        juce::String s = "Also in: ";
        for (size_t i = 0; i < slots.size(); ++i)
        {
            if (i > 0)
                s << ", ";
            s << slots[i];
        }
        return s;
    };

    // This gets called from many places that don't know/care which tab
    // is active (pattern-bank clicks, Global Pattern recall, New/Open,
    // Make Unique - not just switchInstrumentTab), so each instrument's
    // visibility must be gated on its own tab being the current one -
    // otherwise a Bass action could force Kick's indicator visible again
    // over whatever switchInstrumentTab had already hidden.
    auto kickRefs = engine.globalPatternsReferencingKick (engine.getCurrentKickPatternIndex());
    bool kickShared = false;   // the DRUMS page has its own indicator (refreshDrumsPage)
    kickSharedLabel.setVisible (kickShared);
    kickMakeUniqueButton.setVisible (kickShared);
    if (kickShared)
        kickSharedLabel.setText (formatSharedWith (kickRefs), juce::dontSendNotification);

    auto bassRefs = engine.globalPatternsReferencingBass (engine.getCurrentBassPatternIndex());
    bool bassShared = currentInstrumentTab == 1 && bassRefs.size() > 1;
    bassSharedLabel.setVisible (bassShared);
    bassMakeUniqueButton.setVisible (bassShared);
    if (bassShared)
        bassSharedLabel.setText (formatSharedWith (bassRefs), juce::dontSendNotification);

    auto skankRefs = engine.globalPatternsReferencingSkank (engine.getCurrentSkankPatternIndex());
    bool skankShared = currentInstrumentTab == 2 && skankRefs.size() > 1;
    skankSharedLabel.setVisible (skankShared);
    skankMakeUniqueButton.setVisible (skankShared);
    if (skankShared)
        skankSharedLabel.setText (formatSharedWith (skankRefs), juce::dontSendNotification);

    auto snareRefs = engine.globalPatternsReferencingSnare (engine.getCurrentSnarePatternIndex());
    bool snareShared = false;   // the DRUMS page has its own indicator (refreshDrumsPage)
    snareSharedLabel.setVisible (snareShared);
    snareMakeUniqueButton.setVisible (snareShared);
    if (snareShared)
        snareSharedLabel.setText (formatSharedWith (snareRefs), juce::dontSendNotification);

    auto hihatRefs = engine.globalPatternsReferencingHiHat (engine.getCurrentHiHatPatternIndex());
    bool hihatShared = false;   // the DRUMS page has its own indicator (refreshDrumsPage)
    hihatSharedLabel.setVisible (hihatShared);
    hihatMakeUniqueButton.setVisible (hihatShared);
    if (hihatShared)
        hihatSharedLabel.setText (formatSharedWith (hihatRefs), juce::dontSendNotification);

    auto percRefs = engine.globalPatternsReferencingPerc (engine.getCurrentPercPatternIndex());
    bool percShared = false;   // the DRUMS page has its own indicator (refreshDrumsPage)
    percSharedLabel.setVisible (percShared);
    percMakeUniqueButton.setVisible (percShared);
    if (percShared)
        percSharedLabel.setText (formatSharedWith (percRefs), juce::dontSendNotification);

    auto leadRefs = engine.globalPatternsReferencingLead (engine.getCurrentLeadPatternIndex());
    bool leadShared = currentInstrumentTab == 8 && leadRefs.size() > 1;
    leadSharedLabel.setVisible (leadShared);
    leadMakeUniqueButton.setVisible (leadShared);
    if (leadShared)
        leadSharedLabel.setText (formatSharedWith (leadRefs), juce::dontSendNotification);
}

void MainComponent::refreshCopyPasteButtons()
{
    kickPasteButton.setEnabled (engine.hasKickClipboard());
    bassPasteButton.setEnabled (engine.hasBassClipboard());
    skankPasteButton.setEnabled (engine.hasSkankClipboard());
    snarePasteButton.setEnabled (engine.hasSnareClipboard());
    hihatPasteButton.setEnabled (engine.hasHiHatClipboard());
    percPasteButton.setEnabled (engine.hasPercClipboard());
    leadPasteButton.setEnabled (engine.hasLeadClipboard());
}

// Full sync: row visibility/values from engine.song, plus which row (if
// any) is highlighted as currently playing - the section-level
// equivalent of the step playhead every instrument tab already has.
// Called after every structural edit (add/remove/reorder/project load)
// and from the 30Hz timer whenever the playing section/repeat changes -
// see timerCallback. Deliberately does NOT call resized() itself (row
// COUNT changes need that, a playhead-only update doesn't) - callers
// that actually add/remove a row call it themselves afterward, same
// convention as every other structural edit in this app.
void MainComponent::refreshSongSection()
{
    int len = engine.getSongLength();
    bool engaged = engine.isSongModeEngaged();
    int playingIndex = engaged ? engine.getCurrentSongSectionIndex() : -1;

    for (int i = 0; i < maxSongSectionRows; ++i)
    {
        auto& row = songSectionRows[(size_t) i];
        bool visible = i < len;
        row.upButton.setVisible (visible);
        row.downButton.setVisible (visible);
        row.labelEditor.setVisible (visible);
        row.globalPatternSlider.setVisible (visible);
        row.repeatSlider.setVisible (visible);
        row.deleteButton.setVisible (visible);
        if (! visible)
            continue;

        const auto& section = engine.songSectionAt (i);
        row.globalPatternSlider.setValue ((double) (section.globalPatternSlot.load() + 1), juce::dontSendNotification);
        row.repeatSlider.setValue ((double) section.repeatCount.load(), juce::dontSendNotification);
        // an empty label still shows something meaningful rather than a
        // blank row - never overwrites the actual (empty) stored label,
        // this is purely a display fallback
        row.labelEditor.setText (section.label.isNotEmpty() ? section.label : ("Section " + juce::String (i + 1)),
                                  juce::dontSendNotification);

        bool isPlaying = (i == playingIndex);
        row.labelEditor.setColour (juce::Label::backgroundColourId, isPlaying ? juce::Colours::black : juce::Colours::white);
        row.labelEditor.setColour (juce::Label::textColourId, isPlaying ? juce::Colours::white : juce::Colours::black);
    }

    if (playingIndex >= 0 && playingIndex < len)
    {
        const auto& section = engine.songSectionAt (playingIndex);
        juce::String label = section.label.isNotEmpty() ? section.label : ("Section " + juce::String (playingIndex + 1));
        songStatusLabel.setText ("Playing: " + label + " (" + juce::String (engine.getCurrentSongSectionRepeats() + 1)
                                      + "/" + juce::String (section.repeatCount.load()) + ")",
                                  juce::dontSendNotification);
    }
    else
    {
        songStatusLabel.setText ({}, juce::dontSendNotification);
    }
}

void MainComponent::setVoiceLength (RawDub::VoiceId voice, int newLength, int& viewPage)
{
    edit.setPatternLength (voice, newLength);
    viewPage = 0;
    refreshStepColours();
    resized();
}

// "I should immediately see the musical material [a pattern] contains"
// - if its active steps all fit inside the default root-centered view,
// leave the view alone; otherwise shift just enough to include them,
// centering on the pattern's own pitch range if it's wider than one
// window's worth.
int MainComponent::computeAutoCenteredPitchViewportMin (const RawDub::StepPattern& pattern)
{
    constexpr int defaultMin = -12;

    int lo = RawDub::StepPattern::maxSemitoneOffset + 1;
    int hi = -RawDub::StepPattern::maxSemitoneOffset - 1;

    for (int i = 0; i < RawDub::StepPattern::maxLength; ++i)
    {
        if (! pattern.isOn (i))
            continue;

        int off = pattern.getSemitoneOffset (i);
        lo = juce::jmin (lo, off);
        hi = juce::jmax (hi, off);
    }

    if (lo > hi) // no active steps at all
        return defaultMin;

    if (lo >= defaultMin && hi <= defaultMin + pitchViewportSize)
        return defaultMin;

    int center = (lo + hi) / 2;
    return center - pitchViewportSize / 2;
}

// Guide lines only mean anything as a live reference while you're
// actually looking at an existing note or placing/modifying one - never
// all the time (clutter on a grid at rest), and always exactly one
// line, never a survey of the whole pattern: hovering shows that step's
// own pitch, dragging shows the dragged step's live pitch (which sweeps
// through as you drag, so you can see it align against another step's
// bar without needing every pitch drawn at once).
void MainComponent::refreshBassGuideLines()
{
    std::vector<int> pitches;
    if (bassDraggingStepIndex >= 0)
        pitches = { engine.bassPattern().getSemitoneOffset (bassDraggingStepIndex) };
    else if (bassHoveredStepIndex >= 0 && engine.bassPattern().isOn (bassHoveredStepIndex))
        pitches = { engine.bassPattern().getSemitoneOffset (bassHoveredStepIndex) };

    for (auto& btn : bassStepButtons)
        btn.setGuidePitches (pitches);
}

void MainComponent::refreshSkankGuideLines()
{
    std::vector<int> pitches;
    if (skankDraggingStepIndex >= 0)
        pitches = { engine.skankPattern().getSemitoneOffset (skankDraggingStepIndex) };
    else if (skankHoveredStepIndex >= 0 && engine.skankPattern().isOn (skankHoveredStepIndex))
        pitches = { engine.skankPattern().getSemitoneOffset (skankHoveredStepIndex) };

    for (auto& btn : skankStepButtons)
        btn.setGuidePitches (pitches);
}

void MainComponent::refreshBassPitchViewport (bool autoCenter)
{
    if (autoCenter)
        bassPitchViewportMin = computeAutoCenteredPitchViewportMin (engine.bassPattern());
    for (auto& btn : bassStepButtons)
        btn.setPitchViewport (bassPitchViewportMin, bassPitchViewportMin + pitchViewportSize);
    bassPitchRangeLabel.setText (juce::String (bassPitchViewportMin) + ".." + juce::String (bassPitchViewportMin + pitchViewportSize) + " st",
                                  juce::dontSendNotification);
}

void MainComponent::refreshSkankPitchViewport (bool autoCenter)
{
    if (autoCenter)
        skankPitchViewportMin = computeAutoCenteredPitchViewportMin (engine.skankPattern());
    for (auto& btn : skankStepButtons)
        btn.setPitchViewport (skankPitchViewportMin, skankPitchViewportMin + pitchViewportSize);
    skankPitchRangeLabel.setText (juce::String (skankPitchViewportMin) + ".." + juce::String (skankPitchViewportMin + pitchViewportSize) + " st",
                                   juce::dontSendNotification);
}

// shared by both instruments' timerCallback ticks - advances the
// dragged step's pitch by one semitone and scrolls the viewport to
// match, for as long as the edge zone is held (see StepButton::edgeZonePx)
// Sounds a step's note (pitch, level and, for the Skank, chord quality as stored) through the engine's live-event queue. Called while a note is placed or dragged: a drag only sounds again
// when the semitone changed, so holding still or moving within the same note is silent. `force` sounds it even at the offset of the previous audition (a note just placed).
void MainComponent::auditionStep (RawDub::VoiceId v, int stepIndex, bool force)
{
    const auto& steps = edit.currentSteps (v);
    if (! steps.isOn (stepIndex))
        return;
    const int offset = steps.getSemitoneOffset (stepIndex);
    auto& last = lastAuditionedOffset[(size_t) v];
    if (! force && offset == last)
        return;
    last = offset;
    const int minor = v == RawDub::VoiceId::Skank ? (engine.skankPatternSlot().getChordIsMinor (stepIndex) ? 1 : 0) : -1;
    engine.requestAudition (v, offset, steps.getLevel (stepIndex), minor);
}

juce::TextButton* MainComponent::pageButton (RawDub::VoiceId v, int page)
{
    if (page < 0 || page >= maxPages)
        return nullptr;
    using V = RawDub::VoiceId;
    switch (v)
    {
        case V::Kick:  return &kickPageButtons[(size_t) page];
        case V::Bass:  return &bassPageButtons[(size_t) page];
        case V::Skank: return &skankPageButtons[(size_t) page];
        case V::Snare: return &snarePageButtons[(size_t) page];
        case V::HiHat: return &hihatPageButtons[(size_t) page];
        case V::Perc:  return &percPageButtons[(size_t) page];
        case V::Lead:  return &leadPageButtons[(size_t) page];
        default:       return nullptr;
    }
}

void MainComponent::PageMenuListener::mouseDown (const juce::MouseEvent& e)
{
    if (! e.mods.isPopupMenu())
        return;
    for (auto& row : owner.stepRows())
        for (int p = 0; p < maxPages; ++p)
            if (owner.pageButton (row.voice, p) == e.eventComponent)
            {
                owner.showPageCopyMenu (row.voice, p);
                return;
            }
}

// Right-click on a page button: "Copy 1-16 here" for every other page of the pattern. The step data of that page (notes, levels, pitches, lengths, rolls, chord qualities) replaces the one here;
// the curves, which run over the whole pattern, stay as they are. One undo step.
void MainComponent::showPageCopyMenu (RawDub::VoiceId v, int targetPage)
{
    const int pages = (edit.currentSteps (v).getActiveLength() + RawDub::numSteps - 1) / RawDub::numSteps;
    juce::PopupMenu menu;
    for (int p = 0; p < pages; ++p)
        if (p != targetPage)
            menu.addItem (p + 1, "Copy " + juce::String (p * RawDub::numSteps + 1) + "-" + juce::String ((p + 1) * RawDub::numSteps) + " here");
    if (menu.getNumItems() == 0)
        return;
    auto* anchor = pageButton (v, targetPage);
    menu.showMenuAsync (juce::PopupMenu::Options().withTargetComponent (anchor), [this, v, targetPage] (int result)
    {
        if (result <= 0)
            return;
        edit.copyPage (v, result - 1, targetPage);
        refreshStepColours();
    });
}

void MainComponent::tickPitchEdgeScroll (RawDub::VoiceId voice, int& viewportMin, int direction, int stepIndex)
{
    // runs while the pitch drag's gesture is still open (mouse held), so
    // it is part of that drag's single undo step
    int newOffset = juce::jlimit (-RawDub::StepPattern::maxSemitoneOffset, RawDub::StepPattern::maxSemitoneOffset,
                                   edit.currentSteps (voice).getSemitoneOffset (stepIndex) + direction);
    edit.setStepPitch (voice, stepIndex, newOffset);
    auditionStep (voice, stepIndex);
    viewportMin = juce::jlimit (-RawDub::StepPattern::maxSemitoneOffset, RawDub::StepPattern::maxSemitoneOffset - pitchViewportSize,
                                 viewportMin + direction);
}
