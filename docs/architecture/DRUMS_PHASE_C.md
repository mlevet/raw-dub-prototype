# DRUMS page (Phase C) - handoff

Branch `drums/c0-investigations` (not pushed, not merged). Stacked on Bass V2.

## What exists
- **Isolated fixes (own commits, before C1):** Song last step no longer plays the next section; pattern length clamped to 1..64 everywhere; automatic cycle counts only drum slots holding a note (mute never matters, explicit length wins); per-step Perc pitch (Snare / Hi-Hat unchanged).
- **Baselines:** the Song fix changes every demo render (first differing sample = last step of the first section: Rockers96 63, Roots76 63, Steppers149 127). Mac golden + block baselines re-recorded in their own commit. Linux golden is stale (no Linux machine).
- **Format 4:** drum slots are voices only when listed (`used`, `name`, `chokeGroup`; empty voices included). Voices are keyed by id. Older versions are refused with a message; nothing is migrated. Demos regenerated; they render bit-identically.
- **Board (`DrumBoard`, `MainComponentDrums.cpp`):** one Drums tab; a row per voice (<=16): mute cell, name (select only, silent; double-click renames, <=10 chars), key chip (audition), 16 cells with a shared view window and per-row playhead; dotted cells repeat a shorter loop. Fixed Roll / Decay / Pitch strip for the selected voice (Pitch dotted for Snare / Hi-Hat). Rows never move on selection.
- **Gestures on drum rows:** click toggles; horizontal drag paints (from empty) or erases lit steps (from lit); vertical drag on a lit step = level (12 pt per notch); Shift + horizontal = Roll, Alt + horizontal = Decay (unchanged from before). Strip lanes: vertical drag sets the value, horizontal drag copies the first cell's value over crossed lit steps, double-click resets. Melodic pages are unchanged.
- **Focused editor:** the four per-engine panels re-pointed at the focused voice (`bindDrumRows`). Order: name / engine / choke / remove, length (1..64) and 16-pattern bank, Volume, Delay Send, presets, engine rows. Engine change resets the new engine's knobs (existing D5 rule).
- **Add / remove:** a new voice takes the lowest free slot; a voice can be removed only when empty in all 16 patterns (undoable). Rename is not undoable.
- **Choke groups A / B (default none):** a hit chokes the others of its group with the 128-sample fade; same-sample ties: lowest slot sounds, the other is not started; muted voices neither sound nor choke; no self-choke.
- **Keyboard (macOS):** physical key positions via an NSEvent monitor (`PhysicalKeys.mm`), chips show the layout's character. Slots 0-9 = top letter row, 10-15 = first six of the home row. Key = hit; Shift+key = mute toggle; Space = play/stop; ignored with a text box focused, a modal up, Cmd/Ctrl held, auto-repeat. Alt+key held = delay throw (send to 1.0, restored on release or when the app loses focus; not an undo step).
- **Rec:** with Rec on and the transport running, a key hit also writes the nearest step of the playing pattern (one undo step). Position is the transport phase as of the last audio block (up to ~10 ms off).

## Known limits
- Keyboard is macOS only; other platforms have no key pads.
- Legacy per-voice tab code (trigger/clear/mute buttons, old step buttons) is still constructed but hidden; remove in a cleanup commit.
- Removing a voice that holds notes is refused rather than undoable-destructive.
- Rec latency compensation is not applied; no loop overdub / replace mode.
- Bass accent gesture (horizontal drag >= ~30 px on a lit step) is hard to discover: ergonomic note for the melodic-editor review; no Bass UI change here.
- C6 kit presets are left for your musical evaluation. Bass V2 listening acceptance remains separate (BASS_V2_HANDOFF_*.md).

## Manual acceptance checklist
1. Launch: Drums tab shows Kick/Snare/Hi-Hat/Perc rows, chips show your layout's letters (AZERTY: A Z E R T Y...). An old project.json is refused with a clear message; open a regenerated demo instead.
2. Click name = selects, no sound. Click chip = sound. Click M = mutes (steps grey).
3. Click, sweep, erase-sweep, vertical level drag, Shift/Alt drags; strip lanes; double-click name to rename.
4. + voice (engine menu), Remove voice (disabled-by-refusal when it has notes), 16 voices fit and scroll.
5. Length -/+ and typing 1..64 with different lengths per row; dotted repeats.
6. Choke: put two voices in group A, hit one then the other.
7. Keys: hit, Shift-mute, Space, Alt-throw (release restores the send), Rec quantises to the nearest step, Cmd-Z undoes.
8. Save, reopen, demos play unchanged.
