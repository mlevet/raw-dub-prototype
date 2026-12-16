# Raw Dub — Implementation plan: Voice restructuring

Date: 2026-12-16
Status: **plan only. Nothing implemented.** For Claude Code sessions on the Mac.
Governing documents (read before any stage):
- `docs/architecture/GLOBAL_ARCHITECTURE_REVIEW.md` (decisions D1–D11)
- `docs/architecture/BASS_ARCHITECTURE_ASSESSMENT.md`
- `HANDOFF.md`

Scope: **Phase A only**, the Voice restructuring (D8 step 1). Phase B (bass V2) and Phase C
(DRUMS page) get their own plans once Phase A is merged (§5).

---

## 1. Principles

1. **Small stages.** Each stage builds, passes the safety net, keeps the app working, and lands
   as **its own commit** (one small PR or a fast-forward merge per stage, never one big PR).
2. **Sound is frozen.** Golden renders must stay **bit-identical** through Phase A, unless a
   stage explicitly declares an intended change. No Phase A stage plans one; see S0 for the
   only possible exception.
3. **One concern per stage.** If a stage needs an unplanned change elsewhere, stop and report
   instead of widening the scope.
4. **No compatibility code** (D7). Until S9 the current JSON format stays readable, only
   because the golden demos load through it. S9 replaces it.
5. **No speculative structure.** Build only what the stage's decision requires. Reserved hooks
   (D9 return ordering, D11 class 3) are a documented order or an enum value, not machinery.
6. **DSP rule.** Phase A adds no DSP. If a stage must touch DSP, `DSP_SOURCE_RULE.md` and the
   DSP Integration Sheet are binding.

---

## 2. Common session protocol (every stage)

**Start**
1. `git checkout main && git pull`, then create branch `voice/sNN-<name>`.
2. Read this plan's stage section, the decisions it cites, and the files listed under
   "Read first".
3. Run `Tools/check.sh` (from S0) on the untouched branch. It must pass before you change
   anything.

**Finish**
1. `Tools/check.sh` passes (build, tests, regressions, goldens, block sizes).
2. **Manual smoke test** (about 2 minutes, in the app):
   - open each demo;
   - play, stop, play;
   - toggle a step while playing;
   - turn a knob on every instrument;
   - mute and unmute one instrument;
   - change a pattern;
   - move a delay send;
   - Save As to a temporary file, reopen it;
   - after S7: undo and redo.
3. Add one entry to `RECENT_CHANGES.txt`: stage, what changed, what didn't.
4. One commit, message `Sxx: <summary>`. The body lists the acceptance results (paste the
   `check.sh` summary).
5. **Hand back:** what was done, test results, anything surprising, and any open question for
   the next stage.

**`Tools/check.sh`** (created in S0) runs, all in Release:
- `cmake --build build --target RawDubPrototype RawDubTests RawDubRegressions RawDubBaseline RawDubRender RawDubDemo`
- `RawDubTests`
- `RawDubRegressions` (contract group; must pass)
- `RawDubRegressions known-failures`: every failing check is identified (`group | label`) and compared
  with `Tools/baseline/known-failures.txt`. A new ID fails the run (so a new failure cannot replace a
  resolved one); resolved IDs are reported, and must then be deleted from the list in that stage's
  commit. The ceiling (22) stays as a second guard.
- `RawDubBaseline check <tracked demos> Tools/baseline/golden-mac-arm64.txt`
- `RawDubBaseline blocks <tracked demos> Tools/baseline/blocks-mac-arm64.txt`: max and RMS sample error
  of block sizes 64/256/1024 against 512; fails if an error grows by more than 1 %.

Goldens and block sizes run on a temporary copy of `git ls-files 'demos/*.json'`, never on `demos/`
itself, so untracked local demos cannot reach `RawDubBaseline`. The Linux golden is left unchanged.

---

## 3. Stages

Size: **S** = a few files, mechanical · **M** = one subsystem · **L** = touches the UI widely.

| Stage | Title | Decision | Size | Intended sound change |
|---|---|---|---|---|
| S0 | Safety net on `main`, baseline tag | — | S | only if the Perc fix changes the goldens (declared) |
| S1 | Parameter metadata tables | D5 | S | no |
| S2 | Voice ids and unified pattern banks | D1 | M | no |
| S3 | Unified sections and overrides | D1, D5 | M | no |
| S4 | Mix strip, stereo bus, FX return array | D9 | M | no (L = R) |
| S5 | Live-event queue, allocation check | D11 class 1, D6 | M | no |
| S6 | Parameter scopes: voice-scope sends | D5 | M | no |
| S7a | Edit path + undo: step data and pattern operations | D10 | L | no |
| S7b | Edit path + undo: parameters, mix, sends | D10 | L | no |
| S7c | Edit path + undo: curves, overrides, sections, song | D10 | L | no |
| S8 | Step-boundary publication (triple buffer, latest wins) | D11 class 2 | M | no |
| S9 | New persistence schema, demos regenerated | D7 | M | no |
| S10 | Explicit section length, voice cycles | D4 | S | no (if demo lengths match, else declared) |
| S11 | Control grid and `continuous` rate | D5 | M | no |
| S12 | Drum voice slots, preallocated engines, engine change | D2, D5, D6 | M | no |
| S13 | Step record: length/decay scale, rolls | D3 | M | no |
| S14 | 16 drum voices, capacity measurements | D1, D6 | S | no |

**Dependencies:** S0 → S1 → S2 → S3 → S4 → S5 → S6 → S7a → S7b → S7c → S8 → S9 → S10 → S11
→ S12 → S13 → S14.

Possible parallel tracks are rejected: the stages share `AudioEngine`, and a linear order keeps
every merge trivial.

---

### S0 — Safety net on `main`, baseline tag

**Goal:** the existing DSP safety net becomes the gate for every later stage.
**Read first:**
- branch `phase0/safety-net` (README section, `Tools/RawDubBaseline.cpp`,
  `Tools/RawDubRegressions.cpp`, `Tools/baseline/`);
- branch `phase1/stabilise-perc`.

**Before anything else: secure the local work in progress.** `HANDOFF.md` lists uncommitted
local files on the Mac:
- `CMakeLists.txt` (`RawDubBabylonKB` target);
- `Tools/RawDubBabylonKB.cpp`;
- `Tools/analysis/fdn_reverb.py`, `Tools/analysis/fdn_contract_test.py`;
- `BABYLON_KICK_BASS.txt`;
- `demos/BabylonKickBass*`.

Run `git status`. **Commit them on their own branch** (`research/babylon-kick-bass-reverb`)
before touching `main`, so the working tree is clean. Don't merge that branch, and don't
discard anything.

Watch out: `demos/BabylonKickBass*` must not stay in `demos/` on `main`. `RawDubBaseline`
renders every `demos/*.json`, so an extra demo there would break the golden check.

**Do:**
0. Merge `docs/handoff-2026-12-16` into `main` (it only adds `HANDOFF.md`).
1. Merge `phase0/safety-net` into `main` (rebase if needed). **Before any other change**, run
   the golden check on the merged code.
   - If it fails with **no** `Source/` change, the cause is the toolchain, not the code: the Mac
     golden was recorded with clang 21.0.0 on macOS 26.3.2, as its file header says.
   - Compare the fingerprint printed by `RawDubBaseline` with the file header. Re-record the
     golden in its own commit, `S0: re-record Mac goldens for <toolchain>`, with both
     fingerprints in the body. Don't treat it as a sound change.
2. Merge `phase1/stabilise-perc` as a **separate commit**. Run the golden check: if the Perc fix
   changes any demo render, re-record `golden-mac-arm64.txt` in that commit and state why
   (intended change). Leave the Linux golden file as is, marked stale in a comment, unless a
   Linux build is available.
3. Create `Tools/check.sh` (§2).
4. Add the three design documents under `docs/architecture/`.
5. Tag the result `pre-voice-baseline` (the last version with the old engines and old format).
6. Run `RawDubBaseline timing demos`. Record the numbers in the commit body: they are the CPU
   reference for S14.

**Out of scope:** any `Source/` change except the Perc fix.

**Acceptance:**
- [ ] `check.sh` passes on `main`.
- [ ] Contract regressions pass; the known-failure count is reported.
- [ ] Goldens match (re-recorded only in the Perc commit, if needed).
- [ ] Tag pushed.
- [ ] Timing reference recorded.

**Commits:**
- `S0a: merge Phase 0 safety net` (plus the handoff merge, and a toolchain re-record if
  needed)
- `S0b: Phase 1.1 Perc TPT fix`
- `S0c: check.sh, architecture docs`

This is the only stage with several commits. The research branch is separate and stays
unmerged.

**Additional acceptance:**
- [ ] `git status` is clean on `main`.
- [ ] The research files are safe on their branch.
- [ ] `demos/` contains only the three golden demos.

---

### S1 — Parameter metadata tables

**Goal:** parameter ranges and defaults live in one table per instrument, not inside the
resolve functions.
**Read first:** `Source/ParamID.h`, the `resolve*VoicingOverrides` functions in
`Source/AudioEngine.cpp`.

**Do:**
1. Add `Source/ParamInfo.h`: a `constexpr` table per enum with name, min, max, and the
   curve-capable flag. Add an empty `rate` field (always `trigger` for now) and a `scope` field
   (always `engine` for now).
2. Make the resolve functions read min and max from the table.

**Out of scope:** renaming or renumbering enums; changing UI ranges.

**Acceptance:**
- [ ] Goldens bit-identical.
- [ ] New test: every enum id has exactly one table row, and every row's range equals the
  literal it replaced (compare against a copy of the old literals kept in the test).
- [ ] App smoke test passes.

**Commit:** `S1: parameter metadata tables (ParamInfo), no behaviour change`

---

### S2 — Voice ids and unified pattern banks

**Goal:** replace the seven copies of bank, index, clipboard, make-unique, find-empty and
"references" with one container indexed by voice.
**Read first:** `Source/AudioEngine.h` (bank, index, clipboard and section-reference members),
`Source/SkankPatternSlot.h`, the users in `MainComponent.cpp`.

**Do:**
1. Add `enum class VoiceId { Kick, Bass, Skank, Snare, HiHat, Perc, Lead }`.
2. Add a `PatternBank<Slot>` template (Slot = `StepPattern`, or `SkankPatternSlot` for Skank).
3. Move the per-voice copies into it.
4. Keep the existing named accessors (`kickPattern()` …) as **one-line forwarders**, so the UI
   and `ProjectIO` don't change in this stage.

**Out of scope:** `GlobalPattern`, overrides, the UI.

**Acceptance:**
- [ ] Goldens bit-identical; tests pass.
- [ ] `AudioEngine.h` has no per-instrument bank, index or clipboard members left (only
  forwarders).
- [ ] Smoke test: copy, paste and make-unique work on every instrument.

**Commit:** `S2: VoiceId and PatternBank, per-instrument copies removed`

---

### S3 — Unified sections and overrides

**Goal:** `GlobalPattern` holds arrays indexed by voice, and the override resolution is
generic.
**Read first:** `GlobalPattern`, `OverrideSlots`, the `resolve*VoicingOverrides` functions,
`ProjectIO` override save/load.

**Do:**
1. Change `GlobalPattern` to `std::array<int, numVoices> patternIndex` plus
   `std::array<OverrideSlots, numVoices>` and the delay's override slots.
2. Replace the seven "references" functions with one.
3. Make `ProjectIO` map the old JSON keys to and from the arrays (temporary until S9).

**Out of scope:** the step loop's per-instrument trigger calls (they stay), the UI.

**Acceptance:**
- [ ] Goldens bit-identical; tests pass, including the project round trip.
- [ ] Smoke test: save a section, recall it, copy section overrides.

**Commit:** `S3: sections and overrides indexed by voice`

---

### S4 — Mix strip, stereo bus, FX return array (D9)

**Goal:** mixing becomes voice-indexed and stereo-capable, with the sound unchanged.
**Read first:** `renderInstrumentsAndDelay`, the master stage and channel copy in
`AudioEngine.cpp`, the `volume` / `muted` / `delaySend` atomics in each synth.

**Do:**
1. Add `MixStrip { level, mute, sends[numReturns = 2] }` per voice, owned by the engine. Move
   `volume`, `muted` and the resolved delay send there. The synths no longer own mix state.
2. Voices render mono into their scratch buffers. Sum them, **in today's order** (kick, bass,
   skank, snare, hihat, perc, lead), to a stereo bus with L = R.
3. Returns array:
   - return 0 = DubDelay, mono in, output placed on L and R;
   - return 1 = reserved, inert (no processing, zero output).
4. Document in code: returns are processed in index order, and a future return-to-return send
   may only target a higher index. **No routing code.**
5. The limiter processes stereo.

**Out of scope:** pan, reverb, return-to-return sends; moving `DelaySend` out of the enums
(that's S6).

**Acceptance:**
- [ ] Goldens bit-identical. They are stereo interleaved with L = R today, so the bus must
  produce identical samples.
- [ ] New test: return 1 output is exactly zero.
- [ ] New test: mute and volume behave as before (render with mute on equals silence for that
  voice, including its send).
- [ ] Smoke test passes.

**Commit:** `S4: mix strips, stereo bus, FX return array (D9), sound unchanged`

---

### S5 — Live-event queue and allocation check (D11 class 1, D6)

**Goal:** performance controls reach the audio thread through one bounded queue. Allocation on
the audio thread becomes testable.
**Read first:** the `manual*TriggerRequested` atomics, `pendingCommand`, mute handling.

**Do:**
1. Add a fixed-capacity single-producer/single-consumer event queue: timestamp (sample
   offset), voice, type (trigger, mute on/off), value.
   - Discrete events are never dropped silently: overflow increments a counter that the UI
     can read.
2. Route the manual triggers and mute through it. Volume and send-level knobs stay atomics,
   which are latest-wins by nature.
3. In `RawDubRegressions`, add an **allocation counter**: a test-only global `operator new`
   that counts calls while a thread-local "in audio callback" flag is set, wrapped around
   engine rendering.

**Out of scope:** pattern edits (S8), transport commands (keep `pendingCommand`).

**Acceptance:**
- [ ] Goldens bit-identical.
- [ ] Zero allocations during the rendering of all three demos.
- [ ] Mute latency ≤ 1 block (test).
- [ ] Overflow is counted and doesn't corrupt state (test pushes capacity + 10).
- [ ] Live triggers land at their sample offset (test).
- [ ] Smoke test: manual triggers and mute in the app.

**Commit:** `S5: live-event queue (D11 class 1), audio-thread allocation check`

---

### S6 — Parameter scopes: voice-scope sends (D5)

**Goal:** sends become voice-scope parameters with their own curves and overrides, separate
from engine parameters. This is the precondition for the D5 engine-change rule.
**Read first:** S1 tables, the `DelaySend` handling (`resolveDelaySends`, the enums,
`ProjectIO`).

**Do:**
1. Add `VoiceParamID { Send0, Send1 }` with its own metadata table (scope = voice).
2. Remove `DelaySend` from every engine enum. Renumbering is allowed (no compatibility), but
   `ProjectIO` maps the old `DelaySend` curve, override and value keys into `Send0` until S9.
3. Add voice-scope curve and override storage beside the engine-scope storage, in the pattern
   and the section. Resolve sends from it, per step, as today.

**Out of scope:** Velocity curve (D3, investigated later); DrumLayers scope (confirmed at S12).

**Acceptance:**
- [ ] Goldens bit-identical. The demos' send curves and overrides must resolve to the same
  values.
- [ ] Test: a send curve survives save/load.
- [ ] Test: Send1 is stored but inert.
- [ ] Smoke test: send knob and send curve on every instrument.

**Commit:** `S6: voice-scope parameters, sends moved out of engine enums`

---

### S7a / S7b / S7c — Single edit path and minimal undo (D10)

**Goal:** every user edit goes through one `EditController` on the message thread, grouped
into gestures, with working undo and redo. Split in three so each commit stays reviewable.
**Read first:** `MainComponent.cpp` (where it writes engine state), JUCE `UndoManager`.

**Shared design:**
- `EditController` owns a `juce::UndoManager`. A gesture opens a transaction (mouse-down, or
  start of a pattern operation) and closes it (mouse-up, or the end of the operation).
- Each action stores before and after values (or a snapshot of one pattern or section), and
  applies them through the same code path as a fresh edit.
- Depth is bounded (e.g. 100 gestures). Cmd-Z and Shift-Cmd-Z.
- In S7 the controller writes the engine state directly, as today. S8 then separates the
  audio copy.

**S7a — step data and pattern operations:** toggle, level, pitch, length, clear, copy, paste,
make-unique, pattern select.
**S7b — parameters and mixing:** knobs (one gesture per drag), presets, volume, mute, sends,
delay settings.
**S7c — DRAW and arrangement:** curve point edits (one gesture per drag), section overrides,
section save, recall and copy, song edits.

**Out of scope:** an undo history UI; undo of transport or tempo (decide later; default not
undoable).

**Acceptance (each sub-stage):**
- [ ] Goldens bit-identical; tests pass.
- [ ] **Property test** for the categories covered so far: start from a demo, apply 500 random
  gestures, then:
  - undo all → the saved project is byte-identical to the start;
  - redo all → byte-identical to the end state.
- [ ] One mouse drag = one undo step (test via synthetic gesture begin/end).
- [ ] `check.sh` gains a grep guard: no direct writes to engine state for the covered
  categories in `MainComponent.cpp`. The S7c version covers all categories.
- [ ] Smoke test includes undo and redo of each covered category.

**Commits:**
- `S7a: edit path + undo for step data and pattern operations`
- `S7b: … parameters and mixing`
- `S7c: … curves, sections, song`

---

### S8 — Step-boundary publication, latest wins (D11 class 2)

**Goal:** the audio thread plays its own copy of each voice's playing pattern, replaced only
at step boundaries. Edits can't be read half-applied.
**Read first:** `docs/architecture/GLOBAL_ARCHITECTURE_REVIEW.md` D11, the S7 controller, `advanceStep`.

**Do:**
1. Per voice, three preallocated pattern buffers:
   - **active**, owned by audio;
   - **pending**, an atomic exchange slot;
   - **spare**, owned by the message thread.
2. After every class-2 edit, the controller copies the voice's playing pattern **from the
   model** into spare and exchanges spare with pending. An unconsumed older pending comes back
   as the new spare, so the latest publication wins.
3. At each step boundary, if pending is fresh, the audio thread swaps it with active.
4. Pattern **selection** (switching index) keeps today's timing (immediate at the next step).
   Add a `ChangeBoundary { Step }` enum with that single value, as the reserved hook for
   class 3.

**Ownership after S8:** the pattern banks become the message-thread **model**. The audio
thread reads only its per-voice active copies, which include the pattern's curves. Copying into
spare happens on the message thread, so any allocation there is allowed; the audio thread only
exchanges pointers.

**Out of scope:**
- quantised changes (class 3);
- continuous curves (S11);
- **section overrides**: they stay per-value atomics as today. If the S8 stress test shows
  torn reads there, report it as a follow-up stage instead of fixing it in S8.

**Acceptance:**
- [ ] Goldens bit-identical.
- [ ] **Stress test:** a message-side thread applies random pattern shifts at random times
  while rendering. Every played step must belong to a whole before- or after-pattern, never a
  mix.
- [ ] **Coalescing test:** 100 edits between two step boundaries → the audio side plays the
  final model state; no edit is lost from the model.
- [ ] Zero allocations (S5 counter).
- [ ] Edit-to-audible latency ≤ 1 step (test).
- [ ] Smoke test: rapid step toggling while playing.

**Commit:** `S8: step-boundary pattern publication (D11 class 2), latest wins`

---

### S9 — New persistence schema (D7)

**Goal:** a versioned format written and read by one generic Voice serialiser. All legacy
paths deleted.
**Read first:** `ProjectIO.cpp`, `Tools/RawDubDemo.cpp`, `RawDubTests` (legacy parts).

**Do:**
1. Schema with `formatVersion: 2` and voices as an array, each with:
   - voice id and engine;
   - parameter values (by scope and name, from the S1 tables);
   - pattern bank;
   - curves and overrides (by scope);
   - mix strip;
   
   plus sections, song and the delay.
2. Files without `formatVersion: 2` are **refused** with a clear message in the app.
3. Delete:
   - `migrateLegacyKick`, `migrateLegacySawMixCurve`, the legacy bass and delay paths;
   - `testLegacyKickMigration`, "legacy delay loads as Free", the legacy-bass checks.
4. **Regenerate** `demos/*.json` with `RawDubDemo` (it builds through the engine API), so the
   goldens load the new format.

**Acceptance:**
- [ ] Goldens **bit-identical** from the regenerated demos. This proves the new format carries
  the same music.
- [ ] Round-trip test: save → load → save gives byte-identical files.
- [ ] Refusal test: an old-format file is refused with no partial state.
- [ ] Smoke test: Save As and Open in the app.

**Commit:** `S9: project format v2, legacy migrations removed, demos regenerated`

---

### S10 — Explicit section length, independent voice cycles (D4)

**Goal:** a section has its own length. Voices loop their own lengths from the section start
and reset at its boundary.
**Read first:** `advanceStep` (cycle = longest pattern), song advance.

**Do:**
1. Add `sectionLength` (steps) to sections. New sections default to the longest pattern
   length, so today's behaviour is unchanged when lengths divide evenly.
2. Replace the "longest pattern" cycle with it.

**Acceptance:**
- [ ] First check whether any demo has pattern lengths that don't divide the longest one.
  - If none: goldens bit-identical.
  - If some: the change is intended. Re-record the goldens in this commit, listen, and state
    which demo and why.
- [ ] Timing test: voices of 5, 7 and 16 steps stay in phase for a 64-step section and all
  reset at its boundary.
- [ ] Smoke test: a song with two sections of different lengths.

**Commit:** `S10: explicit section length, independent voice cycles (D4)`

---

### S11 — Control grid and `continuous` rate (D5)

**Goal:** the infrastructure for continuous DRAW, independent of buffer size. No parameter
switches to `continuous` in Phase A.
**Read first:** S1 tables (`rate` field), `processBlock` chunking, `PointCurve`.

**Do:**
1. Add a control grid: every N samples (e.g. 32), counted from the transport position, not
   from block starts.
2. Evaluate curves of `continuous` parameters at grid points, in **musical position** (the
   fraction of the pattern), with per-sample linear smoothing between points.
3. Have the chunking loop split at grid points as well as at steps.

**Acceptance:**
- [ ] Goldens bit-identical (no parameter is `continuous` yet).
- [ ] Test-only voice parameter set to `continuous` with a ramp curve: the value sequence is
  identical at block sizes 1, 32, 64, 511 and 2048.
- [ ] Zero allocations.
- [ ] CPU overhead at 64-frame blocks reported against the S0 timing.

**Commit:** `S11: control grid and continuous evaluation rate (D5), not yet used`

---

### S12 — Drum voice slots, preallocated engines, engine change (D2, D5, D6)

**Goal:** the four drum instruments become four drum voice slots. Each preallocates all four
drum engines and can switch engine under the D5 rule.

**Decision needed before starting:** confirm whether `DrumLayers` parameters (sample, sample
level and tune, synth level, bits, crush) are **voice scope**, i.e. kept on engine change. The
recommendation is yes.

**Read first:** `KickSynth`, `SnareSynth`, `HiHatSynth`, `PercSynth` (the common
trigger/render shape), `DrumLayers`, the S6 scopes.

**Do:**
1. `DrumVoice` slot: holds one instance of each drum engine. `engine` is an atomic index read
   per block. On a switch, the outgoing engine is choked (short fade) and the incoming one
   starts clean.
2. Engine-change gesture through the S7 controller:
   - keep the steps, mix strip and all voice-scope values, curves and overrides (sends);
   - reset engine-scope values to the new engine's defaults;
   - clear engine-scope curves and overrides in all of that voice's patterns and sections;
   - undo restores everything.
3. The four existing drum tabs show slots 0–3 with their original engines. Add a minimal engine
   selector per drum tab, so the rule can be tested in the app.

**Acceptance:**
- [ ] Goldens bit-identical (each slot on its original engine).
- [ ] Engine-switch test while playing: zero allocations, peak of the transition ≤ the
  declared click limit (use `RawDubRegressions` stability helpers).
- [ ] Scope test: after a switch, every voice-scope value, curve and override is unchanged, and
  every engine-scope curve and override is cleared.
- [ ] Undo test: undo restores the project byte-identically.
- [ ] Smoke test: switch the Snare slot to Perc and back while playing; undo.

**Commit:** `S12: drum voice slots, preallocated engines, engine change (D2/D5/D6)`

---

### S13 — Step record: length/decay scale and rolls (D3)

**Goal:** the shared step record gains a length/decay scale and rolls.
**Read first:** `StepPattern`, the step loop, the S5/S8 event and publication paths, the drum
`trigger` signatures.

**Do:**
1. Per step:
   - `decayScale` (neutral = 1.0, so no change by default);
   - `roll` ∈ {1, 2, 3, 4, 6, 8} (default 1).
2. Rolls schedule sub-step triggers at exact sample offsets inside the step, through the
   chunking loop (and the event queue if useful).
3. Minimal UI to set a roll and a decay scale on a step (a modifier-drag on the step button is
   enough for now).

**Out of scope:** roll level shape and continuous velocity (investigations, §5).

**Acceptance:**
- [ ] Goldens bit-identical (neutral defaults).
- [ ] Roll timing test: hits for ×1–×8 at the exact expected sample offsets, at 44.1 and
  48 kHz, at several block sizes.
- [ ] 128 hits in one step (16 voices × 8): no queue overflow.
- [ ] ×8 at 140 BPM on every drum engine: no non-finite output, no peak above the click limit.
- [ ] Save/load and undo cover the new fields.

**Commit:** `S13: step decay scale and rolls x1-x8 (D3)`

---

### S14 — 16 drum voices, capacity measurements (D1, D6)

**Goal:** the engine holds 16 drum slots. Measure whether that is affordable.

**Do:**
1. Raise the drum slot constant to 16. The UI still shows the four existing drum tabs; the
   DRUMS page is Phase C.
2. Extend `RawDubBaseline timing` with a worst-case project: 16 drum voices, heaviest engine
   each, ×8 rolls on every step, delay on.
3. Report the memory of the engine and project model.

**Acceptance:**
- [ ] Goldens bit-identical.
- [ ] Worst-case timing reported at 64, 256 and 1024 frames, at 48 kHz: mean, p99 and max
  callback time as a share of the buffer duration.
- [ ] Memory reported.
- [ ] **Decision handed back to the user:** keep 16, or lower the cap, based on these numbers.

**Commit:** `S14: 16 drum slots, capacity measurements`

---

## 4. Risks

| Risk | Mitigation |
|---|---|
| Bit-identical goldens broken by changed float summation order | Keep today's voice order in every sum (S4). If identity is truly impossible, stop and report with the max sample difference. Don't re-record silently |
| `MainComponent.cpp` (4257 lines) makes S7 large | Split into S7a/b/c; grep guard grows per sub-stage |
| A stage needs an unplanned change | Stop, report, and let the plan be amended rather than widening the stage |
| Timing (S11, S13) changes block behaviour | `RawDubBaseline blocks` plus the new invariance tests at block size 1 |
| Perc fix (S0) changes goldens | Re-record only in that commit, with the reason |

---

## 5. After Phase A

- **Phase B — Bass V2.** The offline experiments (E1–E10 in the bass assessment) can run any
  time, outside the app. Production work starts after S14, with its own staged plan: a new
  `BassVoice` engine, retiring the old bass engines, Sub lock (as validated by E6),
  `continuous` timbre parameters, and goldens re-recorded as an intended change.
- **Phase C — DRUMS page.** UI for up to 16 voices on a shared grid (visible count still open),
  per-voice engine selection, rolls and decay entry, mute and trigger pads.
- **Investigations, not yet planned:** continuous velocity as a DRAW curve, roll level shape,
  reverb (`HANDOFF.md`), delay → reverb send, a unified drum engine.

---

## 6. Session handoffs

Copy one block into a fresh Claude Code session. Each assumes the protocol in §2.

**S0**
> Raw Dub, stage S0 of `IMPLEMENTATION_PLAN.md` (in `docs/architecture/` after this stage;
> for now it's at the repo root, copied there by the user). First run `git status`: commit the
> uncommitted research files listed in `HANDOFF.md` on a new branch
> `research/babylon-kick-bass-reverb` (not merged), so the tree is clean. Then merge
> `docs/handoff-2026-12-16`. Merge `phase0/safety-net` and run the golden check before any
> other change; if it fails with no `Source/` change, compare toolchain fingerprints and
> re-record in a separate commit. Then merge
> `phase1/stabilise-perc` as a separate commit (re-record the Mac goldens only if the Perc fix
> changes them, and say why). Create `Tools/check.sh` as in §2. Add the three architecture docs
> under `docs/architecture/`. Tag `pre-voice-baseline`. Record `RawDubBaseline timing`.
> Do not change `Source/` beyond the Perc fix. Report the check results and the known-failure
> count.

**S1**
> Raw Dub S1: add `Source/ParamInfo.h` with a constexpr table per ParamID enum (name, min,
> max, curve-capable, rate = trigger, scope = engine). Make the `resolve*VoicingOverrides`
> functions read their ranges from it. No behaviour change: goldens must stay bit-identical.
> Add a test that every enum id has one row and the ranges equal the old literals.

**S2**
> Raw Dub S2: add `VoiceId` and `PatternBank<Slot>`. Replace the seven per-instrument copies
> of bank, index, clipboard, make-unique, find-empty and section references in `AudioEngine`.
> Keep the named accessors as one-line forwarders so the UI and ProjectIO don't change.
> Goldens bit-identical.

**S3**
> Raw Dub S3: `GlobalPattern` becomes arrays indexed by `VoiceId` (pattern index,
> OverrideSlots), plus the delay overrides. One generic "sections referencing pattern"
> function. ProjectIO maps the old JSON keys (temporary until S9). Goldens bit-identical.

**S4**
> Raw Dub S4 (D9): add `MixStrip { level, mute, sends[2] }` per voice. Move volume, mute and
> the resolved delay send out of the synths. Sum to a stereo bus (L = R) in today's voice
> order. Returns: 0 = DubDelay, 1 = inert. Returns are processed in index order; a future
> return-to-return send may only target a higher index (comment only, no code). Stereo
> limiter. Goldens bit-identical; add tests for an inert return 1 and for mute/volume.

**S5**
> Raw Dub S5 (D11 class 1): add a fixed-capacity SPSC live-event queue (sample offset, voice,
> type, value) for manual triggers and mute, with an overflow counter. Add an audio-thread
> allocation counter to RawDubRegressions (test-only operator new + thread-local flag); it
> must report zero for all demos. Tests: mute latency ≤ 1 block, overflow, sample-accurate
> live trigger. Goldens bit-identical.

**S6**
> Raw Dub S6 (D5): add voice-scope parameters `VoiceParamID { Send0, Send1 }` with their own
> table, curves and overrides. Remove `DelaySend` from every engine enum. ProjectIO maps the
> old DelaySend keys to Send0 until S9. Send1 stored but inert. Goldens bit-identical; test
> that a send curve survives save/load.

**S7a / S7b / S7c**
> Raw Dub S7a (then b, then c) (D10): add `EditController` with `juce::UndoManager`, one
> transaction per gesture, bounded depth, Cmd-Z / Shift-Cmd-Z. S7a covers step data and
> pattern operations; S7b parameters, presets and mixing; S7c curves, section overrides and
> song. Route the covered UI edits through the controller only. Add the 500-random-gesture
> undo/redo property test and the grep guard in check.sh. Goldens bit-identical.

**S8**
> Raw Dub S8 (D11 class 2): per voice, active / pending / spare pattern buffers. The
> controller publishes complete copies from the model after each edit; the latest wins;
> audio swaps at step boundaries only. Add `ChangeBoundary { Step }` as the reserved class-3
> hook. Tests: no torn reads under random-timed shifts, coalescing of 100 edits, zero
> allocations, latency ≤ 1 step. Goldens bit-identical.

**S9**
> Raw Dub S9 (D7): project format v2 (`formatVersion: 2`, voices as an array, parameters by
> scope and name). Refuse other files cleanly. Delete all legacy migrations and their tests.
> Regenerate `demos/*.json` with RawDubDemo. Goldens must be bit-identical from the
> regenerated demos; save → load → save byte-identical.

**S10**
> Raw Dub S10 (D4): add an explicit section length; voices loop their own lengths from the
> section start and reset at its boundary. New sections default to the longest pattern.
> Check the demos' pattern lengths first: goldens bit-identical if they all divide evenly,
> otherwise re-record with the reason. Timing test with 5/7/16-step voices.

**S11**
> Raw Dub S11 (D5): add a control grid (every N samples from the transport position) and the
> `continuous` evaluation rate, with smoothing. No real parameter uses it yet. Test-only
> parameter: identical value sequence at block sizes 1/32/64/511/2048. Zero allocations.
> Report CPU overhead. Goldens bit-identical.

**S12**
> Raw Dub S12 (D2/D5/D6): first confirm with the user that DrumLayers parameters are voice
> scope. Then: four drum voice slots, each preallocating Kick/Snare/HiHat/Perc engines;
> engine switch with a choke; engine-change gesture keeps steps, mix and voice scope, resets
> engine scope, clears engine-scope curves and overrides; undoable. Minimal engine selector on
> the drum tabs. Goldens bit-identical. Tests: allocation, click limit, scope, undo.

**S13**
> Raw Dub S13 (D3): per-step `decayScale` (neutral 1.0) and `roll` ∈ {1,2,3,4,6,8},
> sample-accurate sub-step triggers, minimal step-button UI. Tests: roll offsets at several
> rates and block sizes, 128 hits per step, ×8 click/finite check on every drum engine,
> save/load and undo. Goldens bit-identical.

**S14**
> Raw Dub S14 (D1/D6): raise drum slots to 16 (UI unchanged). Extend `RawDubBaseline timing`
> with a worst-case 16-voice ×8-roll project. Report mean, p99 and max callback time at
> 64/256/1024 frames (48 kHz) and memory. Hand the keep-16 decision back to the user.
> Goldens bit-identical.
