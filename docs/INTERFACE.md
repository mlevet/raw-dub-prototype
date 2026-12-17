# Editing a phrase

## Current baseline

At b9d0793, [StepButton](../Source/StepButton.h) uses click for a trigger, horizontal drag for level and vertical drag for pitch where enabled. Bass can scroll vertically during a drag. [StepPattern](../Source/StepPattern.h) displays 16 steps per page. The transport uses four steps per beat. Read [the original design](../MELODIC_EDITOR_DESIGN.txt) for the reasoning behind the silhouette.

## Preferred prototype to try in JUCE

The musician found the bar view most intuitive. Pitch scrolling made it difficult to reach both ends of a phrase. Keep the pitch reference fixed throughout a gesture. A repeated note should land on the same visible line.

| Action | Expected result |
| --- | --- |
| Click a silent step | Add and audition a note. |
| Click an active step without dragging | Remove the attack. A drag must leave the attack intact. |
| Drag vertically | Change the active property. Update the readout without moving the viewport. |
| Sweep across steps in Tune | Write the contour in either direction. Interpolate skipped columns during fast motion. |
| Sweep in Vel or Length | Edit existing notes, preserving rests. |
| Undo a sweep | Restore the whole previous phrase in one action. |
| Change view | Keep transport, selection and stored events intact. |

**Tune.** Draw a horizontal guide at each distinct pitch already in use and a solid line for the current pitch. During a drag, retain the previous reference heights until release. Test spans of one to four octaves. Disable a span that would hide notes. Changing the span never transposes the phrase. Keep the native pitch range independent of the visible span.

**Vel.** Preserve Ghost, Normal and Accent and their effects on timbre. The prototype maps these to three heights.

**Length.** Specify musical gate duration separately from the release envelope. Decide how ties, retriggers and notes across the loop boundary behave before changing the project format.

## Keep the surface quiet

Use black and white, position, weight and spacing. Reserve permanent space for frequently used musical actions. Keep a plain parameter row plain until a curve or override is active. See [curve design](../CURVE_AND_OVERRIDE_SYSTEM.txt) for the original Bass interaction.

The proposed sweep writes individual events. Parameter curves remain editable objects sampled according to the parameter's timing. Do not silently attach a second pitch controller to a phrase.

## Still open

Test whether horizontal drawing erases intentional gaps too readily. Compare one deliberate modifier with direct drawing. Check accidental mode changes on a trackpad. Keep keyboard access available without intercepting text entry. Try the same gestures on a chord root and a tuned percussion hit before generalising. No new permanent toolbar has been approved.
