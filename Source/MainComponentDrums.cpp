// The DRUMS page (Phase C): the board and its strip (DrumBoard), and the editor of the focused voice. The editor
// is the four per-engine panels (rows, presets, sample layer) that already existed, re-pointed at whichever drum
// voice has the focus; this file holds the glue: focus, rebinding, the pattern row, the engine and choke choosers.
#include "MainComponent.h"

using RawDub::VoiceId;
using RawDub::DrumEngine;

int MainComponent::engineTabOf (DrumEngine e)
{
    switch (e)
    {
        case DrumEngine::Kick:  return 0;
        case DrumEngine::Snare: return 3;
        case DrumEngine::HiHat: return 4;
        case DrumEngine::Perc:  return 7;
        case DrumEngine::Clap:  return 7;   // the Clap rows share the Perc tab
        case DrumEngine::Block: return 7;   // and so do the Block rows
        case DrumEngine::Shaker: return 7;  // and the Shaker rows
        case DrumEngine::Hat: return 7;     // and the Hat rows
        case DrumEngine::Cymbal: return 7;  // and the Cymbal rows
        case DrumEngine::Count: break;
    }
    return 0;
}

juce::String MainComponent::drumKeyLabel (int slot) const
{
    return slot >= 0 && slot < 16 ? keyLabels[(size_t) slot] : juce::String();
}

// ---- keyboard performance (C3, C5) ----
// Keys are pads by physical position: key = hit, Shift+key = mute toggle, Alt+key (held) = delay throw, Space =
// play/stop. Nothing happens while a text box has the keyboard, with a modal dialog up, with another window
// active, or with Command/Control held (so Cmd-Z and friends are untouched). Auto-repeat is ignored.
bool MainComponent::handlePadKey (const RawDub::PhysicalKeys::Event& e)
{
    if (juce::ModalComponentManager::getInstance()->getNumModalComponents() > 0)
        return false;
    auto* top = getTopLevelComponent();
    if (top == nullptr || juce::TopLevelWindow::getActiveTopLevelWindow() != top)
        return false;
    if (dynamic_cast<juce::TextEditor*> (juce::Component::getCurrentlyFocusedComponent()) != nullptr)
        return false;
    if (e.commandOrControl)
        return false;

    if (e.space)
    {
        if (e.down && ! e.repeat)
        {
            if (engine.isPlaying())
                engine.stop();
            else
                engine.play();
        }
        return true;
    }
    if (e.slot < 0)
        return false;
    const auto v = RawDub::drumSlotVoice (e.slot);
    auto& throwState = delayThrows[(size_t) e.slot];
    if (! e.down)
    {
        if (throwState.active)                      // the held key is let go: the send goes back
        {
            edit.setTransient (engine.mix[(size_t) v].sends[0], throwState.original);
            throwState.active = false;
        }
        return true;
    }
    if (e.repeat || ! engine.isDrumUsed (v))
        return true;
    if (e.shift)
    {
        edit.setMuted (v, ! engine.mix[(size_t) v].mute.load());
        drumBoard.repaint();
    }
    else if (e.alt)
    {
        if (! throwState.active)
        {
            throwState.active = true;
            throwState.original = engine.mix[(size_t) v].sends[0].load();
            edit.setTransient (engine.mix[(size_t) v].sends[0], 1.0f);
        }
        hitPad (e.slot, false);
    }
    else
        hitPad (e.slot, true);
    return true;
}

// The hit sounds at once; with Rec on and the transport running it is also written to the nearest step of the
// pattern that is playing (one undo step, through the normal edit path). The nearest step is judged from the
// transport position as of the last audio block, so it can be off by one block (about 10 ms).
void MainComponent::hitPad (int slot, bool recordIt)
{
    const auto v = RawDub::drumSlotVoice (slot);
    engine.requestTrigger (v);
    if (recordIt && drumRecording && engine.isPlaying())
    {
        const int length = juce::jmax (1, focusedPatternOf (v).getActiveLength());
        int step = engine.getCurrentStepOf (v);
        if (engine.getStepPhase() >= 0.5f)
            step = (step + 1) % length;
        edit.setStepOn (v, step, true);
        drumBoard.repaint();
    }
}

void MainComponent::releaseDelayThrows()
{
    for (int i = 0; i < RawDub::numDrumSlots; ++i)
        if (delayThrows[(size_t) i].active)
        {
            edit.setTransient (engine.mix[(size_t) RawDub::drumSlotVoice (i)].sends[0], delayThrows[(size_t) i].original);
            delayThrows[(size_t) i].active = false;
        }
}

void MainComponent::setupDrumsPage()
{
    for (int i = 0; i < 16; ++i)
        keyLabels[(size_t) i] = juce::String::fromUTF8 (RawDub::PhysicalKeys::labelForSlot (i).c_str());
    pageContent.addAndMakeVisible (drumRecordButton);
    drumRecordButton.onClick = [this]
    {
        drumRecording = ! drumRecording;
        drumRecordButton.setColour (juce::TextButton::buttonColourId, drumRecording ? juce::Colours::red : juce::Colours::white);
        drumRecordButton.setColour (juce::TextButton::textColourOffId, drumRecording ? juce::Colours::white : juce::Colours::black);
    };
    pageContent.addAndMakeVisible (drumBoard);
    drumBoard.keyLabel = [this] (int slot) { return drumKeyLabel (slot); };
    drumBoard.onGestureBegin = [this] { grabKeyboardFocus(); edit.beginGesture ("Step edit"); };
    drumBoard.onGestureEnd = [this] { edit.endGesture(); refreshDrumsPage(); };
    drumBoard.onSelect = [this] (VoiceId v) { focusDrum (v); };                       // silent: nothing is triggered
    drumBoard.onAudition = [this] (VoiceId v) { grabKeyboardFocus(); engine.requestTrigger (v); };
    drumBoard.onToggleMute = [this] (VoiceId v)
    {
        edit.setMuted (v, ! engine.mix[(size_t) v].mute.load());
        drumBoard.repaint();
    };
    drumBoard.onStepOn = [this] (VoiceId v, int step, bool on)
    {
        edit.setStepOn (v, step, on);
        if (on)
            auditionStep (v, step, true);   // a step switched on sounds, as on the Bass (a step switched off is silent)
        drumBoard.repaint();
    };
    drumBoard.onLevel = [this] (VoiceId v, int step, RawDub::StepLevel l) { edit.setStepLevel (v, step, l); drumBoard.repaint(); };
    drumBoard.onRoll = [this] (VoiceId v, int step, int roll) { edit.setStepRoll (v, step, roll); drumBoard.repaint(); };
    drumBoard.onDecay = [this] (VoiceId v, int step, float scale) { edit.setStepDecayScale (v, step, scale); drumBoard.repaint(); };
    drumBoard.onPitch = [this] (VoiceId v, int step, int semitones) { edit.setStepPitch (v, step, semitones); drumBoard.repaint(); };
    drumBoard.onRename = [this] (VoiceId v, const juce::String& name)
    {
        edit.renameDrumVoice (v, name);
        refreshDrumsPage();
    };
    drumBoard.onAddVoice = [this] (const RawDub::CatalogueSound& sound)
    {
        VoiceId added {};
        if (edit.addDrumVoiceWithSound (sound, added))
        {
            refreshDrumsPage();
            focusDrum (added);
            afterSoundChange();
            engine.requestTrigger (added);   // hear the new voice
        }
    };

    for (int p = 0; p < maxPages; ++p)
    {
        auto& btn = drumPageButtons[(size_t) p];
        btn.setButtonText (juce::String (p * RawDub::numSteps + 1) + "-" + juce::String ((p + 1) * RawDub::numSteps));
        pageContent.addAndMakeVisible (btn);
        btn.onClick = [this, p] { drumBoard.setViewPage (p); refreshDrumsPage(); };
    }

    pageContent.addAndMakeVisible (drumTitleLabel);
    drumTitleLabel.setFont (juce::Font (20.0f, juce::Font::bold));

    setupSoundPicker();

    pageContent.addAndMakeVisible (drumChokeLabel);
    static const char* const chokeNames[3] = { "None", "A", "B" };
    for (int i = 0; i < 3; ++i)
    {
        auto& btn = drumChokeButtons[(size_t) i];
        btn.setButtonText (chokeNames[i]);
        pageContent.addAndMakeVisible (btn);
        btn.onClick = [this, i] { edit.setDrumChokeGroup (focusedDrum, i); refreshDrumsPage(); };
    }

    pageContent.addAndMakeVisible (drumRemoveButton);
    drumRemoveButton.onClick = [this]
    {
        if (edit.removeDrumVoice (focusedDrum))
        {
            validateDrumFocus();
            refreshParamSlidersFromEngine();
            switchInstrumentTab (engineTabOf (engine.getDrumEngine (focusedDrum)), true);
        }
    };

    pageContent.addAndMakeVisible (drumLengthLabel);
    pageContent.addAndMakeVisible (drumLengthDownButton);
    pageContent.addAndMakeVisible (drumLengthUpButton);
    pageContent.addAndMakeVisible (drumLengthValue);
    drumLengthValue.setJustificationType (juce::Justification::centred);
    drumLengthValue.setEditable (false, true, false);                           // double-click to type 1..64
    auto setLength = [this] (int length)
    {
        edit.setPatternLength (focusedDrum, juce::jlimit (1, RawDub::StepPattern::maxLength, length));
        refreshDrumsPage();
        resized();
    };
    drumLengthDownButton.onClick = [this, setLength] { setLength (focusedPattern().getActiveLength() - 1); };
    drumLengthUpButton.onClick = [this, setLength] { setLength (focusedPattern().getActiveLength() + 1); };
    drumLengthValue.onTextChange = [this, setLength] { setLength (drumLengthValue.getText().getIntValue()); };

    pageContent.addAndMakeVisible (drumBankLabel);
    for (int i = 0; i < RawDub::AudioEngine::bankSize; ++i)
    {
        auto& btn = drumBankButtons[(size_t) i];
        btn.setButtonText (juce::String (i + 1));
        pageContent.addAndMakeVisible (btn);
        btn.onClick = [this, i]
        {
            edit.selectPattern (focusedDrum, i);
            drumBoard.setViewPage (0);
            refreshAllOverrideControls();
            refreshDrumsPage();
            resized();
        };
    }
    pageContent.addAndMakeVisible (drumSharedLabel);
    pageContent.addAndMakeVisible (drumUniqueButton);
    drumUniqueButton.onClick = [this] { edit.makeUnique (focusedDrum); refreshDrumsPage(); refreshGlobalPatternButtons(); };
    pageContent.addAndMakeVisible (drumCopyButton);
    drumCopyButton.onClick = [this] { edit.copyPattern (focusedDrum); refreshDrumsPage(); };
    pageContent.addAndMakeVisible (drumPasteButton);
    drumPasteButton.onClick = [this]
    {
        edit.pastePattern (focusedDrum);
        refreshAllOverrideControls();
        refreshDrumsPage();
        resized();
    };
    pageContent.addAndMakeVisible (drumClearButton);
    drumClearButton.onClick = [this]
    {
        edit.clearPattern (focusedDrum);
        refreshAllOverrideControls();
        refreshDrumsPage();
        resized();
    };

    drumsComponents = { &drumBoard, &drumChokeLabel, &drumRemoveButton, &drumLengthLabel, &drumLengthDownButton,
                        &drumLengthUpButton, &drumLengthValue, &drumBankLabel, &drumSharedLabel, &drumUniqueButton, &drumCopyButton,
                        &drumPasteButton, &drumClearButton };
    for (auto& b : drumPageButtons) drumsComponents.push_back (&b);
    for (auto* l : { &drumTypeLabel, &drumOriginLabel, &drumSoundLabel, &drumKitLabel, &drumSoundInfoLabel }) drumsComponents.push_back (l);
    for (auto* c : std::initializer_list<juce::Component*> { &drumPrevSoundButton, &drumNextSoundButton, &drumSoundNameButton, &drumBrowseButton, &drumSaveSoundButton, &drumDeleteSoundButton }) drumsComponents.push_back (c);
    for (auto* group : { &drumTypeButtons, &drumOriginButtons, &drumSoundButtons, &drumKitButtons })
        for (auto& b : *group) drumsComponents.push_back (b.get());
    for (auto& b : drumChokeButtons) drumsComponents.push_back (&b);
    for (auto& b : drumBankButtons) drumsComponents.push_back (&b);

    drumsComponents.push_back (&drumRecordButton);
    keyMonitor = std::make_unique<RawDub::PhysicalKeys::Monitor> ([this] (const RawDub::PhysicalKeys::Event& e) { return handlePadKey (e); });
    hideLegacyDrumChrome();
    validateDrumFocus();
    bindDrumRows();
}

// The four per-voice tabs had their own header, step row, length, page and pattern controls; the board and the pattern
// row replace them. They are taken out of the tab groups (so nothing ever shows them again) and hidden once.
void MainComponent::hideLegacyDrumChrome()
{
    auto drop = [] (std::vector<juce::Component*>& group, juce::Component* c)
    {
        group.erase (std::remove (group.begin(), group.end(), c), group.end());
        c->setVisible (false);
    };
    auto dropAll = [&] (std::vector<juce::Component*>& group, std::initializer_list<juce::Component*> items)
    {
        for (auto* c : items) drop (group, c);
    };
    dropAll (kickComponents, { &kickTriggerButton, &kickClearButton, &kickMuteButton, &kickTitleLabel, &kickLengthLabel, &kickPatternBankLabel,
                               &kickSharedLabel, &kickMakeUniqueButton, &kickCopyButton, &kickPasteButton, &drumEngineBoxes[0] });
    for (auto& b : kickStepButtons) drop (kickComponents, &b);
    for (auto& b : kickLengthButtons) drop (kickComponents, &b);
    for (auto& b : kickPageButtons) drop (kickComponents, &b);
    for (auto& b : kickPatternBankButtons) drop (kickComponents, &b);

    dropAll (snareComponents, { &snareTriggerButton, &snareClearButton, &snareMuteButton, &snareTitleLabel, &snareLengthLabel, &snarePatternBankLabel,
                                &snareSharedLabel, &snareMakeUniqueButton, &snareCopyButton, &snarePasteButton, &drumEngineBoxes[1] });
    for (auto& b : snareStepButtons) drop (snareComponents, &b);
    for (auto& b : snareLengthButtons) drop (snareComponents, &b);
    for (auto& b : snarePageButtons) drop (snareComponents, &b);
    for (auto& b : snarePatternBankButtons) drop (snareComponents, &b);

    dropAll (hihatComponents, { &hihatTriggerButton, &hihatClearButton, &hihatMuteButton, &hihatTitleLabel, &hihatLengthLabel, &hihatPatternBankLabel,
                                &hihatSharedLabel, &hihatMakeUniqueButton, &hihatCopyButton, &hihatPasteButton, &drumEngineBoxes[2] });
    for (auto& b : hihatStepButtons) drop (hihatComponents, &b);
    for (auto& b : hihatLengthButtons) drop (hihatComponents, &b);
    for (auto& b : hihatPageButtons) drop (hihatComponents, &b);
    for (auto& b : hihatPatternBankButtons) drop (hihatComponents, &b);

    dropAll (percComponents, { &percTriggerButton, &percClearButton, &percMuteButton, &percTitleLabel, &percLengthLabel, &percPatternBankLabel,
                               &percSharedLabel, &percMakeUniqueButton, &percCopyButton, &percPasteButton, &drumEngineBoxes[3] });
    for (auto& b : percStepButtons) drop (percComponents, &b);
    for (auto& b : percLengthButtons) drop (percComponents, &b);
    for (auto& b : percPageButtons) drop (percComponents, &b);
    for (auto& b : percPatternBankButtons) drop (percComponents, &b);

    // the plain Volume rows move to the top of the editor (layoutDrumsHead lays them out), the panels keep them in their groups
    // so that they show with the panel
}

void MainComponent::validateDrumFocus()
{
    if (engine.isDrumUsed (focusedDrum))
        return;
    for (int i = 0; i < RawDub::numDrumSlots; ++i)
        if (engine.isDrumUsed (RawDub::drumSlotVoice (i)))
        {
            focusedDrum = RawDub::drumSlotVoice (i);
            break;
        }
    drumBoard.setSelected (focusedDrum);
}

void MainComponent::focusDrum (VoiceId v)
{
    if (! engine.isDrumUsed (v))
        return;
    const bool changed = v != focusedDrum;
    focusedDrum = v;
    drumBoard.setSelected (v);
    if (! changed)
        return;
    soundBrowserOpen = false;   // the browser belongs to the voice it was opened for
    bindDrumRows();
    refreshParamSlidersFromEngine();
    if (isDrumTab (currentInstrumentTab))
        switchInstrumentTab (engineTabOf (engine.getDrumEngine (v)), true);
}

// Points every row of the four panels at the focused voice's own parameters, and forgets which curve editors were open
// (they belong to the voice that was focused before).
void MainComponent::bindDrumRows()
{
    auto bind = [this] (CurveableParamRow& row, DrumEngine kind)
    {
        std::atomic<float>* cell = RawDub::isVoiceParamId (row.paramId)
            ? engine.voiceParamOf (focusedDrum, (RawDub::VoiceParamID) (row.paramId - RawDub::voiceParamIdBase))
            : engine.drumEngineParam (focusedDrum, kind, row.paramId);
        if (cell != nullptr)
            row.baseParam = cell;
        row.curveExpanded = false;
    };
    for (auto& r : kickCurveRows) bind (r, DrumEngine::Kick);
    for (auto& r : snareCurveRows) bind (r, DrumEngine::Snare);
    for (auto& r : snareModalRows) bind (r, DrumEngine::Snare);
    for (auto& r : snareSweepRows) bind (r, DrumEngine::Snare);
    for (auto& r : hihatCurveRows) bind (r, DrumEngine::HiHat);
    for (auto& r : percCurveRows) bind (r, DrumEngine::Perc);
    for (auto& r : clapCurveRows) bind (r, DrumEngine::Clap);
    for (auto& r : blockCurveRows) bind (r, DrumEngine::Block);
    for (auto& r : shakerCurveRows) bind (r, DrumEngine::Shaker);
    for (auto& r : hatCurveRows) bind (r, DrumEngine::Hat);
    for (auto& r : cymbalCurveRows) bind (r, DrumEngine::Cymbal);
    auto bindLayers = [&] (LayerPanel& panel, DrumEngine kind)
    {
        panel.layers = &fdv().layers;
        for (auto& r : panel.rows) bind (r, kind);
    };
    bindLayers (kickLayerPanel, DrumEngine::Kick);
    bindLayers (snareLayerPanel, DrumEngine::Snare);
    bindLayers (hihatLayerPanel, DrumEngine::HiHat);
    bindLayers (percLayerPanel, DrumEngine::Perc);
}

std::uint64_t MainComponent::drumBoardSignature() const
{
    std::uint64_t sig = engine.isPlaying() ? 1 : 0;
    for (int i = 0; i < RawDub::numDrumSlots; ++i)
    {
        const auto v = RawDub::drumSlotVoice (i);
        if (! engine.isDrumUsed (v))
            continue;
        sig = sig * 1099511628211ull + (std::uint64_t) (engine.isPlaying() ? engine.getCurrentStepOf (v) + 1 : 0)
              + (engine.mix[(size_t) v].mute.load() ? 977 : 0);
    }
    return sig;
}

void MainComponent::refreshDrumsPage()
{
    validateDrumFocus();
    drumBoard.refresh();
    const auto v = focusedDrum;
    const bool any = engine.isDrumUsed (v);
    drumTitleLabel.setText (any ? engine.drumSlot (v).name : juce::String(), juce::dontSendNotification);

    auto setOn = [] (juce::TextButton& btn, bool on)
    {
        btn.setColour (juce::TextButton::buttonColourId, on ? juce::Colours::black : juce::Colours::white);
        btn.setColour (juce::TextButton::textColourOffId, on ? juce::Colours::white : juce::Colours::black);
    };
    refreshSoundPicker();
    for (int i = 0; i < 3; ++i)
        setOn (drumChokeButtons[(size_t) i], any && engine.drumSlot (v).chokeGroup.load() == i);
    for (int p = 0; p < maxPages; ++p)
        setOn (drumPageButtons[(size_t) p], p == drumBoard.getViewPage());
    if (! any)
        return;

    auto& pattern = focusedPattern();
    drumLengthValue.setText (juce::String (pattern.getActiveLength()), juce::dontSendNotification);
    const int current = engine.getCurrentPatternIndex (v);
    for (int i = 0; i < RawDub::AudioEngine::bankSize; ++i)
        setOn (drumBankButtons[(size_t) i], i == current);
    const auto refs = engine.globalPatternsReferencing (v, current);
    const bool shared = refs.size() > 1;
    drumSharedLabel.setVisible (shared && isDrumTab (currentInstrumentTab));
    drumUniqueButton.setVisible (shared && isDrumTab (currentInstrumentTab));
    if (shared)
    {
        juce::String text = "Also in: ";
        for (size_t i = 0; i < refs.size(); ++i)
            text << (i > 0 ? ", " : "") << refs[i];
        drumSharedLabel.setText (text, juce::dontSendNotification);
    }
    drumPasteButton.setEnabled (edit.hasClipboard (v));
    drumRemoveButton.setEnabled (true);
    lastDrumBoardSignature = drumBoardSignature();
}

void MainComponent::layoutDrumsHead (juce::Rectangle<int>& area, ParamRow& volumeRow, CurveableParamRow& sendRow)
{
    // the shared view window
    {
        auto pageRow = area.removeFromTop (28);
        drumRecordButton.setBounds (pageRow.removeFromRight (60));
        const int pages = drumBoard.numPages();
        for (int p = 0; p < maxPages; ++p)
        {
            drumPageButtons[(size_t) p].setVisible (p < pages && pages > 1 && isDrumTab (currentInstrumentTab));
            drumPageButtons[(size_t) p].setBounds (pageRow.removeFromLeft (64));
            pageRow.removeFromLeft (6);
        }
    }
    area.removeFromTop (6);
    drumBoard.setBounds (area.removeFromTop (drumBoard.preferredHeight()).withWidth (area.getWidth()));
    area.removeFromTop (14);

    if (! engine.isDrumUsed (focusedDrum))
        return;

    drumTitleLabel.setVisible (false);   // the voice's name is on the board and on the sound row: shown once
    layoutSoundPicker (area);
    area.removeFromTop (8);

    // length (the end of the loop) and the pattern bank
    {
        auto row = area.removeFromTop (28);
        drumLengthLabel.setBounds (row.removeFromLeft (60));
        drumLengthDownButton.setBounds (row.removeFromLeft (30));
        row.removeFromLeft (4);
        drumLengthValue.setBounds (row.removeFromLeft (44));
        row.removeFromLeft (4);
        drumLengthUpButton.setBounds (row.removeFromLeft (30));
        row.removeFromLeft (24);
        drumBankLabel.setBounds (row.removeFromLeft (60));
        for (size_t i = 0; i < drumBankButtons.size(); ++i)
        {
            drumBankButtons[i].setBounds (row.removeFromLeft (i < 9 ? 24 : 32));   // two digits need the room, or JUCE shortens them to "..."
            row.removeFromLeft (2);
        }
    }
    area.removeFromTop (8);
    {
        auto row = area.removeFromTop (28);
        drumSharedLabel.setBounds (row.removeFromLeft (130));
        drumUniqueButton.setBounds (row.removeFromLeft (100));
        row.removeFromLeft (8);
        drumCopyButton.setBounds (row.removeFromLeft (60));
        row.removeFromLeft (6);
        drumPasteButton.setBounds (row.removeFromLeft (60));
        row.removeFromLeft (6);
        drumClearButton.setBounds (row.removeFromLeft (60));
        // the voice's choke group and its removal: at the end of this row
        drumRemoveButton.setBounds (row.removeFromRight (110));
        row.removeFromRight (10);
        for (int i = 2; i >= 0; --i)
        {
            drumChokeButtons[(size_t) i].setBounds (row.removeFromRight (i == 0 ? 52 : 36));
            row.removeFromRight (4);
        }
        drumChokeLabel.setBounds (row.removeFromRight (56));
    }
    area.removeFromTop (14);

    // Volume and Delay Send first
    {
        auto rowArea = area.removeFromTop (36);
        volumeRow.label.setBounds (rowArea.removeFromLeft (90));
        volumeRow.slider.setBounds (rowArea);
        area.removeFromTop (8);
    }
    layoutCurveRowInto (sendRow, area);
}

// ---- the sound picker (DrumCatalogue.h) ----
// Type, then origin filter, then the sounds of that type, then kits. A sound brings its own engine, so the engine is
// never chosen first; the engine's own knobs stay visible below, and the engine selectors that remain (Classic / Sweep,
// Modes) are ways to play with the sound, not ways to find one.
namespace
{
using ButtonList = std::vector<std::unique_ptr<juce::TextButton>>;

void paintChoice (juce::TextButton& btn, bool on)
{
    btn.setColour (juce::TextButton::buttonColourId, on ? juce::Colours::black : juce::Colours::white);
    btn.setColour (juce::TextButton::textColourOffId, on ? juce::Colours::white : juce::Colours::black);
}

// A labelled row of buttons that wraps onto further lines; only the buttons marked shown take part.
void layoutWrapped (juce::Label& label, ButtonList& buttons, const std::vector<bool>& shown, juce::Rectangle<int>& area, int w, bool visible)
{
    const int labelW = 60, gap = 6, lineH = 28;
    const int perLine = juce::jmax (1, (area.getWidth() - labelW + gap) / (w + gap));
    auto line = area.removeFromTop (lineH);
    label.setBounds (line.removeFromLeft (labelW));
    label.setVisible (visible);
    int n = 0;
    for (size_t i = 0; i < buttons.size(); ++i)
    {
        const bool s = i < shown.size() && shown[i];
        buttons[i]->setVisible (s && visible);
        if (! s)
            continue;
        if (n == perLine)
        {
            area.removeFromTop (4);
            line = area.removeFromTop (lineH);
            line.removeFromLeft (labelW);
            n = 0;
        }
        buttons[i]->setBounds (line.removeFromLeft (w));
        line.removeFromLeft (gap);
        ++n;
    }
}
}

int MainComponent::viewedSoundType() const
{
    if (soundViewType >= 0 && soundViewVoice == (int) focusedDrum)
        return soundViewType;
    if (const auto* s = RawDub::soundOf (engine.drumSlot (focusedDrum)))
        return (int) s->type;
    using T = RawDub::SoundType;
    switch (engine.getDrumEngine (focusedDrum))
    {
        case DrumEngine::Kick:   return (int) T::Kick;
        case DrumEngine::Snare:  return (int) T::Snare;
        case DrumEngine::HiHat:
        case DrumEngine::Hat:    return (int) T::ClosedHat;
        case DrumEngine::Perc:   return (int) T::Block;
        case DrumEngine::Clap:   return (int) T::Clap;
        case DrumEngine::Block:  return (int) T::Block;
        case DrumEngine::Shaker: return (int) T::Shaker;
        case DrumEngine::Cymbal: return (int) T::Cymbal;
        case DrumEngine::Count:  break;
    }
    return (int) T::Kick;
}

std::vector<const RawDub::CatalogueSound*> MainComponent::browsedSounds() const
{
    std::vector<const RawDub::CatalogueSound*> out;
    const int type = viewedSoundType();
    auto consider = [&] (const RawDub::CatalogueSound& s)
    {
        if ((int) s.type == type
            && (soundViewOrigin <= 0 || soundViewOrigin > (int) catalogueOrigins.size() || catalogueOrigins[(size_t) soundViewOrigin - 1] == s.origin))
            out.push_back (&s);
    };
    for (const auto& s : RawDub::drumCatalogue())
        consider (s);
    for (const auto* s : RawDub::userSoundViews())
        consider (*s);
    return out;
}

void MainComponent::afterSoundChange()
{
    soundViewType = -1;                  // the picker follows the voice again
    validateDrumFocus();
    bindDrumRows();
    refreshParamSlidersFromEngine();
    switchInstrumentTab (engineTabOf (engine.getDrumEngine (focusedDrum)), true);
    refreshDrumsPage();
    resized();
}

void MainComponent::setupSoundPicker()
{
    using RawDub::SoundType;
    const auto& catalogue = RawDub::drumCatalogue();

    for (auto* l : { &drumTypeLabel, &drumOriginLabel, &drumSoundLabel, &drumKitLabel })
        pageContent.addAndMakeVisible (*l);
    pageContent.addAndMakeVisible (drumSoundInfoLabel);
    drumSoundInfoLabel.setFont (juce::Font (13.0f));

    // the origins present, RawDub last
    for (const auto& s : catalogue)
        if (std::find (catalogueOrigins.begin(), catalogueOrigins.end(), juce::String (s.origin)) == catalogueOrigins.end())
            catalogueOrigins.push_back (s.origin);
    std::stable_sort (catalogueOrigins.begin(), catalogueOrigins.end(),
                      [] (const juce::String& a, const juce::String& b) { return (a == "RawDub") < (b == "RawDub"); });
    catalogueOrigins.push_back (RawDub::userOrigin);   // the personal library, always offered

    auto addButton = [this] (ButtonList& list, const juce::String& text, std::function<void()> onClick)
    {
        auto b = std::make_unique<juce::TextButton> (text);
        pageContent.addAndMakeVisible (*b);
        b->onClick = std::move (onClick);
        list.push_back (std::move (b));
    };

    for (int t = 0; t < (int) SoundType::Count; ++t)
        addButton (drumTypeButtons, RawDub::soundTypeName ((SoundType) t), [this, t]
        {
            soundViewType = t;
            soundViewVoice = (int) focusedDrum;
            refreshDrumsPage();
            resized();
        });

    addButton (drumOriginButtons, "All", [this] { soundViewOrigin = 0; refreshDrumsPage(); resized(); });
    for (size_t i = 0; i < catalogueOrigins.size(); ++i)
        addButton (drumOriginButtons, catalogueOrigins[i], [this, i] { soundViewOrigin = (int) i + 1; refreshDrumsPage(); resized(); });

    growSoundButtons (1);   // the pool follows the list shown (refreshSoundPicker)

    pageContent.addAndMakeVisible (soundBrowserBacking);
    for (auto* b : { &drumSaveSoundButton, &drumDeleteSoundButton, &drumPrevSoundButton, &drumNextSoundButton, &drumSoundNameButton, &drumBrowseButton })
        pageContent.addAndMakeVisible (*b);
    drumPrevSoundButton.setTooltip ("Previous sound (Up / Left arrow)");
    drumNextSoundButton.setTooltip ("Next sound (Down / Right arrow)");
    drumPrevSoundButton.onClick = [this] { browseSound (-1); };
    drumNextSoundButton.onClick = [this] { browseSound (1); };
    drumSoundNameButton.onClick = [this] { setSoundBrowserOpen (! soundBrowserOpen); };
    drumBrowseButton.onClick = [this] { setSoundBrowserOpen (! soundBrowserOpen); };
    drumKitLabel.setText ("Kits", juce::dontSendNotification);

    drumSaveSoundButton.setTooltip ("Keep this voice's sound in your personal library (type as shown above)");
    drumDeleteSoundButton.setTooltip ("Remove this sound from your personal library");
    drumSaveSoundButton.onClick = [this] { askSaveUserSound(); };
    drumDeleteSoundButton.onClick = [this] { deleteUserSound(); };

    const auto& kits = RawDub::drumKits();
    for (size_t k = 0; k < kits.size(); ++k)
        addButton (drumKitButtons, kits[k].name, [this, k]
        {
            if (edit.applyKit (RawDub::drumKits()[k]))
                afterSoundChange();
        });
}

void MainComponent::refreshSoundPicker()
{
    const bool any = engine.isDrumUsed (focusedDrum);
    const int type = viewedSoundType();
    const auto sounds = browsedSounds();
    const auto* current = any ? RawDub::soundOf (engine.drumSlot (focusedDrum)) : nullptr;

    for (size_t t = 0; t < drumTypeButtons.size(); ++t)
        paintChoice (*drumTypeButtons[t], any && (int) t == type);
    for (size_t o = 0; o < drumOriginButtons.size(); ++o)
        paintChoice (*drumOriginButtons[o], (int) o == soundViewOrigin);

    bool mixedOrigins = false;
    for (const auto* s : sounds)
        mixedOrigins = mixedOrigins || std::strcmp (s->origin, sounds.front()->origin) != 0;
    growSoundButtons (sounds.size());
    for (size_t k = 0; k < drumSoundButtons.size(); ++k)
    {
        auto& b = *drumSoundButtons[k];
        if (k < sounds.size())
        {
            const auto& s = *sounds[k];
            b.setButtonText (juce::String (s.name) + (mixedOrigins ? juce::String ("  (") + s.origin + ")" : juce::String()));
            b.setTooltip (juce::String (s.description) + " (" + s.origin + ")");
            paintChoice (b, current == &s);
        }
    }
    drumSoundNameButton.setButtonText (current != nullptr ? juce::String (current->name) + "   (" + current->origin + ")" : (any ? juce::String ("No sound - Browse") : juce::String()));
    drumSoundNameButton.setTooltip (current != nullptr ? juce::String (current->description) + " (" + current->origin + ")" : juce::String ("Choose a sound for this voice"));
    paintChoice (drumBrowseButton, soundBrowserOpen);
    drumSoundInfoLabel.setText (current != nullptr ? juce::String (current->origin) : juce::String(), juce::dontSendNotification);
}

void MainComponent::layoutSoundPicker (juce::Rectangle<int>& area)
{
    const bool tab = isDrumTab (currentInstrumentTab);
    const bool visible = tab && engine.isDrumUsed (focusedDrum);
    const auto& catalogue = RawDub::drumCatalogue();

    // the compact row: the same place and height whatever voice is focused
    {
        auto line = area.removeFromTop (30);
        drumPrevSoundButton.setBounds (line.removeFromLeft (30));
        line.removeFromLeft (4);
        drumSoundNameButton.setBounds (line.removeFromLeft (260));
        line.removeFromLeft (4);
        drumNextSoundButton.setBounds (line.removeFromLeft (30));
        line.removeFromLeft (14);
        drumBrowseButton.setBounds (line.removeFromLeft (90));
        drumSaveSoundButton.setBounds (line.removeFromRight (120));
        for (auto* c : std::initializer_list<juce::Component*> { &drumPrevSoundButton, &drumNextSoundButton, &drumSoundNameButton, &drumBrowseButton, &drumSaveSoundButton })
            c->setVisible (visible);
        drumSoundInfoLabel.setVisible (false);   // the origin is in the name button
    }
    area.removeFromTop (6);

    // the browser opens OVER what lies below the row (it takes no room from it)
    const bool open = soundBrowserOpen && visible;
    auto panel = area.withHeight (2000).reduced (10, 10);
    const int panelStart = panel.getHeight();

    std::vector<bool> typeShown (drumTypeButtons.size());
    for (size_t t = 0; t < typeShown.size(); ++t)
        typeShown[t] = std::any_of (catalogue.begin(), catalogue.end(), [t] (const RawDub::CatalogueSound& s) { return (size_t) s.type == t; });   // an empty type (Synth Perc) stays hidden
    layoutWrapped (drumTypeLabel, drumTypeButtons, typeShown, panel, 104, open);
    panel.removeFromTop (4);

    layoutWrapped (drumOriginLabel, drumOriginButtons, std::vector<bool> (drumOriginButtons.size(), true), panel, 80, open);
    panel.removeFromTop (4);

    growSoundButtons (browsedSounds().size());
    std::vector<bool> soundShown (drumSoundButtons.size(), false);
    for (size_t k = 0; k < browsedSounds().size() && k < soundShown.size(); ++k)
        soundShown[k] = true;
    layoutWrapped (drumSoundLabel, drumSoundButtons, soundShown, panel, 190, open);
    panel.removeFromTop (4);

    layoutWrapped (drumKitLabel, drumKitButtons, std::vector<bool> (drumKitButtons.size(), true), panel, 124, open);
    {
        const auto* current = RawDub::soundOf (engine.drumSlot (focusedDrum));
        const bool mine = open && current != nullptr && std::strcmp (current->origin, RawDub::userOrigin) == 0;
        if (mine)
        {
            panel.removeFromTop (4);
            drumDeleteSoundButton.setBounds (panel.removeFromTop (28).withTrimmedLeft (66).withWidth (190));
            drumDeleteSoundButton.setButtonText ("Delete from my sounds");
        }
        drumDeleteSoundButton.setVisible (mine);
    }

    const int used = panelStart - panel.getHeight();
    soundBrowserBacking.setVisible (open);
    if (open)
    {
        soundBrowserBacking.setBounds (area.withHeight (used + 20));
        soundBrowserBacking.toFront (false);
        for (auto* l : { &drumTypeLabel, &drumOriginLabel, &drumSoundLabel, &drumKitLabel })
            l->toFront (false);
        drumDeleteSoundButton.toFront (false);
        for (auto* group : { &drumTypeButtons, &drumOriginButtons, &drumSoundButtons, &drumKitButtons })
            for (auto& b : *group)
                b->toFront (false);
    }
}

void MainComponent::setSoundBrowserOpen (bool open)
{
    if (soundBrowserOpen == open)
        return;
    soundBrowserOpen = open;
    refreshDrumsPage();
    resized();
}

// Applies a catalogue sound to the focused voice and sounds it.
void MainComponent::pickSound (const RawDub::CatalogueSound& sound)
{
    if (edit.applyCatalogueSound (focusedDrum, sound))
    {
        afterSoundChange();
        engine.requestTrigger (focusedDrum);   // hear the sound just picked
    }
}

// Arrow keys: the previous / next sound of the browsed list (type and origin as shown), wrapping round. From a voice with no catalogue sound, Next starts at the first, Previous at the last.
bool MainComponent::browseSound (int direction)
{
    if (! drumSoundNameButton.isShowing())
        return false;
    const auto sounds = browsedSounds();
    if (sounds.empty())
        return false;
    const auto* current = RawDub::soundOf (engine.drumSlot (focusedDrum));
    const auto n = (int) sounds.size();
    int at = -1;
    for (int i = 0; i < n; ++i)
        if (sounds[(size_t) i] == current)
            at = i;
    const int next = at < 0 ? (direction > 0 ? 0 : n - 1) : (at + direction + n) % n;
    pickSound (*sounds[(size_t) next]);
    return true;
}

// Gives the sound list as many buttons as the shown list needs (a library can outgrow any fixed pool).
void MainComponent::growSoundButtons (size_t count)
{
    while (drumSoundButtons.size() < count)
    {
        const size_t k = drumSoundButtons.size();
        auto b = std::make_unique<juce::TextButton>();
        pageContent.addAndMakeVisible (*b);
        b->onClick = [this, k]
        {
            const auto sounds = browsedSounds();
            if (k < sounds.size())
            {
                pickSound (*sounds[k]);
                setSoundBrowserOpen (false);   // a sound chosen: the browser gives the page back
            }
        };
        drumsComponents.push_back (b.get());
        drumSoundButtons.push_back (std::move (b));
    }
}

// Names the focused voice's sound and keeps it in the personal library, under the type shown above.
void MainComponent::askSaveUserSound()
{
    if (! engine.isDrumUsed (focusedDrum))
        return;
    const auto* current = RawDub::soundOf (engine.drumSlot (focusedDrum));
    auto* window = new juce::AlertWindow ("Save sound", "Name of the sound, kept in your personal library as a " + juce::String (RawDub::soundTypeName ((RawDub::SoundType) viewedSoundType())) + ":",
                                          juce::MessageBoxIconType::NoIcon);
    window->addTextEditor ("name", current != nullptr ? juce::String (current->name) + " mine" : engine.drumSlot (focusedDrum).name);
    window->addButton ("Save", 1, juce::KeyPress (juce::KeyPress::returnKey));
    window->addButton ("Cancel", 0, juce::KeyPress (juce::KeyPress::escapeKey));
    const auto voice = focusedDrum;
    const auto type = (RawDub::SoundType) viewedSoundType();
    window->enterModalState (true, juce::ModalCallbackFunction::create ([this, window, voice, type] (int result)
    {
        std::unique_ptr<juce::AlertWindow> owner (window);
        if (result != 1)
            return;
        if (edit.saveUserSound (voice, window->getTextEditorContents ("name"), type) == nullptr)
            return;
        RawDub::ProjectIO::saveUserSounds (RawDub::ProjectIO::getUserSoundsFile());
        soundViewOrigin = 0;
        soundViewType = -1;
        refreshDrumsPage();
        resized();
    }), false);
}

// Removes the focused voice's library sound (the voice keeps its values, loses the label).
void MainComponent::deleteUserSound()
{
    const auto* current = RawDub::soundOf (engine.drumSlot (focusedDrum));
    if (current == nullptr || std::strcmp (current->origin, RawDub::userOrigin) != 0)
        return;
    RawDub::removeUserSound (*current);
    RawDub::ProjectIO::saveUserSounds (RawDub::ProjectIO::getUserSoundsFile());
    soundViewOrigin = 0;
    refreshDrumsPage();
    resized();
}
