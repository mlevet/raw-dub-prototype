#include "DrumBoard.h"
#include <cmath>

namespace RawDub
{
namespace
{
const char* const laneNames[] = { "Roll", "Decay", "Pitch" };

int rollIndexOf (int roll)
{
    for (size_t i = 0; i < StepPattern::rollValues.size(); ++i)
        if (StepPattern::rollValues[i] == roll)
            return (int) i;
    return 0;
}
}

DrumBoard::DrumBoard (AudioEngine& e) : engine (e)
{
    setOpaque (false);
    refresh();
}

StepPattern& DrumBoard::patternOf (VoiceId v) const
{
    return engine.stepsAt (v, engine.getCurrentPatternIndex (v));
}

int DrumBoard::lengthOf (VoiceId v) const
{
    return juce::jmax (1, patternOf (v).getActiveLength());
}

bool DrumBoard::pitchApplies (VoiceId v) const
{
    const auto kind = engine.getDrumEngine (v);
    return kind == DrumEngine::Kick || kind == DrumEngine::Perc || kind == DrumEngine::Block || kind == DrumEngine::Snare;   // the engines whose trigger takes the step's semitones
}

void DrumBoard::refresh()
{
    voices.clear();
    for (int i = 0; i < numDrumSlots; ++i)
        if (engine.isDrumUsed (drumSlotVoice (i)))
            voices.push_back (drumSlotVoice (i));

    if (std::find (voices.begin(), voices.end(), selected) == voices.end() && ! voices.empty())
        selected = voices.front();
    viewPage = juce::jlimit (0, juce::jmax (0, numPages() - 1), viewPage);
    setSize (getWidth(), preferredHeight());
    repaint();
}

void DrumBoard::setSelected (VoiceId v)
{
    if (selected != v)
    {
        selected = v;
        repaint();
    }
}

int DrumBoard::numPages() const
{
    int longest = 1;
    for (auto v : voices)
        longest = juce::jmax (longest, lengthOf (v));
    return (longest + numSteps - 1) / numSteps;
}

void DrumBoard::setViewPage (int page)
{
    page = juce::jlimit (0, juce::jmax (0, numPages() - 1), page);
    if (page != viewPage)
    {
        viewPage = page;
        repaint();
    }
}

DrumBoard::Metrics DrumBoard::metrics() const
{
    Metrics m;
    const int n = (int) voices.size();
    m.rowH = n <= 8 ? 34 : 30;
    m.muteW = m.rowH;
    m.cellsX = m.muteW + m.gap + m.nameW + m.gap + m.chipW + 8;
    m.cellW = juce::jmax (1, (getWidth() - m.cellsX) / numSteps);
    m.rowsTop = 0;
    m.addRowY = m.rowsTop + n * (m.rowH + m.rowGap);
    m.stripY = m.addRowY + (n < numDrumSlots ? m.rowH + m.rowGap : 0) + 14;
    return m;
}

int DrumBoard::preferredHeight() const
{
    const auto m = metrics();
    return m.stripY + 20 + 3 * (m.laneH + 2) + 4;
}

juce::Rectangle<int> DrumBoard::addRowBounds() const
{
    const auto m = metrics();
    return { 0, m.addRowY, m.cellsX + m.cellW * numSteps, m.rowH };
}

DrumBoard::Hit DrumBoard::hitTest (juce::Point<int> p) const
{
    const auto m = metrics();
    Hit h;
    const int n = (int) voices.size();
    if (p.y >= m.rowsTop && p.y < m.rowsTop + n * (m.rowH + m.rowGap))
    {
        const int row = (p.y - m.rowsTop) / (m.rowH + m.rowGap);
        if ((p.y - m.rowsTop) % (m.rowH + m.rowGap) >= m.rowH)
            return h;
        h.row = row;
        const int nameX = m.muteW + m.gap, chipX = nameX + m.nameW + m.gap;
        if (p.x < m.muteW) h.target = Target::mute;
        else if (p.x >= nameX && p.x < nameX + m.nameW) h.target = Target::name;
        else if (p.x >= chipX && p.x < chipX + m.chipW) h.target = Target::chip;
        else if (p.x >= m.cellsX && p.x < m.cellsX + m.cellW * numSteps)
        {
            h.target = Target::cell;
            h.cell = (p.x - m.cellsX) / m.cellW;
        }
        return h;
    }
    if (n < numDrumSlots && addRowBounds().contains (p))
    {
        h.target = Target::add;
        return h;
    }
    for (int k = 0; k < 3; ++k)
    {
        const int y = m.stripY + 20 + k * (m.laneH + 2);
        if (p.y >= y && p.y < y + m.laneH && p.x >= m.cellsX && p.x < m.cellsX + m.cellW * numSteps)
        {
            h.target = Target::lane;
            h.lane = (Lane) k;
            h.cell = (p.x - m.cellsX) / m.cellW;
            h.row = (int) (std::find (voices.begin(), voices.end(), selected) - voices.begin());
            return h;
        }
    }
    return h;
}

// ------------------------------------------------------------------ painting

void DrumBoard::paint (juce::Graphics& g)
{
    g.fillAll (juce::Colours::white);
    const auto m = metrics();
    const int n = (int) voices.size();
    const int nameX = m.muteW + m.gap, chipX = nameX + m.nameW + m.gap;

    for (int r = 0; r < n; ++r)
    {
        const auto v = voices[(size_t) r];
        const int y = m.rowsTop + r * (m.rowH + m.rowGap);
        const bool muted = engine.mix[(size_t) v].mute.load();
        const bool isSel = (v == selected);

        // mute cell
        {
            juce::Rectangle<int> b (0, y, m.muteW, m.rowH);
            g.setColour (muted ? juce::Colours::black : juce::Colours::white);
            g.fillRect (b);
            g.setColour (juce::Colours::black);
            g.drawRect (b, 1);
            g.setColour (muted ? juce::Colours::white : juce::Colours::lightgrey);
            g.setFont (juce::Font (14.0f, juce::Font::bold));
            g.drawText ("M", b, juce::Justification::centred);
        }
        // name (selects, silent)
        {
            juce::Rectangle<int> b (nameX, y, m.nameW, m.rowH);
            g.setColour (isSel ? juce::Colours::black : juce::Colours::white);
            g.fillRect (b);
            g.setColour (juce::Colours::black);
            g.drawRect (b, 1);
            g.setColour (isSel ? juce::Colours::white : juce::Colours::black);
            g.setFont (juce::Font (14.0f));
            g.drawText (engine.drumSlot (v).name, b.reduced (6, 0), juce::Justification::centredLeft, true);
            const int group = engine.drumSlot (v).chokeGroup.load();
            if (group > 0)
            {
                g.setFont (juce::Font (10.0f, juce::Font::bold));
                g.drawText (group == 1 ? "A" : "B", b.reduced (4, 2), juce::Justification::topRight);
            }
        }
        // key chip (audition)
        {
            juce::Rectangle<int> b (chipX, y, m.chipW, m.rowH);
            g.setColour (juce::Colours::white);
            g.fillRect (b);
            g.setColour (juce::Colours::black);
            g.drawRect (b, 1);
            g.setColour (juce::Colours::darkgrey);
            g.setFont (juce::Font (13.0f, juce::Font::bold));
            g.drawText (keyLabel ? keyLabel (drumSlotIndex (v)) : juce::String(), b, juce::Justification::centred);
        }

        // the 16 cells of the shared view window
        const auto& pattern = patternOf (v);
        const int length = lengthOf (v);
        const int playing = engine.isPlaying() ? engine.getCurrentStepOf (v) : -1;
        for (int c = 0; c < numSteps; ++c)
        {
            const int index = stepIndexOf (c);
            const bool real = index < length;
            const int src = index % length;
            juce::Rectangle<int> b (m.cellsX + c * m.cellW, y, m.cellW, m.rowH);
            const bool head = real && index == playing;
            g.setColour (head ? juce::Colours::lightgrey : juce::Colours::white);
            g.fillRect (b);

            if (pattern.isOn (src))
            {
                const auto level = pattern.getLevel (src);
                juce::Colour fill = level == StepLevel::Ghost ? juce::Colours::lightgrey : juce::Colours::black;
                if (head && level != StepLevel::Ghost)
                    fill = juce::Colours::darkgrey;
                if (muted)
                    fill = juce::Colours::lightgrey;
                if (! real)
                    fill = juce::Colours::grey.withAlpha (0.35f);   // a repeat of the shorter loop
                g.setColour (fill);
                g.fillRect (b);
                if (real && level == StepLevel::Accent && ! muted)
                {
                    g.setColour (juce::Colours::white);
                    const float nn = (float) juce::jmin (b.getWidth(), b.getHeight()) * 0.4f;
                    juce::Path p;
                    p.startNewSubPath ((float) b.getRight(), (float) b.getY());
                    p.lineTo ((float) b.getRight(), (float) b.getY() + nn);
                    p.lineTo ((float) b.getRight() - nn, (float) b.getY());
                    p.closeSubPath();
                    g.fillPath (p);
                }
                if (real)
                {
                    const int roll = pattern.getRoll (src);
                    const float decay = pattern.getDecayScale (src);
                    if (roll > 1 || decay != 1.0f)
                    {
                        juce::String text = roll > 1 ? "x" + juce::String (roll) : juce::String();
                        if (decay != 1.0f)
                            text += (text.isEmpty() ? "d" : " d") + juce::String (decay, 2);
                        g.setFont (juce::Font (10.0f));
                        g.setColour (juce::Colours::red);
                        g.drawText (text, b.removeFromTop (12), juce::Justification::centred);
                    }
                }
            }
            b = { m.cellsX + c * m.cellW, y, m.cellW, m.rowH };
            if (real)
            {
                g.setColour (juce::Colours::black);
                g.drawRect (b, 1);
            }
            else
            {
                g.setColour (juce::Colours::grey);
                const float dashes[] = { 2.0f, 2.0f };
                auto f = b.toFloat();
                g.drawDashedLine ({ f.getX(), f.getY() + 0.5f, f.getRight(), f.getY() + 0.5f }, dashes, 2, 1.0f);
                g.drawDashedLine ({ f.getX(), f.getBottom() - 0.5f, f.getRight(), f.getBottom() - 0.5f }, dashes, 2, 1.0f);
                g.drawDashedLine ({ f.getX() + 0.5f, f.getY(), f.getX() + 0.5f, f.getBottom() }, dashes, 2, 1.0f);
                g.drawDashedLine ({ f.getRight() - 0.5f, f.getY(), f.getRight() - 0.5f, f.getBottom() }, dashes, 2, 1.0f);
            }
        }
    }

    // "+ voice" row
    if (n < numDrumSlots)
    {
        auto b = addRowBounds().withWidth (m.muteW + m.gap + m.nameW);
        g.setColour (juce::Colours::white);
        g.fillRect (b);
        g.setColour (juce::Colours::black);
        g.drawRect (b, 1);
        g.setFont (juce::Font (14.0f));
        g.drawText ("+ voice", b, juce::Justification::centred);
    }

    // ---- the fixed articulation strip ----
    if (voices.empty())
        return;
    const auto sel = selected;
    const auto& pattern = patternOf (sel);
    const int length = lengthOf (sel);
    g.setColour (juce::Colours::black);
    g.setFont (juce::Font (12.0f, juce::Font::bold));
    g.drawText (engine.drumSlot (sel).name, 0, m.stripY, m.cellsX, 18, juce::Justification::centredLeft);
    for (int k = 0; k < 3; ++k)
    {
        const auto lane = (Lane) k;
        const int y = m.stripY + 20 + k * (m.laneH + 2);
        const bool applies = lane != Lane::pitch || pitchApplies (sel);
        g.setColour (applies ? juce::Colours::black : juce::Colours::grey);
        g.setFont (juce::Font (12.0f));
        g.drawText (laneNames[k], nameX, y, m.nameW, m.laneH, juce::Justification::centredLeft);
        for (int c = 0; c < numSteps; ++c)
        {
            const int index = stepIndexOf (c);
            juce::Rectangle<int> b (m.cellsX + c * m.cellW, y, m.cellW, m.laneH);
            const bool real = index < length;
            const bool lit = real && pattern.isOn (index);
            g.setColour (juce::Colours::white);
            g.fillRect (b);
            if (lit && applies)
            {
                const double value = laneValueOf (sel, lane, index);
                const float mid = (float) b.getCentreY();
                g.setColour (juce::Colours::darkgrey);
                juce::String text;
                if (lane == Lane::roll)
                {
                    const int idx = rollIndexOf ((int) value);
                    const float h = (float) b.getHeight() * (float) (idx + 1) / (float) StepPattern::rollValues.size();
                    g.fillRect ((float) b.getX() + 2.0f, (float) b.getBottom() - h, (float) b.getWidth() - 4.0f, h);
                    if (value > 1) text = "x" + juce::String ((int) value);
                }
                else
                {
                    const double span = lane == Lane::decay ? 2.0 : 36.0;
                    const double norm = lane == Lane::decay ? std::log2 (value) : value;
                    const float h = (float) (norm / span) * (float) b.getHeight() * 0.5f;
                    g.fillRect ((float) b.getX() + 2.0f, h >= 0 ? mid - h : mid, (float) b.getWidth() - 4.0f, std::abs (h) + 1.0f);
                    g.setColour (juce::Colours::lightgrey);
                    g.drawHorizontalLine ((int) mid, (float) b.getX(), (float) b.getRight());
                    if (lane == Lane::decay && value != 1.0) text = juce::String (value, 2);
                    if (lane == Lane::pitch && value != 0.0) text = (value > 0 ? "+" : "") + juce::String ((int) value);
                }
                if (text.isNotEmpty())
                {
                    g.setColour (juce::Colours::red);
                    g.setFont (juce::Font (10.0f));
                    g.drawText (text, b.removeFromTop (12), juce::Justification::centred);
                }
            }
            b = { m.cellsX + c * m.cellW, y, m.cellW, m.laneH };
            if (applies && real)
            {
                g.setColour (lit ? juce::Colours::black : juce::Colours::lightgrey);
                g.drawRect (b, 1);
            }
            else
            {
                g.setColour (juce::Colours::lightgrey);
                const float dashes[] = { 2.0f, 2.0f };
                auto f = b.toFloat();
                g.drawDashedLine ({ f.getX(), f.getY() + 0.5f, f.getRight(), f.getY() + 0.5f }, dashes, 2, 1.0f);
                g.drawDashedLine ({ f.getX(), f.getBottom() - 0.5f, f.getRight(), f.getBottom() - 0.5f }, dashes, 2, 1.0f);
            }
        }
    }
}

// --------------------------------------------------------------------- mouse

void DrumBoard::mouseDown (const juce::MouseEvent& e)
{
    g = {};
    if (renameEditor != nullptr)
        commitRename();
    const auto hit = hitTest (e.getPosition());
    if (hit.target == Target::none)
        return;

    if (hit.target == Target::add)
    {
        // by type, then by sound (item id = position in the catalogue + 1); a type with no sound yet is left out
        juce::PopupMenu menu;
        for (int t = 0; t < (int) SoundType::Count; ++t)
        {
            juce::PopupMenu sub;
            for (int i = 0; i < soundCount(); ++i)
                if (const auto* s = soundAt (i); s != nullptr && (int) s->type == t)
                    sub.addItem (i + 1, juce::String (s->name) + "   (" + s->origin + ")");
            if (sub.getNumItems() > 0)
                menu.addSubMenu (soundTypeName ((SoundType) t), sub);
        }
        menu.showMenuAsync (juce::PopupMenu::Options().withTargetComponent (this).withTargetScreenArea (localAreaToGlobal (addRowBounds())),
                            [this] (int result)
                            {
                                if (result > 0 && onAddVoice)
                                    if (const auto* s = soundAt (result - 1))
                                        onAddVoice (*s);
                            });
        return;
    }
    if (hit.target == Target::lane)
    {
        laneDown (hit, e);
        return;
    }
    if (hit.row < 0 || hit.row >= (int) voices.size())
        return;
    const auto v = voices[(size_t) hit.row];
    switch (hit.target)
    {
        case Target::mute: if (onToggleMute) onToggleMute (v); break;
        case Target::name: if (onSelect) onSelect (v); break;
        case Target::chip: if (onAudition) onAudition (v); break;
        case Target::cell:
            if (onSelect && v != selected)
                onSelect (v);
            cellDown (hit, e);
            break;
        default: break;
    }
}

void DrumBoard::mouseDoubleClick (const juce::MouseEvent& e)
{
    const auto hit = hitTest (e.getPosition());
    if (hit.target == Target::name && hit.row >= 0 && hit.row < (int) voices.size())
        showRenameEditor (hit.row);
    else if (hit.target == Target::lane)
    {
        const auto v = selected;
        const int index = stepIndexOf (hit.cell);
        if (index < lengthOf (v) && patternOf (v).isOn (index) && (hit.lane != Lane::pitch || pitchApplies (v)))
        {
            if (onGestureBegin) onGestureBegin();
            applyLaneValue (v, hit.lane, index, hit.lane == Lane::pitch ? 0.0 : 1.0);
            if (onGestureEnd) onGestureEnd();
        }
    }
}

void DrumBoard::cellDown (const Hit& hit, const juce::MouseEvent& e)
{
    const auto v = voices[(size_t) hit.row];
    const int index = stepIndexOf (hit.cell);
    if (index >= lengthOf (v))
        return;                                    // a repeat of the shorter loop is not editable
    const auto& pattern = patternOf (v);
    g = {};
    g.active = true;
    g.target = Target::cell;
    g.row = hit.row;
    g.startCell = g.lastCell = hit.cell;
    g.startedLit = pattern.isOn (index);
    g.startLevelIndex = (int) pattern.getLevel (index);
    g.startRoll = pattern.getRoll (index);
    g.startDecay = pattern.getDecayScale (index);
    g.hmode = e.mods.isShiftDown() ? Gesture::HMode::roll : e.mods.isAltDown() ? Gesture::HMode::decay : Gesture::HMode::sweep;
    g.startPos = e.getScreenPosition();
    if (onGestureBegin)
        onGestureBegin();
}

void DrumBoard::sweepTo (int cell)
{
    const auto v = voices[(size_t) g.row];
    const int step = g.lastCell <= cell ? 1 : -1;
    for (int c = g.lastCell + step; c != cell + step; c += step)
    {
        const int index = stepIndexOf (c);
        if (index >= lengthOf (v))
            continue;
        const bool lit = patternOf (v).isOn (index);
        if (g.paintOn && ! lit && onStepOn)
            onStepOn (v, index, true);
        else if (! g.paintOn && lit && onStepOn)
            onStepOn (v, index, false);
    }
    g.lastCell = cell;
}

void DrumBoard::mouseDrag (const juce::MouseEvent& e)
{
    if (! g.active)
        return;
    if (g.target == Target::lane)
        laneDrag (e);
    else if (g.target == Target::cell)
        cellDrag (e);
}

void DrumBoard::cellDrag (const juce::MouseEvent& e)
{
    const auto v = voices[(size_t) g.row];
    const int dx = e.getScreenX() - g.startPos.x;
    const int dy = g.startPos.y - e.getScreenY();     // up = positive
    if (g.axis == Gesture::Axis::undecided)
    {
        if (std::abs (dx) <= dragThresholdPx && std::abs (dy) <= dragThresholdPx)
            return;
        g.axis = std::abs (dy) > std::abs (dx) ? Gesture::Axis::vertical : Gesture::Axis::horizontal;
        g.moved = true;
        if (g.axis == Gesture::Axis::horizontal && g.hmode == Gesture::HMode::sweep)
        {
            g.paintOn = ! g.startedLit;
            const int index = stepIndexOf (g.startCell);
            if (onStepOn)
                onStepOn (v, index, g.paintOn);       // the start cell itself, then every cell entered
        }
    }
    const auto m = metrics();
    const int index = stepIndexOf (g.startCell);
    if (g.axis == Gesture::Axis::vertical)
    {
        if (! g.startedLit || g.hmode != Gesture::HMode::sweep)
            return;                                    // vertical on an empty step does nothing
        const int newIndex = juce::jlimit (0, 2, g.startLevelIndex + dy / pixelsPerLevel);
        if (newIndex != (int) patternOf (v).getLevel (index) && onLevel)
            onLevel (v, index, (StepLevel) newIndex);
        return;
    }
    if (g.hmode == Gesture::HMode::sweep)
    {
        const int cell = juce::jlimit (0, numSteps - 1, (e.getPosition().x - m.cellsX) / m.cellW);
        if (cell != g.lastCell)
            sweepTo (cell);
    }
    else if (! g.startedLit)
        return;
    else if (g.hmode == Gesture::HMode::roll)
    {
        const int idx = juce::jlimit (0, (int) StepPattern::rollValues.size() - 1, rollIndexOf (g.startRoll) + dx / pixelsPerRollNotch);
        const int roll = StepPattern::rollValues[(size_t) idx];
        if (roll != patternOf (v).getRoll (index) && onRoll)
            onRoll (v, index, roll);
    }
    else
    {
        const float octaves = std::round ((float) dx / pixelsPerDecayDoubling * 8.0f) / 8.0f;
        const float scale = juce::jlimit (StepPattern::minDecayScale, StepPattern::maxDecayScale, g.startDecay * std::pow (2.0f, octaves));
        if (scale != patternOf (v).getDecayScale (index) && onDecay)
            onDecay (v, index, scale);
    }
}

void DrumBoard::mouseUp (const juce::MouseEvent&)
{
    if (! g.active)
        return;
    const bool wasCell = g.target == Target::cell;
    if (wasCell && ! g.moved)
    {
        const auto v = voices[(size_t) g.row];
        const int index = stepIndexOf (g.startCell);
        if (onStepOn)
            onStepOn (v, index, ! patternOf (v).isOn (index));
    }
    g = {};
    if (onGestureEnd)
        onGestureEnd();
    repaint();
}

// ------------------------------------------------------------- strip lanes

double DrumBoard::laneValueOf (VoiceId v, Lane lane, int step) const
{
    const auto& p = patternOf (v);
    switch (lane)
    {
        case Lane::roll:  return (double) p.getRoll (step);
        case Lane::decay: return (double) p.getDecayScale (step);
        case Lane::pitch: return (double) p.getSemitoneOffset (step);
    }
    return 0.0;
}

void DrumBoard::applyLaneValue (VoiceId v, Lane lane, int step, double value)
{
    switch (lane)
    {
        case Lane::roll:  if (onRoll)  onRoll (v, step, (int) value); break;
        case Lane::decay: if (onDecay) onDecay (v, step, (float) value); break;
        case Lane::pitch: if (onPitch) onPitch (v, step, (int) value); break;
    }
}

void DrumBoard::laneDown (const Hit& hit, const juce::MouseEvent& e)
{
    if (voices.empty())
        return;
    const auto v = selected;
    const int index = stepIndexOf (hit.cell);
    if (index >= lengthOf (v) || ! patternOf (v).isOn (index) || (hit.lane == Lane::pitch && ! pitchApplies (v)))
        return;
    g = {};
    g.active = true;
    g.target = Target::lane;
    g.row = hit.row;
    g.lane = hit.lane;
    g.startCell = g.lastCell = hit.cell;
    g.startValue = g.firstValue = laneValueOf (v, hit.lane, index);
    g.startPos = e.getScreenPosition();
    if (onGestureBegin)
        onGestureBegin();
}

void DrumBoard::laneDrag (const juce::MouseEvent& e)
{
    const auto v = selected;
    const int dx = e.getScreenX() - g.startPos.x;
    const int dy = g.startPos.y - e.getScreenY();
    if (g.axis == Gesture::Axis::undecided)
    {
        if (std::abs (dx) <= dragThresholdPx && std::abs (dy) <= dragThresholdPx)
            return;
        g.axis = std::abs (dy) > std::abs (dx) ? Gesture::Axis::vertical : Gesture::Axis::horizontal;
        g.moved = true;
    }
    const auto m = metrics();
    const int startIndex = stepIndexOf (g.startCell);
    if (g.axis == Gesture::Axis::vertical)
    {
        double value = g.startValue;
        if (g.lane == Lane::roll)
        {
            const int idx = juce::jlimit (0, (int) StepPattern::rollValues.size() - 1, rollIndexOf ((int) g.startValue) + dy / 10);
            value = StepPattern::rollValues[(size_t) idx];
        }
        else if (g.lane == Lane::decay)
        {
            const double eighths = std::round ((double) dy / 7.5);
            value = juce::jlimit ((double) StepPattern::minDecayScale, (double) StepPattern::maxDecayScale, g.startValue * std::pow (2.0, eighths / 8.0));
        }
        else
            value = juce::jlimit (-36.0, 36.0, g.startValue + std::round ((double) dy / 5.0));
        g.firstValue = value;
        if (value != laneValueOf (v, g.lane, startIndex))
            applyLaneValue (v, g.lane, startIndex, value);
        return;
    }
    // horizontal: the first cell's value is copied across the lit steps crossed
    const int cell = juce::jlimit (0, numSteps - 1, (e.getPosition().x - m.cellsX) / m.cellW);
    const int dir = g.lastCell <= cell ? 1 : -1;
    for (int c = g.lastCell; c != cell + dir; c += dir)
    {
        const int index = stepIndexOf (c);
        if (index < lengthOf (v) && patternOf (v).isOn (index) && laneValueOf (v, g.lane, index) != g.firstValue)
            applyLaneValue (v, g.lane, index, g.firstValue);
    }
    g.lastCell = cell;
}

// ------------------------------------------------------------------ renaming

void DrumBoard::showRenameEditor (int row)
{
    const auto m = metrics();
    renameRow = row;
    renameEditor = std::make_unique<juce::TextEditor>();
    renameEditor->setBounds (m.muteW + m.gap, m.rowsTop + row * (m.rowH + m.rowGap), m.nameW, m.rowH);
    renameEditor->setFont (juce::Font (14.0f));
    renameEditor->setInputRestrictions (DrumVoice::maxNameLength);
    renameEditor->setText (engine.drumSlot (voices[(size_t) row]).name, false);
    renameEditor->selectAll();
    renameEditor->onReturnKey = [this] { commitRename(); };
    renameEditor->onEscapeKey = [this] { renameEditor.reset(); renameRow = -1; repaint(); };
    renameEditor->onFocusLost = [this] { commitRename(); };
    addAndMakeVisible (*renameEditor);
    renameEditor->grabKeyboardFocus();
}

void DrumBoard::commitRename()
{
    if (renameEditor == nullptr)
        return;
    const auto text = renameEditor->getText();
    const int row = renameRow;
    // reset first: onFocusLost fires again when the editor is destroyed
    auto editor = std::move (renameEditor);
    renameRow = -1;
    editor->onFocusLost = nullptr;
    if (row >= 0 && row < (int) voices.size() && onRename)
        onRename (voices[(size_t) row], text);
    editor.reset();
    repaint();
}
}
