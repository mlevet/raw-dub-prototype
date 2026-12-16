# S1 handoff — Parameter metadata tables (ParamInfo)

Prepared after S0 (`main` at S0d, tag `pre-voice-baseline` at S0c). Nothing of S1 is implemented.
Plan section: `IMPLEMENTATION_PLAN.md` §3 S1 and §6 (S1 block). Decision: D5.

## Start

1. `git checkout main && git pull`, then `git checkout -b voice/s01-param-info`.
2. `Tools/check.sh` on the untouched branch. Expected: RESULT PASS (22 known failures, 9/9 goldens,
   block-size errors equal to `Tools/baseline/blocks-mac-arm64.txt`).
3. Read `Source/ParamID.h`, `Source/AudioEngine.cpp` lines ~40-215 (resolve functions), 503-560
   (sends, delay), 485-490 and 698-702 (SawMix).

## Scope

Add `Source/ParamInfo.h`: one `constexpr` table per enum (Delay, Bass, Kick, Skank, Snare, HiHat, Perc,
Lead), one row per id: `name`, `min`, `max`, `curveCapable`, `rate` (always `trigger`), `scope` (always
`engine`). The resolve functions read min and max from the table instead of literals. Nothing else.

Out of scope (plan): renaming or renumbering enums, changing UI ranges, any DSP, any default values
(the plan's row has no `default`; D5 lists one, but S1 does not add it: say so in the commit if asked).

## What the code actually contains (checked, not assumed)

Ranges live in **four** kinds of place, not only the `resolve*VoicingOverrides` functions:

| Where | Ids | Note |
|---|---|---|
| `resolve{Bass,Kick,Skank,Snare,HiHat,Lead,Perc}VoicingOverrides` | most ids | the plan's target |
| `AudioEngine::advanceStep` (~489) and manual trigger (~701) | `SkankParamID::SawMix` | 0..1, **inline at two call sites**, not in the resolve function |
| `AudioEngine::resolveDelaySends` (`resolveSend` lambda) | `DelaySend` of all 7 instruments | one shared 0..1 literal, not per instrument |
| `AudioEngine::resolveDelayParams` (`resolve1`) | `DelayParamID::{Feedback,Tone,Drive,Wet}` | Feedback 0..`DubDelay::maxFeedback` (0.95, a constant: the table must reference it, not copy it), Tone 200..8000, Drive 0..1, Wet 0..1 |

Every enum id must get a row, including those four groups; otherwise "every id has one row" fails.
Make all call sites read the table (SawMix twice, the send lambda, the delay lambda), not only the
seven resolve functions.

`DubDelay::maxFeedback` is `static constexpr float` in `DubDelay.h`; `ParamInfo.h` can include it only
if that does not pull JUCE into the header. If it does, keep 0.95f in the table and add the
comparison to the test.

## Traps

- **Bit-identical goldens.** Same float literals, same expressions: `lo`/`hi` are passed to
  `resolveParam` as floats; a table of `float` is exact, a table of `double` or an expression like
  `0.95` (double) is not. Do not reorder arithmetic.
- **`resolve()` signatures** take `lo, hi`; the simplest change is `resolve (pattern, id, f, info(id), ov)`
  or keeping `lo, hi` and passing `kBass[(int) id].min/.max`. Either is fine; keep one-line call sites.
- **Table indexing:** index by `(int) id`, protected by `static_assert (table.size() == (int) XParamID::Count)`
  and a test that row `i` has a name matching the enum's intent. No runtime lookup by name on the audio thread.
- **Duplicate UI ranges:** `MainComponent.cpp` (lines ~360, 674, 971, 1151, 1306, 1466, 3427) has
  slider ranges with "must match resolve*" comments. They stay as they are (out of scope). The test
  does not cover them. Mention in the hand-back that a later stage can read them from the table.
- Kick and Lead enums are not all in `ParamID.h` order of use; the table order is the enum order.
- `Tools/RawDubTests.cpp` is the place for the test; its sources link `AudioEngine.cpp`, so the
  test can include `ParamInfo.h` directly.

## Test (acceptance)

In `RawDubTests`: for each of the 8 enums, (a) table size == `Count`; (b) every row's `min`/`max`
equals the literal it replaced, compared to **a copy of the old literals kept in the test** (list
them from the current code before editing; ~100 rows: the seven resolve functions, SawMix, sends,
delay); (c) names unique within an enum; (d) `rate == trigger`, `scope == engine` for all rows.
Optionally assert the curve flag is true for every row (all current ids are curve-capable).

## Finish

1. `Tools/check.sh` PASS, and goldens are 9/9 identical with **no** re-record. The block-size errors
   must equal the baseline exactly (no `Source/` change that reaches DSP).
2. Manual smoke test (plan §2). Needs the app; Claude cannot do this part.
3. `RECENT_CHANGES.txt` entry.
4. One commit: `S1: parameter metadata tables (ParamInfo), no behaviour change`, check.sh summary in the body.
5. Hand back. Open points to raise: the duplicated UI ranges; `default` field deferred to the stage that needs it.

## Decisions (user, after S0)

- `default` column: DECIDED no (S1 stays a pure range move).
- Delay `Feedback` max: DECIDED to reference `DubDelay::maxFeedback`.
