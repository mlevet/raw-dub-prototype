# Bass V2: production integration plan (for review; nothing implemented)

Written 2026-12-18 after B0 (E1 to E10, E9b). Evidence for every statement: `BASS_V2_EXPERIMENT_FINDINGS.md`.
Labels: **derived**, **tested** (offline, Python model), **pending** (not done). Items marked **DECISION** need the user.
No production code has been written; `Source/` is unchanged; the old bass engines need no compatibility.

## 0. What changed since the assessment and the handoff

| Topic | Assessment / handoff | Now |
|---|---|---|
| Grit | options A, B, C open | **A**, mapping M5; B and C dropped |
| Focus | VPS or TPT, open | **full-range VPS** only; TPT and the reduced range dropped |
| Sub Lock | a stage (B3) after the core, "dynamic lock approved for testing" | **corr**, internal to the voice from the first audio stage (the fundamental is a contract that every later control relies on); table and quad dropped |
| Oversampling | a measured budget (NL-ALIAS-001) | **fixed 8x**, one value, no selector; benchmark still required |
| Fold | not a named control (part of the shaper) | a **control** (independent of Grit and Metal) |
| Metal | PM at ratio R, index I | kept; inharmonic ratios and C7 kept; **ratio constant within a note** (per-trigger) |
| Instability | fast noise on the modulator | kept; acts only through Metal |
| Settle, Speed | candidates | Settle bipolar kept; Speed provisional (E4 inconclusive) |
| Accents | not specified | G3 (Metal + Fold) and G4 (VPS) as decaying pushes, short and long |
| Headroom | unspecified | fixed attenuation only, about 9 dB provisional; no limiter, pumping or dynamic compensation |
| E10 | open | no new control; Nomadix leaves a 4 dB smooth residual (open, optional) |
| Handoff stages B1 to B5 | B3 lock, B4 timbre | re-cut below (section 9) |

## 1. Frozen synthesis architecture and parameter set

Signal flow per sample (all inside `BassVoice`, no engine selector, no visible lock):

1. Carrier phase `phi` (from Tune, pitch of the step, Glide, Legato); VPS phase map `g_v(phi)` (SYN-VPS-001, d = 1/2) with `v = 0.5 + 5 Focus`; `theta = 2 pi g_v - pi/2`.
2. Metal: `theta += I sin(2 pi R phi_unwrapped + sigma n(t))`; `n` = lowpassed noise at the base rate (1.5 kHz), interpolated to the oversampled rate; the **unwrapped** phase must drive the modulator (E5 bug).
3. Shaper at 8x: `x = sin(theta)`; fold `G = pi/2 + (24 - pi/2) w`, mix `m = min(1, 8w)`; `y = tanh(k (x_fold + b))`, DC removed. `k` from Grit via M5, `b` from Weight.
4. Decimate to the base rate.
5. Sub Lock (corr): `D_F` = one-cycle correlation of the pre-lock signal with `2 (sin theta + j cos theta)`, window `L = round(fs / f0)`;
   output `y + (D_T - D_F) . (sin theta, cos theta)`, `D_T = A / H_hp(f0)` with `A` the fixed fundamental amplitude (Babylon core, 1.1186) and `H_hp` the 20 Hz Butterworth response (phase compensation). [tested]
6. 20 Hz 2nd-order Butterworth high-pass; note envelope (3 ms attack, release); fixed voice gain.

**Parameters** (existing: Tune, Length, Glide, Legato, Volume, delay send):

| Parameter | Rate | Role | Range (model) |
|---|---|---|---|
| Weight | continuous | bias b: odd/even balance; removes bite when raised | 0 to 1.5 |
| Grit | continuous | drive k (M5) | 0 to 1 |
| Focus | continuous | VPS v | 0 to 1 |
| Fold | continuous | fold depth | 0 to 1 |
| Metal | continuous | PM index I | 0 to 3 |
| Metal ratio | trigger | R, set per note | 0 (off) and 1.2 to 6.3 in the tested set |
| Instability | continuous | noise on the modulator | 0 to 1 |
| Settle | trigger | bipolar pitch settle (+27 cents, tau 58 ms was the only clean reference) | provisional |
| Speed | trigger | settle time | provisional |

**DECISION D1 (accents).** E8 shows intensity and duration are reachable through existing parameters. The minimum honest set that keeps G3/G4 playable from a step is:
`StepLevel::Accent` (already exists, 1.15 gain) fires a decaying push, defined by one amount per direction (Accent Metal+Fold, Accent Focus) and one shared Accent Decay: 3 parameters.
Alternative with zero new parameters: accents only through DRAW curves (no per-step tie). Recommendation: the 3-parameter version, defaults off so projects without accents are unaffected. G3 = Metal +0.25 and Fold +0.08, G4 = Focus +0.20, short 0.15 s, long 0.6 s (E7/E9 values).
Nothing else is added (no engine, no oversampling, no lock controls).

## 2. Nonlinear mappings and slider resolution

Measured on the bite level (1 to 5 kHz share, 1 dB = one assumed step, **not a measured JND**):

- **Grit:** M5 (clean quarter, log k 0.3 to 1.8, then equal-dB bands) is smooth: about 6 dB per 0.05 near 0.5, about 8 dB per 0.1 at the steepest. Keep M5 as a table (`mapM5.npy`) shipped as a small constant array.
- **Fold:** reaches the G6 level at 0.15 of its travel and saturates by 0.3 (10 dB per 0.02 near zero). **DECISION D2:** slider-to-parameter taper (a power or table, to be fitted so bite is about linear in dB over the first 30%); the final shape to be tuned by ear.
- **Focus:** reaches the G6 level at 0.4; non-monotonic near neutral (-46 dB at 0.06, -51 at 0.1). The taper should make the first 0.1 monotonic (**pending**: needs a small offline sweep).
- **Metal:** 0 to 1.5 holds almost all the useful range; the top is only for destruction. A taper (for example squared) gives resolution near 0.1 to 0.5; the full range to 3 stays.
- **Weight:** acts as a bite remover (down to -159 dB at 1.5) and an odd/even control; it needs a true zero for Salvation-like pure tones.
- **Instability:** useful range is short; 0.05 already reaches G6 bite at Metal 1.0.
- **Rule:** most slider travel for the territory between G1 and G6 (user), the extremes stay reachable (C5 to C7 and "everything high").
Resolution is measured with the E8 script on the C++ voice and compared with the offline table (section 8).

## 3. Corr Sub Lock, transients and infrasonic protection

- **Implementation:** running complex sums over a ring of `L` samples (`sin theta`, `cos theta` precomputed per sample): O(1) per sample, about 15 to 30 ns at 1x in the sketch. [tested sketch]
- **Variable window (pending).** The offline model used the exact `L` per sample; with glide the production window changes. Required: a drift-free running window (or a one-cycle recursion) validated against the offline result (steady 0.00 dB, glide <= 1.5 dB and <= 24 degrees).
- **Transients (tested):** cold start 3 dB off in the first half cycle at C2; legato 1.0 to 1.1 dB, 12 to 16 degrees; retrigger inside a cycle needs the sums reset on a hard retrigger and kept on legato (decision of behaviour, **pending test**).
- **Contract:** the fundamental amplitude is constant (A) whatever Weight, Grit, Focus, Fold, Metal do; loudness therefore tracks the harmonics (+3.5 to +4 dB). Intentional amplitude envelopes are not touched.
- **Infrasonic protection (open).** Facts: the 20 Hz high-pass cannot remove inharmonic sidebands at |n - mR| f0; worst energy below 0.6 f0 is -5 dB re the fundamental (C2) in the 96-case grid, 4 cases above -10 dB.
  Candidates (none implemented): (a) accept as roughness (user: "some movement is acceptable in inharmonic and unstable sounds"; fundamental collapse and excessive infrasonic energy are not); (b) a gentle high-pass on the harmonic layer near 0.8 f0 (derived: bounds sidebands below f0, costs H1 only);
  (c) steepen the final high-pass with a phase-compensated 4th-order at the lowest notes (derived; B0 phase cost to be measured). **DECISION D3**, measured first in B2 with a pass criterion fixed beforehand (proposal: energy below 0.6 f0 <= -20 dB re the fundamental at B0, E1, C2 for the moderate set, no limit for C7).
- A genuine failure means fundamental collapse in the long-window line (> 6 dB) or excess infrasonic energy; one-cycle excursions with an exact long-window level are measurement artefacts (sideband beating) and are not failures.

## 4. Fixed 8x oversampling and the optimised benchmark

- **Correction (P1):** the alias numbers that motivated the factor were inflated by a measurement artefact (see findings, E7/E8 corrected): moderate settings alias at or below -68 dB even at 1x; 8x is justified by C7 and the extremes. Cost is negligible (P1: 0.16 to 0.32% of a core), so fixed 8x stays.
- Everything nonlinear (VPS, PM, fold, tanh, bias) runs at 8x; the lock and the rest at the base rate. The decimator and interpolation filters are **pending**: design from the Sheet's multirate/NL-ALIAS-001 material, not from memory; the linear-phase latency must be compensated or a minimum-phase design chosen (**DECISION D4**: constant latency of the bass against the kick).
- **Sample rate:** fixed 8x at 44.1 and 48 kHz; behaviour at 88.2/96 kHz (a fixed 8x is 768 kHz) is **DECISION D5** (proposal: keep 8x and measure; do not add a selector).
- **Benchmark (required before committing):** a standalone C++ harness (outside `Source/` first, then in `RawDubTests`) with: polyphase halfband cascade, vectorised transcendentals with a stated accuracy (error vs libm below -100 dB re the signal), the lock and the high-pass; settings: core, G6, G3/G4 peaks, VPS 0.6 + Fold 0.2, "everything high"; pitches B0, C2, C3; 44.1, 48, 96 kHz; report ns per sample, percent of one core, and p99 per buffer of 64, 256, 512. The unoptimised sketch: full voice 0.72% of a core at 4x, 2.15% at 8x (44.1 kHz). The existing budget: 16 drum slots rolling x8 cost 1.9% mean and 2.8% p99 of the buffer at 48 kHz.
  **Pass criterion (proposal, for the user to set):** bass voice <= 3% of one core mean and <= 5% p99 at 48 kHz, 256 buffer, worst setting, on the user's machine class.

## 5. Gain staging against the kick and the master

Facts (read from code and renders, [tested]): master stage is `tanh(0.9 x)` per channel (`AudioEngine.cpp:1050`), not a lookahead limiter. The demos calibrate to about -12 LUFS (`trimMix`). Current dry demo levels: kick peak -6.6 dBFS, bass peak -9.8 (steppers) and -7.4 (rockers96), whole-file RMS kick -17.4 and bass -15.3 dBFS, full mix peaks -2.2 and -1.2 before the master.
E9: fixed bass gain 0.209 (G6 line at -15.3 dBFS RMS) gives bass peaks of -4.3 to -8.9 dBFS and mix peaks up to +0.6 dBFS before the master with G3 accents, -2.5 after it; E9b stays at -1.8 or below.
A bass sine at +9 dBFS in the soft clip takes the kick line down by 10.9 dB (at -9.8 dBFS: 0.3 dB; at -3: 1.4 dB).
**DECISION D6 (open until E9 is judged on the whole demos):** the voice gain is one `constexpr` (the convention of `amMakeupGain`: "if it overshoots, change the dB value, do not add a control"); no limiter, no pumping, no dynamic compensation. The value is fixed by rendering all tracked demos with the new bass and checking (i) peak before the master <= 0 dBFS, (ii) kick line change <= 1 dB at bass peaks, (iii) loudness not below the old bass at equal Volume.

## 6. Articulation, accents, legato, DRAW

- **Accent carry-over (answer to the user's question).** The persistence between notes in E9/E9b was a property of the scripts (accent envelope not gated at the note end), not of the voice (details in the findings). Production proposal **(D7)**: the accent envelope belongs to the note that fired it: it restarts at each accent trigger, is cut with the note's release, and survives only through legato. The "decays through following notes" behaviour is a deliberate alternative to be heard first (it can be rendered for the user before choosing).
- **Notes:** 3 ms attack and an 80 to 100 ms release (the fixed values the assessment proposed folding into Settle and Length: kept fixed). Length is the gate; Legato keeps phase and sums, Glide slides pitch; step levels Ghost/Normal/Accent keep their gains (0.5, 0.85, 1.15). The lock fixes the fundamental, so these gains and the note envelope must be applied **after** the lock, otherwise the lock would cancel them (they are intentional amplitude envelopes, E6).
- **DRAW:** continuous timbre parameters read lanes (`ControlGrid.h`, 32-sample grid, linear ramps). Lane budget: Weight, Grit, Focus, Fold, Metal, Instability = 6 of `maxContinuousLanes = 8` (**DECISION D8**: raise the cap; the other voices must not be starved). Metal ratio is per trigger. Grid size stays 32 (E7: 128 is audible on Fold and VPS at 5 to 50 Hz).
- **Hard steps and roughness:** the instrument does not smooth; automation shaping (a 20 ms minimum transition on the VPS lane, which shows +3.4 dB click vs +0.6) is a **DECISION D9** and is not required for audio safety.

## 7. Integration with the existing system

(From the code survey of `Source/`: 20 bass parameters in `BassParamID` / `kBassParams`; trigger resolves `BassVoicingOverrides` (curve > section override > knob); `setupCurveableParam` rows in `MainComponent.cpp` ~703 to 727; `addContinuousParam` / `getLaneValues` exist and no synth reads them yet; `ProjectIO` `formatVersion` 2 refuses any other value.)

- **Parameter table:** replace the 20 entries by the new table in one renumbering (the handoff already says to renumber once when the engines go); rows for Weight, Grit, Focus, Fold, Metal, Instability set `ParamRate::continuous`; Metal ratio, Settle, Speed, Tune, Length, Glide, Accent amounts and decay `trigger`. `BassVoicingOverrides` shrinks to the same set. `static_assert` against `maxParamsPerInstrument` stays.
- **Project format:** bumping `formatVersion` to 3 is the clean path (no backward compatibility is a recorded decision); old projects are refused with the existing message. **DECISION D10** (check how unknown keys are treated first).
- **Undo and edits:** every parameter change goes through `EditController`; the three `check.sh` grep guards must still pass; no direct writes from `MainComponent`.
- **UI:** keep the page minimal: the six continuous controls, ratio, Settle, Speed, accent controls, Length, Glide, Legato; no engine, oversampling or lock widget. Slider tapers per section 2. The bass pattern keeps pitch, levels, curves, section overrides.
- **Presets** (`InstrumentPreset.h`) and the demos (`RawDubDemo.cpp`) must be re-authored on the new parameters; goldens are re-recorded **only with the user's consent**, after before/after excerpts (as for Roots76). The Chamberlin bass known failures disappear from `known-failures.txt` (the ceiling and list update with it).
- **Retirement:** engines Classic/Analog/PD/FM, AM mode, Warmth, Color, ColorEnv, ColorDecay, Sub, Ratio (FM), Feedback, Drift, drive transient, pitch/filter envelope, cutoff/resonance. Drift (slow wander) is **DECISION D11**: gone, or kept under Settle? (Solomon And Sheba showed about 20 cents of wander; not studied here.)

## 8. Regression tests and comparison against the offline prototype

1. **Contract tests (RawDubTests):** steady fundamental within 0.05 dB and 1 degree of the target for a grid of (Weight, Grit, Focus, Fold) at B0, E1, C2; Metal grid within the E6/E10 tolerances (long-window level within 1 dB at 96/96 cases, B0/E1/C2); nothing above +8 dB peak re A for any parameter combination (offline: +7.2 to +7.6 in adversarial runs, +8.6 worst).
2. **Determinism and safety:** block-size invariance (1, 32, 64, 511, 2048), sample-rate checks (44.1, 48, 96), zero audio-thread allocations, denormals/NaN/Inf, adversarial automation (random target for every parameter at every control tick; finite, repeatable), Instability with a fixed seed.
3. **Offline parity:** export reference renders from `Tools/analysis` (a small set: core, G3, G4, G6, VPS 0.6 + Fold 0.2, C5, C7 at B0, E1, C2, 1 s each, 44.1 kHz) as float32 fixtures with their descriptors (H1 line, band shares, centroid, odd/even, sub share); the C++ test compares descriptors, not samples (tolerance: H1 0.1 dB, bands 1 dB, sub share 2 dB). Sample-exact equality is not expected (different oversampling filters).
4. **Alias budget:** C++ render vs a 16x offline reference per the E7 script; the numbers in the findings (8x: G3 -64, G4 -68, G6 -77, VPS + Fold -39 dB in 1 to 5 kHz) are the floor, not a target.
5. **Zipper and click tests** on lanes (E7 suites) using the C++ voice.
6. **Gain test:** the demo set rendered with the new bass (peak before master, kick line change, loudness), the section 5 criteria.
7. **Goldens:** unchanged while the old path renders; re-recorded after listening, with consent.
8. **Benchmark** (section 4) as a documented, repeatable harness.

## 9. Proposed stages (replace the handoff's B1 to B5; each stacks on the previous, check.sh before every commit, wait for the user)

| Stage | Content | Gate |
|---|---|---|
| P0 | commit findings and plan (this change); user reviews the plan and decides D1 to D11 | **user approval of the plan** |
| P1 | optimised C++ benchmark harness outside the app (8x chain + corr lock + HP), pass criterion D4/D5 | benchmark verdict |
| P2 | tag `bass-engines-final`; new parameter table, project format, `BassVoice` skeleton behind the Bass voice id (silent or core only); old path still renders, goldens unchanged | tests green |
| P3 | core + 8x + corr lock + high-pass + note envelope + Legato/Glide; infrasonic criterion measured (D3); parity tests | contract and parity tests |
| P4 | Fold, Focus (VPS), Metal (index and ratio), Instability, with their tapers (D2) | per-control tests, E8 independence |
| P5 | Settle, Speed, accents (D1, D7), step levels after the lock | articulation tests |
| P6 | lanes read by the voice (DRAW), lane cap (D8), block-size and sample-rate tests | invariance tests |
| P7 | UI, presets, demos, gain staging (D6), goldens re-recorded with consent | before/after listening |

## 10. Decisions (settled with the user, 2026-12-18) and what remains

| # | Decision |
|---|---|
| D1 | Three accent parameters: Metal+Fold amount, Focus amount, Decay. Amounts default 0, Decay 150 ms. The existing one-gesture Accent step stays the only trigger. |
| D2 | Fixed nonlinear sliders, stored as normalised 0..1 (so retuning a table later changes what stored values mean: treat the tables as frozen once files exist). Fold, Focus, Metal and Instability use bite-based tapers (`Tools/analysis/e8b_tapers.py`, `Source/BassV2Tables.h`); Weight is `1.5 u^2`; Grit is M5. Focus: the non-monotonicity is physical (bite dips 10.9 dB, deepest at f 0.071, dips between f 0.059 and 0.513), no monotone map removes it; the taper compresses each dip into about 3% of the travel instead of skipping timbres. |
| D3 | Moderate-setting criterion (<= -20 dB re the fundamental between 2 Hz and 0.6 f0, B0/E1/C2) provisionally approved; also report absolute energy below 20 Hz; extreme settings including C7 keep infrasonic protection. Remedy chosen after the P3 measurement. |
| D4 | No latency compensation for now (0.3 to 0.4 ms). |
| D5 | Fixed 8x at all sample rates. |
| D6 | Start at -6.6 dB re the 0.5/A voice gain; validate in P7. |
| D7 | Pending listening (`E9d/wav/D7_*`); the user prefers carry-over. Does not change the parameter table. |
| D8 | 16 continuous lanes (done in P2: `maxContinuousLanes = 16`). |
| D9 | Compare no smoothing with 0.5 to 2 ms before accepting clicks; preserve sharp articulations. Offline comparison rendered (`E9d/wav/D9_*`). |
| D10 | Project format version 3, no backward compatibility. |
| D11 | Drift retained provisionally, default 0. Speed stays provisional. The Nomadix residual is left alone. |

**P2 as built differs from the table in section 9 in one respect.** The cut-over (replacing the old Bass parameter table, serialising the new one, project format 3, retiring `BassSynth`) cannot coexist with "old path still renders, goldens unchanged": the Bass voice id has one table and one voice. P2 therefore adds the new table, mappings, tapers, lane cap and a silent `BassVoice` skeleton **beside** the old path, tested, not wired. The cut-over, format 3 and the golden re-record (with consent) move to P3 together with the DSP.

**Stage status (2026-12-18):** P1 to P7 are built; see BASS_V2_P3_CUTOVER.md, P4_DRAW, P5_ARTICULATION, P6_LANES and P7_FINAL for what each stage did and measured. The user's "P4" was this plan's lane work (P6 content); P4's own content (Fold, Focus, Metal, Instability with tapers) was built in P2/P3.
