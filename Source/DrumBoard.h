#pragma once
#include <JuceHeader.h>
#include "AudioEngine.h"
#include "DrumCatalogue.h"
#include <functional>
#include <vector>

namespace RawDub
{
// The DRUMS board (Phase C): one row per drum voice of the project (up to 16), sharing one 16-step view
// window, and the fixed articulation strip (Roll / Decay / Pitch of the selected voice) below the rows.
//
// It draws from the engine and reports every edit through callbacks, so MainComponent routes them through the
// EditController (the one edit path). Nothing here moves when the selection changes: rows are in slot order,
// the strip is always the same three lanes.
//
// Each row has three separate targets: the mute cell (left), the name (select only, silent; double-click to
// rename) and the key chip (audition hit). A hit on a cell or lane cell follows the gesture grammar:
//   click                    toggle the step
//   horizontal drag          sweep: from an empty step paint on, from a lit step erase the lit steps crossed
//   vertical drag, lit step  level (Ghost / Normal / Accent, 12 pt per notch); on an empty step nothing
//   shift + horizontal       Roll (x1 x2 x3 x4 x6 x8)      alt + horizontal   Decay scale
//   strip lane               vertical drag sets the value; horizontal drag copies the first cell's value
//                            across the lit steps crossed; double-click resets the cell
class DrumBoard : public juce::Component
{
public:
    explicit DrumBoard (AudioEngine& e);

    // ---- what the owner wires up ----
    std::function<void()> onGestureBegin, onGestureEnd;
    std::function<void (VoiceId)> onSelect;                      // silent
    std::function<void (VoiceId)> onAudition;                    // the key chip
    std::function<void (VoiceId)> onToggleMute;
    std::function<void (VoiceId, int step, bool on)> onStepOn;
    std::function<void (VoiceId, int step, StepLevel)> onLevel;
    std::function<void (VoiceId, int step, int roll)> onRoll;
    std::function<void (VoiceId, int step, float scale)> onDecay;
    std::function<void (VoiceId, int step, int semitones)> onPitch;
    std::function<void (VoiceId, const juce::String&)> onRename;
    std::function<void (const CatalogueSound&)> onAddVoice;       // "+ voice": a new voice that starts as this catalogue sound
    std::function<juce::String (int slot)> keyLabel;             // the character on the physical key of a slot

    // ---- state ----
    void refresh();                                               // the voice list or the patterns changed
    VoiceId getSelected() const { return selected; }
    void setSelected (VoiceId v);
    int getViewPage() const { return viewPage; }
    void setViewPage (int page);
    int numPages() const;                                         // from the longest loop among the rows
    int preferredHeight() const;
    // one entry per row of the board, in slot order
    const std::vector<VoiceId>& rows() const { return voices; }

    // ---- component ----
    void paint (juce::Graphics&) override;
    void mouseDown (const juce::MouseEvent&) override;
    void mouseDrag (const juce::MouseEvent&) override;
    void mouseUp (const juce::MouseEvent&) override;
    void mouseDoubleClick (const juce::MouseEvent&) override;

    // geometry, public for the tests of the grammar and for the owner's layout
    struct Metrics
    {
        int rowH = 34, rowGap = 2;
        int muteW = 34, nameW = 104, gap = 4;
        int cellsX = 0, cellW = 0;
        int rowsTop = 0;
        int addRowY = 0;
        int stripY = 0, laneH = 20, pitchH = 112;   // Roll and Decay are one thin line each; Pitch is a tall staircase
        static constexpr int pitchRange = 24;       // semitones shown above and below zero
        int laneY (int k) const { return stripY + 20 + k * (laneH + 2); }
        int laneHeight (int k) const { return k == 2 ? pitchH : laneH; }
    };
    Metrics metrics() const;

private:
    enum class Lane { roll, decay, pitch };
    enum class Target { none, mute, name, chip, cell, add, lane };

    struct Hit
    {
        Target target = Target::none;
        int row = -1;                 // index in voices
        int cell = -1;                // 0..15 within the view window
        Lane lane = Lane::roll;
    };
    Hit hitTest (juce::Point<int>) const;
    int stepIndexOf (int cell) const { return viewPage * numSteps + cell; }
    StepPattern& patternOf (VoiceId v) const;
    int lengthOf (VoiceId v) const;
    bool pitchApplies (VoiceId v) const;
    void showRenameEditor (int row);
    void commitRename();

    // cell gesture (one per mouse press)
    void cellDown (const Hit&, const juce::MouseEvent&);
    void cellDrag (const juce::MouseEvent&);
    void sweepTo (int cell);
    void laneDown (const Hit&, const juce::MouseEvent&);
    void laneDrag (const juce::MouseEvent&);
    int pitchAtY (int y) const;                     // the semitone nearest to a y position in the Pitch row
    void drawPitchRow (juce::Graphics&, const Metrics&);
    void setPitchAt (int cell, int semitones);
    int lastPitchCell = -1;
    void applyLaneValue (VoiceId, Lane, int step, double value);
    double laneValueOf (VoiceId, Lane, int step) const;

    AudioEngine& engine;
    std::vector<VoiceId> voices;
    VoiceId selected = VoiceId::Kick;
    int viewPage = 0;

    struct Gesture
    {
        bool active = false;
        Target target = Target::none;
        int row = -1;
        int startCell = -1, lastCell = -1;
        bool startedLit = false;
        enum class Axis { undecided, horizontal, vertical } axis = Axis::undecided;
        enum class HMode { sweep, roll, decay } hmode = HMode::sweep;
        bool paintOn = true;
        juce::Point<int> startPos;                // screen
        int startLevelIndex = 1;
        int startRoll = 1;
        float startDecay = 1.0f;
        // strip lanes
        Lane lane = Lane::roll;
        double startValue = 0.0;
        double firstValue = 0.0;
        bool moved = false;
        int lastNotch = 0;
    } g;

    std::unique_ptr<juce::TextEditor> renameEditor;
    int renameRow = -1;
    juce::Rectangle<int> addRowBounds() const;

    static constexpr int dragThresholdPx = 4;
    static constexpr int pixelsPerLevel = 12;     // vertical, on a lit step of a drum row
    static constexpr int pixelsPerRollNotch = 30; // horizontal with shift
    static constexpr float pixelsPerDecayDoubling = 60.0f;
};
}
