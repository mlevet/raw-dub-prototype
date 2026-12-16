# Raw Dub — Global architecture review: the DRUMS direction

Date: 2026-12-16 (v1 21:44 · v2 21:54 · v3 22:03)
Status: **D1–D11 approved, with amendments (§4). No production implementation. The repository
was not modified.**
Companions:
- `BASS_ARCHITECTURE_ASSESSMENT.md`
- `IMPLEMENTATION_PLAN.md` (staged plan for the Voice restructuring)

Code read: `main` @ 78e92f9, plus the unmerged branches `phase0/safety-net` @ 652a1e1 and
`phase1/stabilise-perc` @ 597221a.

Labels: **[Repo]** fact in the code (file named) · **[Sheet: ID]** DSP Integration Sheet
claim · **[Rec]** recommendation · **[Open]** undecided, owner = user.

---

## 1. Summary

1. The DRUMS direction changes the basic unit of Raw Dub. It moves from **seven named
   singletons** to **interchangeable Voice slots** sharing one grid. One concrete `Voice` type
   replaces plumbing that each instrument currently repeats in about 15 places.
2. **All eleven decisions are approved.** D9–D11 provide the structure that four future
   requirements need: stereo FX returns, individual reverb sends, gesture-based undo, live
   pattern manipulation. The features themselves come later, except a **minimal working
   undo**, which is built during the restructuring to validate the edit model.
3. **Every parameter has a scope.** Changing a voice's engine resets only **engine-scoped**
   settings and curves. Everything **voice-scoped** survives: composition, mixing, FX sends and
   their automation (D5).
4. **Order of work:** Voice restructuring (in small stages, `IMPLEMENTATION_PLAN.md`) → bass
   → DRUMS page.

---

## 2. Current architecture, in brief [Repo]

| Area | How it works today |
|---|---|
| Instruments | 7 fixed members of `AudioEngine` plus `DubDelay`. Each synth is monophonic and owns `volume`, `muted` and `delaySend` atomics. |
| Duplication | Per instrument: ParamID enum, pattern bank (16), index atomic, clipboard, make-unique, find-empty, section references, section overrides, `resolveXVoicingOverrides` (parameter ranges hard-coded inside), manual-trigger atomic, scratch buffer, resolved send, save/load, UI page. `MainComponent.cpp` 4257 lines, `ProjectIO.cpp` 985, `AudioEngine.h` 894. |
| Parameters | One `enum class` per instrument, append-only ordering, cap 24, fixed `std::array` storage. `DelaySend` is an ordinary curve-capable parameter inside each instrument's enum. |
| Step data | Up to 64 steps, 16 per page. Per step: on, level (Ghost / Normal / Accent), semitone offset. Skank adds a per-step chord flag (`SkankPatternSlot`). |
| DRAW | `PointCurve` per parameter per pattern, sampled **once at trigger**. Section overrides per parameter. |
| Timing | Sample-accurate step boundaries. Cycle = the longest pattern, so shorter patterns are re-phased every cycle. |
| Sections / song | 16 `GlobalPattern` slots, song = 32 entries × repeats. |
| Routing | **Mono** sum + one DubDelay with per-instrument send + master limiter. Channel 0 copied to the other channels. No reverb. |
| Editing | The UI writes straight into engine-owned atomics. There is no project model and no undo. |
| Live control | One trigger-request atomic per instrument. |
| Persistence | JSON (`juce::var`) with legacy migrations. The demos (`demos/*.json`) are written by `RawDubDemo` through the engine API. |
| Safety net | `RawDubTests` on `main`. **Not on `main`:** `RawDubRegressions` (DSP contract + known failures) and `RawDubBaseline` (SHA-256 golden renders of the 3 demos at 44.1/48/96 kHz, Mac arm64 and Linux files, block-size comparison, callback timing) live on `phase0/safety-net`. The Perc TPT fix lives on `phase1/stabilise-perc`. |

---

## 3. Requirements vs decisions

| Requirement | Decision |
|---|---|
| Several instances of one engine; 16 drum voices | D1, D2, D6 |
| Independent patterns and lengths per voice | D4 |
| Per-step pitch, velocity, decay, rolls | D3 |
| Shared DRAW, continuous, independent of buffer size | D5 |
| Engine change keeps composition and mixing | D5 (scopes) |
| Individual delay and reverb sends, stereo returns, future delay → reverb | D9 |
| Immediate muting and triggering | D6, D11 (class 1) |
| Gesture-based undo | D10 |
| Live pattern manipulation | D11 |

---

## 4. Decisions (all approved 2026-12-16)

### D1 — The Voice slot

- A `Voice` = engine kind + parameter values + pattern bank + section overrides + mix strip.
- **16 drum voices** (compile-time constant), confirmed by CPU and memory measurement. Bass,
  Skank and Lead each keep one slot with a fixed engine.
- **[Open]** Visible voice count.
- Not included: engine registry, plugin interface, dynamic allocation, routing graph, per-voice
  FX chain.

### D2 — Engines

- Each drum voice runs one of Kick, Snare, Hi-Hat or Perc.
- A unified drum instrument is later research.

### D3 — The step record

- **Note properties in the step:** on, level (Ghost / Normal / Accent), pitch offset,
  length/decay scale, roll.
- **Timbre in DRAW.** No per-step parameter locks.
- Voice-type extras stay voice-specific (the Skank chord flag).
- **Rolls:** {1, 2, 3, 4, 6, 8}, evenly spaced in the step, sample-accurate
  **[Sheet: RT-EVENT-001]**.
  - At 140 BPM, ×8 hits are 13.4 ms apart.
  - Worst case: 16 voices × 8 = 128 events in one step.
- **[Open, investigate]**
  - Continuous velocity as a per-voice **Velocity** DRAW curve scaling the step level.
  - Roll level shape.

### D4 — Timing

- Explicit section length.
- Voice cycles are independent and reset at section boundaries.

### D5 — Parameters, DRAW rate, engine change

- **Addressing:** (voice slot, scope, parameter id).
- **One metadata table per scope:** name, range, default, taper, curve-capable, evaluation
  rate. This replaces the ranges hard-coded in the resolve functions.
- **Two scopes:**
  - **Voice scope** (engine-independent, same for every engine of that voice type): FX sends
    (one per return, D9), Velocity curve (if adopted, D3). Volume and mute are live mix
    controls (D11 class 1), not curves.
  - **Engine scope:** everything the engine defines (Tune, Decay, Drive …).
- **[Rec, to confirm]** For drum voices, the shared `DrumLayers` parameters (sample, sample
  level and tune, synth level, Machine bits and crush) are **voice scope**. All four drum
  families have them, so a sampled layer survives an engine change.
- **Evaluation rate:**
  - `trigger` (default);
  - `continuous`: a major musical requirement. It runs on a **fixed control grid counted in
    samples from the transport**, with per-sample smoothing, so output doesn't depend on block
    size **[Sheet: RT-EVENT-001; RT-SAFETY-001 items 1–2]**.
- **Engine change** is one undoable gesture (D10).
  - **Kept:** all composition data (steps, levels, pitch, length/decay scale, rolls, pattern
    lengths, pattern bank, section assignments), all mixing data (volume, mute, every send),
    and **every voice-scope value, curve and section override**, including send automation.
  - **Reset:** engine-scope values to the new engine's defaults.
  - **Cleared:** engine-scope curves and section overrides, in all of that voice's patterns and
    sections.
  - Undo restores the previous engine with all its engine-scope data.
- Rejected: mapping engine curves between engines by role; a per-engine store in each slot.
  **[Open]** Revisit if live engine swapping becomes a performance gesture.

### D6 — Real-time ownership

- Each drum slot preallocates every drum family. An engine switch happens at a block boundary
  with a fade or choke. No allocation, locks or I/O on the audio thread
  **[Sheet: RT-SAFETY-001 item 6]**.
- **Subject to performance tests** (§8).

### D7 — Persistence

- Versioned JSON, one generic Voice serialiser, older files refused, migrations removed.
- What is saved is the project model of D10.

### D8 — Order of work

- Voice restructuring (including D9–D11 structure and minimal undo) → bass → DRUMS.
- Staged as in `IMPLEMENTATION_PLAN.md`: each stage builds, passes the safety net and keeps the
  app working.

### D9 — Stereo bus and FX returns

- Voices stay **mono**. The mix bus, FX returns, limiter and output are **stereo**.
- Each mix strip has a fixed send array, one send per FX return:
  - return 0 = DubDelay;
  - return 1 = reverb, inert until the reverb decision.
- **Future delay → reverb routing (reserved, not implemented):**
  - returns are processed in **fixed index order**;
  - a return may later send only to **higher-index** returns (delay 0 → reverb 1), so return
    routing can never form a loop;
  - adding it is one extra send on return 0, with no change to the voice or bus structure.

### D10 — Single edit path and minimal undo

- Every user edit goes through **one edit path** on the message thread. It changes the
  **project model** and publishes it to the audio side. The UI never writes engine atomics.
- A **gesture** (mouse-down to mouse-up, one knob turn, one pattern operation, one engine
  change) is the unit of undo.
- **Minimal working undo/redo is built during the restructuring** (Cmd-Z / Shift-Cmd-Z, bounded
  depth) to validate the edit model. Candidate: `juce::UndoManager` with one transaction per
  gesture.
- Its acceptance test: random gesture sequences, undone completely, must restore the saved
  project exactly, and redo must restore the end state.

### D11 — Three classes of change

| Class | Examples | When the audio thread applies it | Mechanism |
|---|---|---|---|
| **1. Immediate performance controls** | mute, live trigger, volume, send level knob, knob moves of trigger-rate parameters | next audio block (live triggers at a sample offset when timestamped) | fixed-capacity live-event queue; latest value wins for continuous controls |
| **2. Step-boundary pattern edits** | step toggle, level, pitch, roll, curve edit, pattern length, shift, reverse, paste, clear | the **next step boundary**, all at once | per-voice triple buffer of the playing pattern |
| **3. Quantised pattern changes (future)** | switching pattern, section or song position at the bar or cycle end | a declared musical boundary | reserved: a boundary type on the same swap. Not implemented now; today's behaviour is kept |

**When several edits arrive before the audio thread takes a pending swap [Rec]:**
- The **project model** is the single source of truth. Each publication is a **complete copy**
  of the voice's playing pattern built from the model, never a diff. So the newest publication
  contains every earlier edit.
- **Latest wins.** The message thread writes into a free buffer and atomically exchanges it
  with the pending slot. An unconsumed older pending buffer comes back and is reused.
- Nothing is lost, nothing blocks, nothing is allocated. The audio thread swaps pending ↔
  active only at a step boundary. It never sees a half-applied edit or a mix of two edits.
- **Class 1 events** are never coalesced away when they are discrete (triggers, mute toggles).
  Overflow is counted and exposed. Continuous class-1 values coalesce (latest wins).
- **Class 3 (future)** coalesces the same way: the latest request for a boundary replaces an
  earlier one.

---

## 5. Safe to defer

| Topic | Why it's safe |
|---|---|
| Visible drum voice count, DRUMS layout | Capacity is a constant; layout is UI |
| Unified drum engine | Either fits the Voice model |
| Reverb engine; delay → reverb send | D9 reserves the return and the ordering |
| Pan, stereo voices | The bus is stereo; pan is a later strip field |
| Undo history beyond minimal (depth, UI, history view) | The path and the minimal stack exist |
| Specific live manipulations; quantised changes (class 3) | The mechanisms exist |
| Continuous velocity, roll shape | DRAW curve / step field |
| Choke groups, mute-send semantics | Voice fields / behaviour flags |
| Swing; step probability, conditions, randomisation | Not requested. Don't add |

---

## 6. Effect on the bass redesign

- Approved for **offline prototyping**. Controls unchanged.
- Continuous DRAW = the D5 `continuous` rate. Grit stays independently drawable; accent adds on
  top.
- Sub lock: both quadrature components; **approved for testing, not validated** (E6).
- The bass's sends and Velocity curve are voice scope. Its timbre controls are engine scope,
  though the bass never changes engine.
- Production work starts after the restructuring.

---

## 7. Deliberately not proposed

A track framework beyond the existing instruments, a modular routing graph, a modulation
matrix or LFOs, per-step parameter locks, per-voice inserts, multi-output, dynamic voice
allocation, MIDI.

---

## 8. Tests and measurements

**Keep** (merged to `main` in stage 0 of the plan):
- `RawDubTests` (minus legacy parts);
- `RawDubRegressions` (contract must pass; known failures tracked);
- `RawDubBaseline` (golden SHA-256 renders, block-size comparison, callback timing);
- the in-code guards (non-finite self-heal, choke).

**Gate for every restructuring stage:** golden renders **bit-identical** unless the stage
declares an intended sound change. In that case the goldens are re-recorded in the same commit,
with the reason given.

**Add during the restructuring:**
- **Allocation check:** a test build counts heap allocations on the audio thread during
  rendering; required to be zero.
- **D11:**
  - live-event queue overflow counted, mute latency ≤ 1 block;
  - triple buffer: no torn reads under random-timed edits, latest wins;
  - D10 publications are complete copies.
- **D10:** random gesture sequences → undo all → saved project identical; redo → end state
  identical.
- **D5:**
  - continuous control grid identical at block sizes 1, 32, 64, 511, 2048;
  - engine change keeps every voice-scope value, curve and override, and clears engine scope;
  - undo restores everything.
- **D9:** the stereo bus renders the demos bit-identically (L = R); return 1 silent.
- **D4:** 5-, 7- and 16-step voices stay in phase for a section and reset at its boundary.
- **D3:** rolls ×1–×8 at sample-accurate offsets; 128 events per step; click-free at 13.4 ms.
- **D1/D6:**
  - CPU per callback, worst case 16 voices × heaviest engine × ×8 rolls, at 64-frame blocks;
  - memory of 16 slots.
- **D7:** round-trip of the new schema; older files refused.
