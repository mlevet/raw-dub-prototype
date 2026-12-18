# Bass V2: handoff for a fresh Claude Code session

> **Superseded for Phase B production by `BASS_V2_HANDOFF_PRODUCTION.md` (2026-12-18).** B0 (E1 to E10) is done; its §5, §6 and §9 are historical.

Written 2026-12-18, after Phase A was accepted (S1 to S14 plus fixes). Phase B is **not started**.
This file is the entry point; the decisions live in the documents it lists.

## 1. Where the code is

Phase A is **merged into `main`** (PRs #4 to #21, in order, with merge commits; `Tools/check.sh` passes on `main`).
The table shows what each PR contained; the branches are still on the remote but are no longer needed:

| PR | Branch | Content |
|---|---|---|
| #4 to #14 | `voice/s01-param-info` … `voice/s09-project-format-v2` | S1 to S9 |
| #15 | `voice/s10-section-length` | every section restarts at step 0, explicit section length |
| #16 | `voice/s11-control-grid` | control grid, `continuous` rate, not yet used by any synth |
| #17 | `voice/s12-drum-slots` | drum slots, preallocated engines, engine switch fix |
| #18 | `voice/s13-step-record` | step decay scale, rolls ×1 to ×8 |
| #19 | `voice/s14-sixteen-drums` | 16 drum slots (kept), UI launch-crash fix |
| #20 | `voice/s14b-unset-sentinel` | explicit unset value (bipolar parameters), launch smoke test, Roots76 golden re-recorded |

**Start Phase B from `main`.** Run `git checkout main`, `git pull`, `git log --oneline -3` and `Tools/check.sh` first
to confirm the state; do not assume. Branch each stage from the previous stage's branch (the first from `main`).
Never merge unless the user says so. Tag `pre-voice-baseline` marks the pre-restructuring state. PRs #1 and #2
(design docs) are still open and are not part of Phase A.

## 2. Read before doing anything

1. `docs/architecture/BASS_ARCHITECTURE_ASSESSMENT.md`: the hybrid design (Weight, Grit, Focus, Metal,
   Settle, Speed, Instability + Tune, Length, Legato, Glide), Sub lock (§6.3), retirement plan (§7),
   experiments E1 to E10 (§8), decisions (§9). Its labels matter: **[Hypothesis]** is a lead, not guidance.
2. `docs/architecture/GLOBAL_ARCHITECTURE_REVIEW.md`: D5 (parameter scopes and evaluation rate), D8 (order of work), D10, D11.
3. `docs/architecture/IMPLEMENTATION_PLAN.md`: §2 session protocol, §5 "After Phase A" (Phase B outline).
4. `Source/BassSynth.h/.cpp`, `Source/ParamID.h` (`BassParamID`), `Source/ParamInfo.h`, `Source/ControlGrid.h`, `Source/EditController.h`.
5. The memory notes: reference tracks and sound goals, delay taste, composition taste, development philosophy.

The assessment's DSP source rule applies: the DSP Integration Sheet is the binding DSP authority; no web or memory-based DSP claims.

## 3. Working protocol (unchanged from Phase A)

- Per stage: new branch stacked on the previous one, implement, run `Tools/check.sh`, commit locally
  (`<Stage>: …`, check summary in the body, trailer `Co-Authored-By: Claude Sonnet 5.5 <noreply@anthropic.com>`), report
  deviations, limitations and what was not tested, then **wait**. Push and PR (against the previous branch) only when told.
- Never merge. Never start the next stage unprompted. A stage that needs an unplanned change: stop and report.
- **Goldens are never re-recorded without the user's consent.** The new bass will change every demo's sound,
  so expect an intended re-record, with before/after excerpts for listening first (as done for Roots76 in `~/Music/RawDub Analysis/Roots76/`).
- Manual smoke tests need the app and a person; say plainly what you could not do.
- The user's name and email stay out of any external request. Stop only processes you started.
- No new architectural stage without a concrete justification.

## 4. What Phase A gives Bass V2

- **Voice model:** `VoiceId::Bass` is a legacy voice (7 legacy + 12 extra drum voices, 19 in all). Bass has no engine slots.
- **Parameters:** one `constexpr` table per scope in `ParamInfo.h` (name, min, max, `curveCapable`, `rate`, `scope`).
  `BassParamID` today has 20 entries, appended in order **only because saved projects needed it**; the
  assessment says to renumber once when the engines go.
- **Continuous rate:** `ParamRate::continuous` parameters are evaluated every 32 samples from the transport
  (`ControlGrid.h`), ramped linearly per sample; lanes are registered with `AudioEngine` and read with
  `getLaneValues(lane)`. **No synth reads them yet. Bass V2 is the first consumer**, so the consumer side (reading
  per-sample values inside a synth) is new work, and the block-size invariance tests (1, 32, 64, 511, 2048) belong to it.
- **Unset value:** a parameter that nothing supplies resolves to `unsetParam` (-1e30). Use `isSetParam()`/`pickParam()`
  for any parameter whose range can be negative; the old `>= 0` test only works for unipolar ones.
- **Editing:** every model change goes through `EditController` (undoable gestures). `check.sh` has three grep guards
  that fail if `MainComponent.cpp` writes step data, parameters, curves or sections directly.
- **Live events and publication:** `LiveEventQueue` (manual triggers, class 1) and `PatternPublisher` (step-boundary, latest wins).
- **Project format v2:** versioned JSON, one generic voice serialiser, v1 files refused on purpose. Renaming or
  removing bass parameters changes the file; decide with the user whether that bumps `formatVersion` (no backward
  compatibility is a recorded decision), and check how unknown keys are treated before relying on it.
- **Gates in `Tools/check.sh`:** build, `RawDubTests`, `RawDubRegressions` contract, zero audio-thread allocations while
  rendering the tracked demos, known-failure ceiling (22) with an ID list, three edit-path guards, golden renders, block-size
  error, and a **launch smoke test** (`Tools/launch-smoke.sh`, skipped without a GUI session).

## 5. State of the assessment's experiments

The assessment approves the hybrid **for offline prototyping only**. No experiment results (E1 to E10) are recorded in the
repository. Ask the user which have been run before assuming anything. Method and the benchmark stems:
`~/Music/RawDub Analysis/` (`stems/babylon`, `stems/nomadix`, `reference_hits`, `comparison*`, `kb`), analysis scripts in
`Tools/analysis/` (`fit_bass.py`, `rawdub_analysis.py`, …), and the research branch `research/babylon-kick-bass-reverb`
(not merged). Nothing in Source/ may change for an experiment.

Open design questions (assessment §9): Focus technique, Metal path, whether Speed survives, a Machine stage on bass,
Sub-lock implementation (dynamic lock is "approved for testing, not validated"), whether the fixed 3 ms attack and
100 ms release fold into Settle and Length.

## 6. Proposed staging (a draft for the user to approve or change; not a decision)

| Stage | Content | Gate |
|---|---|---|
| B0 | Run the offline experiments E1 to E10 in `Tools/analysis` and produce the listening gallery (E9) | **User listening verdict before any Source/ change** |
| B1 | Tag `bass-engines-final`; new bass parameter table and `BassVoice` skeleton behind the existing Bass voice id; read `continuous` lanes in a synth | goldens unchanged while the old path still renders |
| B2 | Core: asymmetric shaped sine, Weight, Grit, Tune, Length, Legato, Glide; retire the engines, AM mode and the old parameters (assessment §7) | new bass tests; goldens re-recorded after listening, with consent |
| B3 | Sub lock (both quadrature components) validated per E6 | E6 pass criteria fixed before running |
| B4 | Focus, Metal, Settle, Speed, Instability, as far as B0 confirms them | per-control independence (E8) |
| B5 | Continuous timbre via lanes; block-size and sample-rate invariance tests | tests at block sizes 1, 32, 64, 511, 2048 |

Items to retire also remove bass entries from the known-failure list (`check.sh` reports listed IDs that now pass);
the Chamberlin Bass Analog cases (`known-failures.txt`) disappear with the old engines.

## 7. Gotchas learned in Phase A

- BSD `sed -i` fails on patterns containing `%` or ranges; use python for edits. When rewriting `Tools/baseline/golden-mac-arm64.txt`
  keep its line endings (`open(..., newline='')`), or the whole file shows as changed.
- `RawDubTests` builds no UI. A UI array sized for fewer slots than the engine crashed the app at launch; the smoke test now catches that.
- Tests that compare a curve value with a knob need a value exactly representable in the normalised range (e.g. -18, -6, 12 for -24..24).
- Engine-state changes must be carried out before a new note starts (`syncDrumEngine`), or the first hit after a change is lost.
- Voices summed into the master keep the original order and skip exactly-silent extra slots, which is what keeps goldens bit-identical.
- Idle cost with 16 drum slots is about 3% above 4 slots; worst case with 16 slots rolling ×8 on the heaviest engine is about
  1.9% mean and 2.8% p99 of the buffer at 48 kHz (measured offline).

## 8. Known failures and limitations carried over

- 22 known DSP failures (`Tools/baseline/known-failures.txt`): Chamberlin filters in their unstable region (7), DubDelay recovery
  after an injected Inf (6), modal bank downward retune (6), modal bank stale slots (3).
- Drum slots 4 to 15 have no UI (the DRUMS page is Phase C). The S12 tab sliders edit the slot's original engine.
- Section length has no UI control. The 64-frame worst-case outlier (16.3% of the buffer, one callback in 30 s) was measured offline only.
- Manual smoke tests of the UI were never run by Claude.

## 9. Paste this into the fresh session

> Raw Dub, Phase B (Bass V2). Phase A is accepted and merged into `main`. First read
> `docs/architecture/BASS_V2_HANDOFF.md`, then the documents it lists. Run `git status`, `git log --oneline -5`
> and `gh pr list`, and confirm you are on an up-to-date `main`. Do not change `Source/` yet. Ask me which of
> the offline experiments E1 to E10 have been run, then propose the Phase B stages for my approval. Follow the
> protocol in §3: stacked branches, `Tools/check.sh` before every commit, never merge, never re-record goldens
> without my consent, wait for me after each stage.
