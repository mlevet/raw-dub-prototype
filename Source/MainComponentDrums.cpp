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
    drumBoard.onStepOn = [this] (VoiceId v, int step, bool on) { edit.setStepOn (v, step, on); drumBoard.repaint(); };
    drumBoard.onLevel = [this] (VoiceId v, int step, RawDub::StepLevel l) { edit.setStepLevel (v, step, l); drumBoard.repaint(); };
    drumBoard.onRoll = [this] (VoiceId v, int step, int roll) { edit.setStepRoll (v, step, roll); drumBoard.repaint(); };
    drumBoard.onDecay = [this] (VoiceId v, int step, float scale) { edit.setStepDecayScale (v, step, scale); drumBoard.repaint(); };
    drumBoard.onPitch = [this] (VoiceId v, int step, int semitones) { edit.setStepPitch (v, step, semitones); drumBoard.repaint(); };
    drumBoard.onRename = [this] (VoiceId v, const juce::String& name)
    {
        edit.renameDrumVoice (v, name);
        refreshDrumsPage();
    };
    drumBoard.onAddVoice = [this] (DrumEngine kind)
    {
        VoiceId added {};
        if (edit.addDrumVoice (kind, added))
        {
            refreshDrumsPage();
            focusDrum (added);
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

    static const char* const engineNames[4] = { "Kick", "Snare", "Hi-Hat", "Perc" };
    for (int i = 0; i < 4; ++i)
    {
        auto& btn = drumEngineButtons[(size_t) i];
        btn.setButtonText (engineNames[i]);
        pageContent.addAndMakeVisible (btn);
        btn.onClick = [this, i]
        {
            edit.changeDrumEngine (focusedDrum, (DrumEngine) i);
            bindDrumRows();
            refreshParamSlidersFromEngine();
            switchInstrumentTab (engineTabOf (engine.getDrumEngine (focusedDrum)), true);
        };
    }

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

    drumsComponents = { &drumBoard, &drumTitleLabel, &drumChokeLabel, &drumRemoveButton, &drumLengthLabel, &drumLengthDownButton,
                        &drumLengthUpButton, &drumLengthValue, &drumBankLabel, &drumSharedLabel, &drumUniqueButton, &drumCopyButton,
                        &drumPasteButton, &drumClearButton };
    for (auto& b : drumPageButtons) drumsComponents.push_back (&b);
    for (auto& b : drumEngineButtons) drumsComponents.push_back (&b);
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
    for (int i = 0; i < 4; ++i)
        setOn (drumEngineButtons[(size_t) i], any && (int) engine.getDrumEngine (v) == i);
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

    // the focused voice: name, engine, choke group, remove
    {
        auto header = area.removeFromTop (30);
        drumRemoveButton.setBounds (header.removeFromRight (110));
        header.removeFromRight (10);
        for (int i = 2; i >= 0; --i)
        {
            drumChokeButtons[(size_t) i].setBounds (header.removeFromRight (i == 0 ? 52 : 36));
            header.removeFromRight (4);
        }
        drumChokeLabel.setBounds (header.removeFromRight (56));
        header.removeFromRight (10);
        drumTitleLabel.setBounds (header.removeFromLeft (150));
        for (auto& btn : drumEngineButtons)
        {
            btn.setBounds (header.removeFromLeft (64));
            header.removeFromLeft (4);
        }
    }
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
        for (auto& btn : drumBankButtons)
        {
            btn.setBounds (row.removeFromLeft (22));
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
