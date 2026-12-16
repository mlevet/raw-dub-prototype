# Raw Dub design review assessment

As of 15 December 2026. Baseline: `main` at b9d0793; reviewed docs: `docs/raw-dub-design` at 37570c4.

## Summary

Both DSP findings in the review are correct, but the filter problem is wider and more serious than the docs say. I reproduced both numerically and in the real synth classes. The plan should start with stability fixes that leave every existing project sounding exactly as it does now.

- **Filter instability is not only a Perc problem.** Five voices use the same Chamberlin filter with the same 1.9 coefficient cap: Kick, Hi-Hat, Perc, Skank and Bass. At 44.1 or 48 kHz, four of them become unstable inside their normal knob ranges. In the real voice code, the bad settings either saturate each note into full-level noise for its whole length (Perc, Hi-Hat, Kick) or overflow to non-finite output (Perc with Drive 0, Skank, Bass). Each voice falls silent again when its note ends. Snare is the only one that stays stable.
- **Perc with Drive at 0 can break the delay until you restart.** The filter overflows to infinity, and infinity × 0 gives NaN. So even with Perc's delay send at zero, NaN gets into the delay loop, and the delay outputs nothing but NaN from then on.
- **The modal restrike jump is real, but its main cause is the pitch ratio, not timing.** Retuning a ringing mode downward boosts the leftover vibration by about the old frequency divided by the new one. A falling fill is exactly that case. Old modes can also come back when you switch mode sets.
- **The design direction is sound.** I agree with the vision, the bars-first editor and the idea of working in small slices. I disagree on two points of scope. Finer timing can start as a per-step roll rather than a change to the timing grid. And undo has to be built from scratch, because the app has none today.
- **Compatibility is achievable.** All three demo projects sit in the stable region, and the existing kick migration shows how to version a format change. The filter and NaN fixes can be proven bit-identical on the demos. The modal fix changes sound only where a ringing mode is retuned, so it gets an A/B listening test and its own decision entry.
- **DSP Integration Sheet:** Checked against the 2026-08-15 snapshot (all 1,334 files match their checksums). The Sheet backs the modal fix directly (OSC-REC-MATRIX-001) and the move to a TPT filter (FILT-TPT-001). It doesn't cover Chamberlin stability, so that bound is labelled derived and tested.

## What was checked

The baseline is main at b9d0793, which is the same commit the docs cite. The docs themselves are on branch docs/raw-dub-design, commit 37570c4.

- **Build:** I configured the project with CMake against a fresh JUCE checkout (commit 70ab2db, 11 Dec 2026) at the sibling path the build expects. RawDubTests and RawDubRender build on Linux without any changes.
- **Existing tests:** RawDubTests runs to "all tests passed".
- **Real-code harnesses:** these link the actual PercSynth, HiHatSynth, KickSynth, DubDelay and ModalBank classes. Each voice is triggered repeatedly at 44.1, 48 and 96 kHz. I measured peak level, RMS, non-finite output samples and the level in the last 0.25 s.
- **Stability scan:** I applied the exact recurrence and clamp to every knob range set in MainComponent.cpp, across all resonance values from 0 to 0.95.
- **Demo projects:** I read the filter settings stored in Steppers149, Roots76 and Rockers96.
- **Not tested:** the GUI, actual callback timing on a Mac, and listening tests.

The harnesses live in a scratch folder, not in the repo. I can turn them into RawDubTests cases in Phase 0.

## Verified DSP findings

### 1. Chamberlin filter stability, all voices

The stability bound in TESTS.md is correct. With f = 2·sin(π·fc/sr) and damping q = 1 − resonance, the filter is stable only when:

```latex
f^2 + 2fq < 4 \quad\Longleftrightarrow\quad f < \sqrt{q^2+4} - q
```

That bound runs from 1.236 at resonance 0 to 1.951 at resonance 0.95. So the shared 1.9 cap is safe only when resonance is above about 0.9. The comments in HiHatSynth.cpp get this wrong in two ways. They say the filter is stable for any resonance up to f = √2, and that f = 2 is the hard limit. In fact **low** resonance is the dangerous case, and the limit is far below 2.

The table shows the reachable ranges as set in MainComponent.cpp. "Unstable from" is the lowest cutoff that diverges at any resonance.

| Voice | Cutoff range | Unstable from, 44.1 kHz | Unstable from, 48 kHz | 96 kHz | Measured in real code |
| --- | --- | --- | --- | --- | --- |
| Perc (q fixed at 0.7) | 200–20,000 Hz | 11.08 kHz | 12.06 kHz | stable | 16 kHz, Drive 0.1: each note saturates at 0.87 (RMS 10× the 96 kHz render). Drive 0: output reaches 3.4e38, then infinity |
| Hi-Hat | 2–14 kHz | 9.36 kHz | 10.18 kHz | stable | 12 kHz, res 0.1: each note saturates at 0.76 (RMS 3× the 96 kHz render); silent again once the note ends |
| Kick | 40 Hz–10 kHz | 9.36 kHz | stable | stable | 10 kHz, res 0, 44.1 kHz: peak 1.05, RMS 2.6× the 96 kHz render. Stable at 48 kHz, as predicted |
| Skank | 200–20,000 Hz | 9.36 kHz | 10.18 kHz | stable | 15 kHz, res 0.1: overflows to non-finite output at 44.1 and 48 kHz (Phase 0) |
| Bass stage 1 | 100–4,000 Hz + up to 3 kHz filter envelope, key-tracked on non-Classic engines | 9.36 kHz | 10.18 kHz | stable | Analog, 4 kHz, res 0.1, a note 36 semitones up: overflows to non-finite output at 44.1 and 48 kHz (Phase 0). Key tracking pushes the cutoff to the 0.45·sr clamp, where f is capped at 1.9. The code comment calls this "not reachable", but it is |
| Snare | 200–8,000 Hz | stable | stable | stable | — |
| Kick knock (q 0.35) | 100–800 Hz | stable | stable | stable | — |
| Lead | — | stable | stable | stable | Already uses a TPT (Simper) state-variable filter, which is unconditionally stable |

I reproduced the TESTS.md impulse peaks exactly: 1.709 and 2.69e27 at 44.1 kHz, 1.482 and 2.01e23 at 48 kHz.

The Bass Analog second stage has the opposite problem. Its cap of 0.55 is based on a wrong limit (0.586); the true bound for damping 1.414 is 1.035. It is stable, just more conservative than needed: stage 2 can't go above about 3.9 kHz at 44.1 kHz. That limit is now part of the Analog bass sound, so I recommend documenting it, not changing it.

None of the demo projects reaches an unstable setting. Each demo's Kick is at 8 kHz / 0.1, Hi-Hat at 6 kHz / 0.1, and Perc at 20 kHz, which means the filter is off.

### 2. Non-finite values reach the master and the delay

When the filter overflows, each voice resets its state only after a double has overflowed, roughly 700 samples later. Before that, the output is either saturated by Drive or is a huge finite value. With Drive 0, Perc converts that value to float infinity. AudioEngine then computes `percScratch[i] * percSend` for the delay send. Because infinity × 0 is NaN, NaN reaches the delay even when the send is zero. DubDelay has no finite-value guard. In a test where I fed it one infinite sample, 96.5% of its output over the next 10 s was non-finite. It stays that way until the buffer is cleared, for example when a project loads.

The master stage, `tanh(0.9·x)`, passes NaN straight through.

### 3. Modal restrike

The TESTS.md numbers reproduce to three decimals: 3.701, 7.131 and 10.974 at 48 kHz. A single strike peaks at about 2.5. The doc puts the jump down to phase and strike spacing, but those are second-order. The main cause is structural:

- `strike()` replaces a1 and a2 but keeps y1 and y2. A two-pole resonator's amplitude for a given state scales roughly with 1/sin(w). So when a ringing mode is retuned **downward**, the leftover vibration is boosted by about f\_old/f\_new: ×7.3 for 440 → 60 Hz. When it is retuned upward, the vibration is cut.
- Changing the gap only moves the peak around, between 6.9 and 11.2 for gaps of 5–200 ms. The ratio dominates.
- Restriking at the **same** pitch peaks at 3.0–3.7. That is ordinary physical build-up and should stay.
- **Wood → Block → Wood is confirmed.** Block uses 3 of the 6 mode slots, so slots 4–6 freeze mid-oscillation. They come back on the next Wood strike, peaking at 2.02 even with a zero-gain strike.

This bears directly on the Nomadix falling-fill prompt in VISION.md and on the Rockers96 tom fills, which use Perc with the Skin set.

### 4. Smaller verified points

- **AudioEngine:** it splits each block at 16th-note boundaries, applies `tanh(0.9·x)` to the mono sum, and copies that to the other channels. That matches the docs.
- **Scratch buffers:** they are presized in prepare(), but can still be reallocated on the audio thread if a block arrives larger than expected. The code acknowledges this.
- **DubDelay:** it reads at an integer offset, with feedback capped at 0.95. When Time changes, the read point jumps immediately with no smoothing. Drive is normalized so the loop gain never exceeds Feedback, which today's fix confirmed.
- **Lead:** PCM playback speed is updated once per block, as the docs say. At a 1024-sample buffer that is about 21 ms per update, so slow glides may sound stepped.

## Review of the six documents

| Doc | What holds up | Inaccuracies or gaps | Suggested change |
| --- | --- | --- | --- |
| VISION.md | The design test, starting from the bass, mouse and keyboard being enough, exact repetition, and keeping the musical choices in demo data. | None found. The reference timestamps can't be checked here. | Keep as written. |
| DECISIONS.md | D01 (seven instruments; I count the same seven), D02, D03 and D05. D07 has the right priority. | D06 assumes a variable timing grid. The data model is 64 fixed 16th-note slots of atomics, and curves and Song Mode are indexed by step. | Add D08: "per-step roll before a grid change". Add D09: "filter fixes must be bit-identical in the stable region". |
| DSP\_ARCHITECTURE.md | The table of existing paths matches the code. The guidance on where to share code and the real-time rules are good. | The audit covers Perc only and doesn't mention that Lead already has a stable TPT filter to reuse. The Integration Sheet cards can't be checked without the bundle. | Point to Lead's `tptLowpass` as the shared filter candidate. |
| INTERFACE.md | The baseline description is accurate. Gestures in StepButton.cpp match it, including the 24-semitone viewport and edge scrolling. Fixing the pitch reference during a drag makes sense. | "Undo a sweep" assumes undo exists; the app has none. Bass Length is already a per-step curveable parameter (50–4,000 ms hold), which the doc doesn't mention. | Treat undo as its own task. Decide whether the Length lane edits the existing Length curve, which needs no format change, or a new gate property. |
| ROADMAP.md | The order (stability → bass → fill → shared component → performance) and the review-handoff format. | Step 1 is scoped to Perc only. Step 3 implies a grid refactor. | Widen step 1 to all Chamberlin voices plus NaN containment. Try rolls before a grid change. |
| TESTS.md | Both findings reproduce exactly. The stability bound is right. The native and playing tests are well chosen. | It explains the restrike jump as phase and spacing; it's mainly the frequency ratio. Its "related recurrences" are unverified, and four of them fail (see above). | Add the reachable-range scan and the NaN-into-delay case as regression tests. |

On the branch, the README drops the line that Raw Dub is not a DAW, with no plugin formats and no menu diving. Since keeping the instrument's identity is a stated constraint, I'd keep that line.

## Cross-check against the DSP Integration Sheet

The Sheet supports both Phase 1 directions. Three findings rest on my own derivations and tests, because the Sheet doesn't cover them. The Sheet's source rule allows this as long as each one is labelled.

| Finding or fix | Evidence state | Sheet claim | What the Sheet adds |
| --- | --- | --- | --- |
| Chamberlin bound f² + 2fq < 4 | derived and tested | None. FILT-TPT-001 notes only that Chamberlin and TPT are different algorithms | The q-aware cap must be labelled as derived, not cited from the Sheet. |
| Perc filter moved to TPT | Sheet-backed | FILT-TPT-001 | Lead's `tptLowpass` uses a different state convention from the Sheet's R = 1/(2Q) form, so confirm the mapping before reusing it. TPT doesn't make sudden coefficient jumps safe on its own. Run its minimum test: an fc sweep at Q 0.5, 0.707, 5 and 20, with parameter jumps and decaying tails. |
| Modal restrike jump | Sheet-backed, and the fix is tested | OSC-REC-MATRIX-001, FILT-TIMEVAR-001 | The Sheet says this directly: changing ω while keeping the old state changes amplitude, and constant-amplitude retuning needs the state re-seeded from the desired phase. A prototype of that fix outside the repo cut the 440 → 60 Hz peak from 10.97 to 3.67, in line with a same-pitch restrike. |
| Non-finite values in the send and delay | derived and tested | RT-SAFETY-001 item 5, DELAY-COMB-001 | Every stateful unit needs explicit NaN/Inf guards. With tanh and a filter inside the loop, the delay needs a bounded-state test, because \|g\| < 1 alone no longer proves stability. |
| Golden renders as the Phase 0 gate | contract | RT-SAFETY-001 | Snapshots alone don't prove a unit works. Add impulse, silence, DC, near-Nyquist, parameter-extreme, rapid-automation, block-size, sample-rate and long-run finite-state tests. |

The eight cards that DSP\_ARCHITECTURE.md cites:

| Card | Where it applies | Assessment |
| --- | --- | --- |
| DAFX2014-57-SVF-KMETHOD-001 | Bass filter, whose cutoff moves every sample | The card says time-varying stability is conditional and depends on the topology. It gives no formulas, so use FILT-TPT-001 and FILT-TIMEVAR-001 for Phase 1. |
| VA-STATEFUL-ADAA-001 | Drive inside DubDelay's loop, and voice drive stages | Phase 5 at the earliest. Its 1.5-sample delay equivalence would change the loop timing, so it needs a version. |
| DAFX2018-09-TAPE-SPEED-DELAY-001 | Delay time changes | It confirms that length-style and speed-style delay are separate modes. Phase 5 keeps a tap crossfade as the default and adds a tape mode only as an option. DubDelay already reads before writing, so there is no implicit unit delay. |
| DAFX2014-70-TR808-BASS-CIRCUIT-001 | Kick/Bass resonant body (Phase 5) | An implementation candidate only, with an arithmetic check; listening comparisons are source-only. This matches the doc's caveat. |
| SYN-GPU-MODAL-CYMBAL-001 | Hi-Hat, Perc modal bank | Its complex one-pole mode form keeps amplitude constant when retuned (derived). That's an alternative to re-seeding, but it changes the ModalBank structure. The GPU parts don't apply. |
| DAFX2017-22-CARILLON-MODAL-001 | Tools/analysis fit scripts, mode sets | Useful for fitting ModeSet ratios and decays from the reference recordings: estimate frequency first, then decay, then amplitude. Offline only. |
| DAFX2014-67-SNARE-DRUM-COLLISION-FDTD-001 | Snare | It requires a 3D air model and a nonlinear vector solve each sample, which is far beyond this instrument's budget. Treat it as background reading, not a candidate. |
| DAFX2017-79-EPIANO-FD-001 | Skank attack | The card notes that geometry and constants are missing, so it's pending. A short PCM attack stays the practical route. |

The re-seeding prototype also showed two policy questions. When the pitch doesn't change, the recomputed state isn't guaranteed to be bit-identical, so the fix should skip re-seeding when the coefficients are unchanged. When the mode set changes, Block's three modes carry their energy into Wood's first three, peaking at 1.47 with a zero-gain strike. Old frozen slots no longer come back.

## Phased implementation plan

The plan keeps ROADMAP.md's order, widens Phase 1 and makes it safer. Each phase ends at a gate you sign off. No phase changes the project format without a version number and a migration, following the pattern of `kickFormatVersion`.

Stability first; the project format changes only from Phase 3.

```text
Phase 0  Safety net         golden renders, failing tests   no sound change
   -> Phase 1  Stability    NaN guards, filters, modal      demos bit-identical
   -> Phase 2  Bassline     undo, guides, sweeps            no format change
   -> Phase 3  Gate and tie first versioned format          legacy behaviour as default
   -> Phase 4  Fills        per-step rolls first            grid change only if needed
   -> Phase 5  Delay, body  tap crossfade, new engine       performance tests
```

### Phase 0 — Safety net (no change to sound or UI)

1. Pin the JUCE version in the README. Builds currently depend on whatever sits at the sibling path.
2. Add golden renders to RawDubTests: each of the three demos at 44.1, 48 and 96 kHz, stored as hashes plus peak and RMS.
3. Turn this review's harnesses into tests: a reachable-range filter scan for each voice, a production-path impulse test for Perc, the restrike and Wood→Block→Wood cases, and NaN fed into the delay. The new tests are expected to fail until Phase 1.

**Gate:** the existing tests pass, the golden renders are recorded, and the new tests fail for the documented reasons.

### Phase 1 — Stability (no change where things already worked)

1. **NaN containment.** Add a finite-value check on each voice's output before the send mix, and on DubDelay's input and loop. It costs one comparison per sample and is bit-identical whenever the values are finite.
2. **Perc filter → TPT SVF,** reusing Lead's existing `tptLowpass`. Every demo has Perc's filter off, so the demos stay bit-identical. A/B the Cowbell preset (6 kHz), and report the usable cutoff range.
3. **Kick, Hi-Hat, Skank, Bass:** keep the 1.9 ceiling and add a cap that depends on q: f = min(f_requested, 1.9, 0.98·(√(q²+4) − q)). Signal paths where the coefficient never reaches the new cap are unchanged; bit-identity is claimed only where the Phase 0 baseline renders confirm it. The margin keeps every pole inside the unit circle, but it does not guarantee a fast decay: at q = 0.05 and f = 1.9 the complex pole radius is √(1 − fq) ≈ 0.951, which is −41.6 dB of pole envelope over 2 ms at 48 kHz (output peaks also depend on phase and initial state). Coefficient jumps are tested separately. The cost is that the top of the Cutoff range stops brightening at low resonance on 44.1/48 kHz, but those settings currently drone. Fix the misleading comments. Moving these voices to TPT can be a later, versioned choice (see open questions).
4. **Modal restrike:** at each strike, convert each mode's (y1, y2) state to amplitude and phase, then re-seed it at the new frequency with the same amplitude, so the energy carries over. Also zero any slots the new set doesn't use. A same-pitch restrike stays bit-identical. A retune stops jumping by f\_old/f\_new. Check by listening against the Rockers96 tom fills, and record the result as a decision entry.

**Gate:** all Phase 0 tests pass. Golden renders are identical, except Rockers96/Perc where the A/B was approved.

### Phase 2 — Write a bassline (UI only, no format change)

1. Add undo for the pattern editor: one snapshot of the voice's StepPattern per gesture, kept on the message thread, never touched by the audio thread.
2. Keep the pitch viewport fixed during a drag, add pitch guide lines, and add Tune sweeps with interpolation across skipped columns, all in the existing StepButton/StepPattern model. Try the bars view first.
3. Add Vel sweeps across the existing Ghost/Normal/Accent levels, leaving rests untouched.
4. Prototype Length mode on top of the existing per-step Length curve. Then decide, as a DECISIONS entry, whether a separate gate property is needed.

**Gate:** the two-bar phrase test at 149 BPM from TESTS.md passes, and loading and saving old projects round-trips byte-identical.

### Phase 3 — Gate, tie and repeat semantics (first format change)

Define explicit gate length and tie for Bass, with defaults that reproduce today's legato and hold behaviour exactly. Version the format and migrate. Test a repeated pitch, a tie and a gap at two tempos, including across the loop seam.

### Phase 4 — Make the fill land

Start with a per-step **roll**: a count of 1, 2, 3, 4, 6 or 8, plus an optional pitch step and level ramp. A default of 1 means old projects load unchanged. Eight 1/32 notes in a quarter is four steps with a roll of 2. Change the timing grid itself (D06) only if rolls fail the musical tests.

### Phase 5 — Delay and shared resonator

1. Crossfade between delay taps when Time changes, so jumps are clean. Fractional tape-style reads can follow as a separate mode.
2. Try the Kick/Bass resonant-body experiment as ROADMAP step 4 describes, behind a new engine choice, so existing presets don't change.
3. Run the performance tests from TESTS.md: callback timing at 64/256/1024-sample buffers, and a version played live through pattern changes.

## Open questions

- [ ] **Mode-set change:** should switching mode set reset the bank, or carry the ringing energy into the new set's modes?
- [ ] **Kick, Hi-Hat, Skank and Bass filters:** should they keep Chamberlin with a q-aware cap (no sound change), or move to TPT through a versioned migration (one filter everywhere, but a small change in timbre to measure)?
- [ ] **Modal retune:** carry the energy over, as recommended, or crossfade between two banks? Carrying it over is cheaper and keeps same-pitch restrikes as they are now.
- [ ] **Fills:** are per-step rolls enough to test the Disciples and Shaka roll-and-stop idea before any change to the timing grid?
- [ ] **Length mode:** edit the existing Length curve, or add a gate property?
- [ ] **Target sample rate:** which does the Mac normally run at, 44.1 or 48 kHz? The instability thresholds differ by about 800 Hz between them.
- [ ] **README wording:** keep the "not a DAW" line on the docs branch before merging?
