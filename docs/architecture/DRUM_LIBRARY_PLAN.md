# Drum library: paper plan v2 (2026-12-29, not built, awaiting validation)

v2 integrates an outside review (ChatGPT, pasted by the user). Marked [review] where it changed v1.

Goal: someone who does not know the names of an HR-16 sound can find their way; other drum machines will be added; sounds from several machines mix in one pattern; RawDub stays a synthesis instrument (sounds can be edited far beyond the original).

## Principles
1. The unit is the **voice**. Each voice picks its own sound, whatever its origin.
2. A sound is described once: **type**, **origin**, **name**, **stable id**, engine + settings. The UI is generated from this catalogue. Adding a machine = adding entries.
3. Three levels stay distinct [review]: **Type** (Snare) > **Sound** (Snar5 . HR-16A) > **Engine** (Sweep). The engine is not chosen first; it is shown discreetly in the edit section.
4. Engine-specific knobs are NOT hidden [review]: Drop and Drop Time on Sweep, Hands on Clap, ring/rise on Hat, etc. stay directly visible. They are the musically interesting part.
5. A **kit** is a shortcut that fills several voices; each voice stays editable alone.
6. A sound edited by the user can be saved as a new sound (own id, origin "User") [review].

## Types [review: finer than v1, Synth Perc reserved]
Kick, Snare, Rim (rimshot, sidestick, gated sidestick), Clap, Tom, Closed Hat, Open Hat, Cymbal, Block (woodblocks, clave), Conga/Bongo, Bell, Shaker, Tambourine, Synth Perc (reserved, EMPTY until real sources exist: Synare, Syndrum, PC-2; not built from memory). (There is no "Perc" type: 2026-12-30 the five modal RawDub sounds were filed by what they are, origin RawDub: Block and Clave under Block, Rim under Rim, Bongo under Conga/Bongo, Cowbell under Bell. Type says what a sound is, origin says where it comes from; the Perc engine is only an engine.)

| Type | Sounds today | Engine |
|---|---|---|
| Kick | Bd9, Rap Kick, Bd1, Tight, Bd10; Classic, Babylon, Jungle, TNT (RawDub) | Sweep / classic |
| Snare | Snar5; Classic, Wood, Ring (RawDub) | Sweep / classic |
| Rim | Rim, Sidestick, Gated Sidestick, Hi Picolo Rim | Block |
| Clap | Clap, Gated Claps | Clap |
| Tom | Tom5, Tom1 | Sweep |
| Closed Hat | Chh1, Chh2, Halfhat, Closed Hihat, R&B Closed Hat; old RawDub hat | Hat / classic |
| Open Hat | Ohh1, Ohh2, Mid Hihat, Open Hihat, Rock Hihat | Hat |
| Cymbal | Ride1, Ride2, Crash, Ride Cymbal, Crash Cymbal | Cymbal |
| Block | Loblock, Hiblock, Jam Block, Synth Block, Clave | Block |
| Conga/Bongo | Hicon, Locon, Open Conga, Conga Slap, Ambient Bongo | Block |
| Bell | Hicow, Locow | Block |
| Shaker | Shaker, Mara1, Mara2, Cabasa A, Cabasa B, Fast Cabasa | Shaker |
| Tambourine | Tamb, Tambourine | Shaker |

Note: the old Perc presets (Block, Rim, Clave, Bongo, Cowbell) overlap names with HR-16 sounds; each keeps its name but shows its origin tag, and they are filed under Block, Rim, Conga/Bongo and Bell with origin RawDub.

## Naming [review: original names first]
Main name = the original name (Snar5, Loblock, Hicow, Tight, Babylon) with the origin tag ("HR-16A", "RawDub"). The type heading gives the context a newcomer needs (Snar5 under Snare). A one-line description is shown small under the name in the list (not only on hover): "low, pitch drop", "wooden, short". Original names carry documentary and aesthetic value.

## Kits [review: two families]
- Historical: HR-16A, HR-16B now; RZ-1, RX5, 808, 909 later (not built yet).
- RawDub kits (artistic direction, free mix of origins): e.g. Primitive, Digi, Steppers, Early Dancehall, Illbient, Industrial (names only suggestions, to be decided).
- A kit does NOT need one sound per type; a good dub kit can be six voices.

## Live and stability [review: do before building]
Must be in the model from the start:
1. **Stable id per sound**, independent of catalogue position and display name (today saved projects use positional engine and character numbers).
2. Changing a sound keeps pattern, volume, delay send, mute, choke.
3. Rule for automation/curves when the engine changes (to be defined: keep curves whose parameter still exists, drop or reset the others, tell the user).
4. Return to the previous sound immediately (one-step undo of the choice).
Built: the picked sound (and a voice added by sound) is sounded at once; arrow keys (Up/Left = previous, Down/Right = next) browse the sounds shown in the picker (type and origin filter), wrapping round.
Later: audition without replacing the playing sound (needs a preview path in the audio engine), change sound during playback, save a user's own edited sound.

## Not changed
Engines, fitted shapes and all ear-validated sounds stay identical. Saved projects stay readable (migration maps old positional indices to the new ids).

## Open decisions for the user
1. Type list above (Tom, Rim, Tambourine split; Synth Perc reserved but empty).
2. Kit contents for HR-16A / HR-16B; names of the RawDub kits.
3. Automation rule on engine change.
4. Old RawDub sounds (Classic, Wood, Ring snares, old hat, Perc presets): keep as origin "RawDub" or retire the redundant ones.

## Personal library (built)
A voice's engine (every knob, the selector, the mode set; not mix, sends, steps or curves) can be kept as a sound of origin "Mine" (button "Save sound..." beside the description; the type is the one shown). It lives in ~/Library/RawDubPrototype/user_sounds.json, apart from projects, knobs stored by name. It is a catalogue sound for everything else: picker, arrow keys, "+ voice", project label ("sound": "user.<name>"). A project naming a sound that is not in the library keeps its knobs and loses the label. "Delete" removes a library sound (the voices keep their values).
