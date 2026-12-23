# Bass synthesis architectures: independent comparative study (2026-12-19)

**Read this after your blind listening.** It contains the architecture identities of every measurement, but no musical verdict and no preferred architecture: the musical judgement is left to the blind review. The blind key is in `~/Music/RawDub Analysis/bass_v2/architecture_comparison/answer_key/` and is not referenced here. Numbers describe how closely each synthesis architecture reproduces the stems under one fitting criterion; they are **not a ranking of musical merit** (section 9).

Scope: offline experiments only. No production DSP, interface, project format or golden baseline was changed; nothing was committed or pushed. All recordings, stems, excerpts, transcriptions and renders derived from them stay in `~/Music/RawDub Analysis/bass_v2/` (outside the repository). Tools: `Tools/RawDubArchLab.cpp` (new renderer, architectures C–G), `Tools/RawDubBassLab.cpp` + `Tools/lab/bassv2_lab_voice.h` (Bass V2, architectures A and B), `Tools/analysis/arch_*.py`, plus the earlier `lab_*.py` and `ref5_*.py`.

Labels: **[S]** sourced from the DSP Integration Sheet (claim ID given), **[D]** derived or measured here, **[X]** experimental design choice (no source claimed), **[H]** hypothesis.

## 1. Sources and what each choice rests on
The Sheet's DSP_SOURCE_RULE was read in full and the relevant sections consulted (§1 oscillators, §3 envelopes, §4 modulation, §38 TPT filters, §11 additive/pitch-synchronous extraction). Nothing from outside the Sheet was used.

| Element | Basis |
|---|---|
| Naive saw/pulse/triangle/square at an oversampled rate, then low-pass and decimate; "no fixed oversampling factor guarantees a rejection; measure alias energy" | **[S]** OSC-BANDLIMIT-001. The factor (8×, 16× for final renders) is **[X]**, checked by measurement (section 6). DPW/BLEP corrections (OSC-SYNC-DPW-001, OSC-DPW-AVERAGED-001) were not used. |
| Zero-delay state-variable filter: `g=tan(π fc/fs)`, `R=1/(2Q)`, `h=1/(1+2Rg+g²)`, `hp=(x−(2R+g)s1−s2)h`, `bp=g hp+s1`, `lp=g bp+s2`, `s1←g hp+bp`, `s2←g bp+lp` | **[S]** FILT-TPT-001. A 24 dB/oct low-pass is two of these in cascade with Q = 0.5412 and 1.3066 (the 4th-order Butterworth pole Qs already used by the project's 25 Hz high-pass, derived from the pole angles); the resonance mapping `Q2 = 1.3066(1+4 res)` is **[X]**. Coefficients are updated once per base-rate sample. |
| Phase modulation `y = sin(2π φc + I(t) sin(2π r φc))`, harmonic when `r` is rational; separate amplitude and index trajectories | **[S]** MOD-FMPM-001 (feedback PM, MOD-FB-FM-001, was not built). Index tracking with pitch `I ∝ (f0/60)^(−k)` is **[X]**. |
| Additive partials `x_k = a_k cos φ_k`, phase update `φ+=2π f_k/fs` | **[S]** SYN-UNIT-GENERATOR-001 / SYN-ADD-001. Per-partial delay, rise and decay (upper partials die faster, optionally bloom later) and the amplitude roll-off `1/√(1+(k f0/fc)⁴)` are **[X]**. |
| Envelopes declared segment by segment (target, duration, curve law, retrigger from current value or reset) | **[S]** ENV-SEGMENT-001. Raised-cosine attack, exponential-in-dB decay, raised-cosine release, 8 ms choke on retrigger: **[X]**, identical to the previous lab. |
| Controlled fundamental compensation: pitch-synchronous quadrature estimate over one period `a_k=Σ x sin(kω0T)`, `b_k=Σ x cos(kω0T)` and a correction toward a fixed target | **[S]** SYN-ADD-PITCHSYNC-001 for the estimator; the correction law and the target compensating the 25 Hz high-pass are the existing Bass V2 construction (**[D]** from the project). |
| Halfband Kaiser decimation, design verified on a dense grid (100 dB stop, 0.02 dB ripple) | project code (`bassv2_lab_voice.h`), design rule consistent with the Sheet's "verify on an independent grid" |
| The fitting objective, brief tables, phrase sound briefs, blind procedure | **[X]** |

Gaps: the Sheet gives no recipe for choosing synthesis parameters from a recording; the fitting objective of section 3 is **[X]** and no claim is made that it measures musical quality.

## 2. The Truth Dub fitting problem (done first)
**Reproduced [D].** An independent re-measurement of `truth_comparison.wav` (Desktop review package) gives the 250–1000 Hz band at **−6.3 dB re the 25–65 Hz band in all five lab versions, against −30.5 dB for the reference stem: 24 dB too much** (the stem: −30.5; the original mix, which contains other instruments: −11.5, an upper bound). Re-running the old timbre through the new objective gives +24.2 dB, matching your measurement.
**Cause [D].** The timbre of the earlier Truth renders was Weight .421, Grit .446 and **Fold .173**, where Fold was carried over from an earlier nearest-render fit and never re-optimised; the phrase fit only moved Weight and Grit. Ablation in the same renderer: with Fold = 0 the band is −1.6 dB (24 dB lower) and the H2–H5 criterion gets *worse* (5.6 → 7.1 dB). The old criterion (rms of H2..H5 peak levels re H1) therefore preferred the Fold-driven sound: it sees only four harmonic peaks (±3 %), so energy between harmonics, above H5 and in the 250–1000 Hz region does not count, and a Fold setting that raises H2 is rewarded while it adds 24 dB of upper-mid energy. The B DRAW reconstruction was closer on this metric (−29.5 dB) because its curves shaped the ladder without Fold.
**Correction [X].** The new objective (all terms in dB, render level-matched to the stem's sounding RMS first):
1. long-term spectrum in third-octave bands 25 Hz–1 kHz plus 1–2 kHz, absolute, excess energy penalised 1.6×;
2. the 250–1000 Hz band re 25–65 Hz (excess penalised more than deficit);
3. per-note harmonic ladders H2..H8 (floor −50 dB, excess 1.4×), harmonics below −45 dB re H1 weighted 0.35 and harmonics where the stem disagrees with the original mix by >6 dB (stem artefacts or other instruments) weighted 0.3;
4. spectral evolution: early (10–130 ms) minus late band energies (65–250 and 250–1000 Hz) per note;
5. fundamental level spread between notes;
6. onset transient shape (envelope −20…+100 ms, 10 ms steps);
7. amplitude trajectory (the earlier envelope error).
Weights 2.0 / 1.5 / 1.5 / 1.0 / 0.7 / 1.0 / 1.5. One parameter set per phrase; no per-note fitting. Result for Truth, Bass V2 with all six timbre sliders free: band excess +0.7 dB (was +24.2), objective 6.3 (was 20.2). The fits end with |250–1000 re 25–65 error| ≤ 5 dB for every reference except Warming (section 4).

## 3. Method
**Common chain [X]**: mono scheduler (gate, legato with optional glide, 8 ms choke) → generator at 8× (16× for the final renders) → Kaiser halfband decimation, group delay compensated with a 4-point Catmull-Rom read (an integer-sample compensation left a 0.2° phase error between oversampling factors; fixed) → optional fundamental lock → 4th-order 25 Hz high-pass → amplitude envelope × level. The 25 Hz high-pass is applied to **every** architecture to protect against infrasonic content and DC (pulse/saw). Bass V2 (A) and the improved V2 (B) run through the existing, engine-validated lab renderer (correlation ≥ 0.993 with the engine; section 3 of the envelope study).

**Architectures (smallest useful implementation of each)**
| | Sources and generator | Fitted controls (excluding the two envelope controls) | Notes |
|---|---|---|---|
| A Bass V2 | production: shaped sine, 8× oversampled, Sub Lock, production envelope | Weight, Grit, Fold, Focus, Metal, MetalRatio (6) | control; each reference fitted afresh with the new objective |
| B Improved V2 | A + natural decay, adjustable release, continuing legato envelope (C of the previous study), pitch-dependent Weight/Grit (pdW, pdG per octave from 60 Hz), fixed post-lock low-pass | A's six + pdW, pdG, low-pass (9) | start point = A's fit |
| C Subtractive I | triangle ↔ square mix, 24 dB/oct low-pass | cutoff, key tracking exponent, resonance, filter-envelope amount (octaves) and decay, wave mix (6) | triangle and square only have odd harmonics: H2 is structurally absent (measured H2 ≤ −77 dB at every pitch) |
| D Subtractive II | saw ↔ pulse, pulse width plus an envelope-driven width, same filter | cutoff, key tracking, resonance, filter envelope amount/decay, saw/pulse mix, width, width-envelope amount (8) | |
| E Two-operator PM | sine carrier, sine modulator, index envelope `I(t)=I_s+(I_0−I_s)e^(−t/τ)`, index key tracking | ratio (selected from 1, 2, 3, 4, √2, 2.76), I_0, I_s, τ, tracking (4 + ratio) | |
| F Minimal additive | 8 sinusoidal partials from one phase; weights from a tilt (dB/octave of partial number) and an even-partial offset, spectral roll-off with pitch tracking, upper-partial decay (rate grows with k) and delayed bloom | tilt, even offset, upper decay, bloom delay, roll-off frequency, roll-off tracking (6) | needs no oversampling (alias −99 dB even at G2, section 6) |
| G Hybrid | clean sine sub at constant level + separate layer: saw↔pulse → filter → 2nd-order high-pass at 1–3×f0, own level, decay and filter envelope | layer level, layer mix, cutoff, tracking, filter envelope amount/decay, high-pass ratio, layer decay (8) | the sub never goes through the filter |
Envelope controls (decay in dB/s 0–24, release 40–200 ms; attack fixed at 3 ms) are fitted in Protocol 2 and fixed in Protocol 1.

**Protocols.** *Protocol 1 (controlled):* identical notes, pitches, timing; the **same envelope for all seven** (B's fitted decay and release, 3 ms attack) so only the sound generator differs; timbre-only fits (A is the V2 generator under that common envelope, B adds the register mechanism); the same reference drum stem under every version in the `with_drums` files; no effects. *Protocol 2 (best musical reconstruction):* each architecture also optimises its own decay and release and uses its own register mechanism (key tracking of cutoff, index, roll-off; pdW/pdG for B); still one parameter set per phrase. Sub Lock is **not** imposed on C–G: all C–G reference renders are natural-fundamental (lock 0); A and B keep the production lock. The effect of imposing the same lock on every architecture is measured separately (section 5).
Optimiser: 40–70 random starting points in the normalised parameter box (fixed seeds), then Nelder–Mead from the three best distinct starts (60–90 iterations). About 0.3 s per evaluation including analysis; ~2 500 s per reference for both protocols. The optimiser's run-to-run variance was **not** measured (section 10).

**Material.** The five corrected literal transcriptions (64 steps; Truth, Warming, Heights, Kitachi, High Rise) and the five original phrases (72 BPM, 32 steps): 1 deep foundation (B0, E1; 12 steps each, long silence); 2 mechanical digital roots (ten short notes on F1, G1, A1 with precise rests); 3 elastic legato (E1→G1→A1→C2→G1→E1, 70 ms glide); 4 octave dialogue (E1, E2, G1, G2); 5 primitive heavyweight (C1, F1, slow and sparse). The phrase sounds are fitted to **sound briefs** taken from measured reference families (near-sine of Heights; H3-led ladder of Kitachi; even-rich ladder of Truth; High Rise's pitch-dependent ladder interpolated in log frequency; a decaying near-sine for the heavyweight), with a fixed gate shape per brief for B–G (A keeps the production gate) and a penalty on 250–1000 Hz energy: every architecture gets the same brief, and the differences between candidates are what each architecture does when it tries to meet it. **[H]** this makes the phrase candidates closer to each other than each architecture's free character would be; a second round with free design per architecture is a next step.

**Level matching.** For every comparison file: each variant is scaled by one gain so that the active RMS (samples above −40 dB re the variant's own peak) equals the reference stem's active RMS (phrases: the geometric mean of the seven variants' active RMS values, no reference exists). Gains and matched peaks are in `measurements/level_matching.json` (e.g. Truth Protocol 2: A −0.4, B +1.6, C −1.3, D +6.6, E −4.1, F −3.5, G −3.0 dB; matched peaks at most −1.3 dBFS; for Warming gains reach −15.5 dB because the stem itself is quiet). No limiter and no per-variant peak normalisation: if the highest peak in a file (including the drums mix) exceeds −1 dBFS, **one** common trim is applied to every section of that file (Truth 0.95 and phrases 1, 3, 4: 0.74, 0.58, 0.93; all others 1.0). Limitation: equal sounding RMS is not equal loudness; spectra differ.
**Raw renders** are preserved as 32-bit float WAV in `individual_renders/` (no gain, peaks can exceed 0 dBFS: unit-amplitude generators have raw peaks between −9 and +7.6 dBFS).

**Blind procedure.** Order of the seven candidates drawn independently for every file with `numpy.random.default_rng(seed)`, seed = 20261219 + 100·reference index + protocol (reference files), 20261219 + 1000 + phrase id (phrases); the reference is always first. File names, WAV metadata and INDEX.txt carry no architecture information; the key is `answer_key/blind_key.json`. Desktop package: `RawDub Blind Listening/` (Protocol 2, bass only: five reference files, five phrase files, INDEX.txt). The Protocol 1 and with-drums blind files are in `architecture_comparison/blind/`.

## 4. Results: reconstruction of the five references
Objective value (dB, lower = closer under the criterion of section 2; differences below about 1 dB should not be read as differences, the optimiser variance is unknown).

| Protocol 2 | A | B | C | D | E | F | G |
|---|---|---|---|---|---|---|---|
| Truth Dub | 6.3 | 5.0 | 12.4 | 5.6 | 6.4 | 5.5 | 5.5 |
| Dub Warming | 7.5 | 7.4 | 8.6 | 5.6 | 7.5 | 5.1 | 5.6 |
| Higher Heights | 5.7 | 4.4 | 6.1 | 4.3 | 4.1 | 3.8 | 3.7 |
| Kitachi | 5.2 | 4.9 | 8.7 | 7.1 | 6.8 | 4.4 | 4.6 |
| High Rise | 7.3 | 6.8 | 10.3 | 8.3 | 6.0 | 6.9 | 6.8 |
| mean | 6.4 | 5.7 | 9.2 | 6.2 | 6.2 | 5.1 | 5.2 |

| Protocol 1 (common envelope) | A | B | C | D | E | F | G |
|---|---|---|---|---|---|---|---|
| Truth Dub | 6.5 | 5.5 | 12.4 | 6.2 | 6.4 | 5.5 | 5.6 |
| Dub Warming | 7.4 | 6.2 | 8.5 | 5.3 | 6.2 | 5.4 | 4.3 |
| Higher Heights | 6.2 | 4.2 | 6.3 | 4.2 | 4.2 | 4.3 | 4.1 |
| Kitachi | 5.3 | 5.0 | 8.9 | 5.3 | 7.1 | 5.0 | 5.2 |
| High Rise | 7.1 | 6.8 | 10.3 | 7.1 | 6.0 | 6.9 | 6.4 |
| mean | 6.5 | 5.5 | 9.3 | 5.6 | 6.0 | 5.4 | 5.1 |

Observations **[D]**:
* **The 250–1000 Hz band error is now small in all fits** (|error| ≤ 5 dB, mostly ≤ 3 dB; `up_rel_db` in `objective_summary.json`), except Dub Warming: the reference stem's band is −44 dB re 25–65 Hz (−67 dB absolute, close to the stem's noise floor), and every architecture sits +4…+9 dB above it (F: −38.8 vs −44.3). At that level the difference is probably inaudible; it is reported, not hidden.
* **C (triangle/square) cannot produce the even-harmonic ladders** of Truth (H2 −3.9 dB re H1), Kitachi, High Rise: its ladder error is 20–28 dB there. This is structural (H2 ≤ −77 dB at every pitch), not a fitting failure. For the near-sine references (Heights, Warming) it is within ~1–3 dB of the others.
* **The ladder error of F and G is the lowest in 4 of 5 references**: they place each harmonic independently of the others, which is what the ladder criterion measures; this is partly a property of the objective **[H]**.
* **E (PM)**: the fit selects √2 in every reference and every phrase, with a short (10 ms) index burst and a very low sustained index, i.e. near-sine sustain with an inharmonic digital onset. The harmonic ratios 1, 2, 3 score worse (Truth 8.6 vs 6.4; High Rise 10.8 vs 6.0; ladder error 17–28 dB) because the Bessel-weighted sideband series cannot reproduce the targets' ladders. A harmonic-only E is provided in `identified/*_extra_E_vs_E_harmonic.wav` so that both sound regimes can be judged. The objective cannot see inharmonic partials except through the third-octave spectrum **[D]**, so the selected √2 solution may sound different from what the number suggests.
* **A versus B**: B improves the objective by 0.1–1.3 dB (mean 0.7) in Protocol 2 and 0.3–2.0 dB (mean 1.0) in Protocol 1; A's fits push Weight, Grit and Metal to the extremes in several references (8 of 30 parameter values at a bound).
* Parameters at a bound of the search box: A 8/30, B 7/55, C 20/40, D 17/50, E 8/30, F 7/40, G 12/50. C and D fits are the most bound-limited (cutoff at 60 Hz or 3 kHz, key tracking at 1.0): their spaces may be too narrow, so their scores are upper bounds on what they can do **[D]**.
* Selected fits are in `measurements/fits/<key>.json`.

**Phrase fits (sound brief, objective dB):** deep foundation A 6.1, B 2.5, C 12.4, D 1.1, E 4.4, F 0.5, G 0.8; mechanical roots A 3.5, B 1.9, C 13.2, D 4.1, E 3.8, F 2.6, G 2.3; elastic legato A 6.8, B 3.6, C 18.2, D 2.6, E 4.6, F 1.9, G 7.6; octave dialogue A 8.1, B 5.0, C 16.1, D 3.8, E 7.1, F 5.6, G 4.4; heavyweight A 6.6, B 2.9, C 13.9, D 2.0, E 4.9, F 1.2, G 1.5. (A uses the production gate, B–G the brief's gate; the brief is the same for all.)

## 5. Fundamental behaviour and compensation
Fitted parameters of the deep-foundation phrase, notes at B0, E1, F1, G1, A1, C2, E2, G2, natural fundamental (lock 0) against the same Sub Lock construction applied to every architecture (lock 1, target compensating the 25 Hz high-pass).

| | A | B | C | D | E | F | G |
|---|---|---|---|---|---|---|---|
| H1 spread over the 8 pitches, natural / locked (dB) | 0.8 / 0.0 | 9.9 / 2.7 | 0.7 / 0.0 | 0.8 / 0.0 | 0.8 / 0.0 | 0.7 / 0.0 | 0.7 / 0.0 |
| Level change when the brightness control moves 4× (F1), natural / locked: H1 | 4.6 / 0.0 | 11.7 / 0.0 | 11.2 / 0.0 | 3.9 / 0.0 | 0.1 / 0.0 | 0.0 / 0.0 | 0.6 / 0.0 |
| same, RMS | 10.5 / 1.6 | 9.7 / 0.1 | 11.4 / 0.2 | 4.3 / 0.2 | 0.1 / 0.0 | 0.1 / 0.1 | 0.6 / 0.1 |
| Worst crest factor (dB), natural / locked | 18.5 / 9.6 | 10.0 / 4.1 | 7.3 / 7.1 | 6.3 / 5.4 | 6.5 / 11.1 | 4.1 / 6.7 | 5.4 / 7.2 |
| Sub-20 Hz energy re 20–400 Hz (worst, dB), natural / locked | −32.0 / −50.7 | −17.5 / −48.3 | −56.5 / −56.7 | −56.7 / −56.8 | −56.7 / −56.7 | −56.7 / −56.8 | −56.7 / −56.7 |
| Discontinuity at a same-pitch retrigger (natural) | 0.62 | 0.10 | 0.99 | 0.45 | 0.20 | 0.98 | 0.63 |
| Discontinuity at a legato fifth, Glide 0: natural / locked | 0.43 / 0.44 | 0.90 / 0.90 | 1.3 / 87.8 | 1.3 / 43.0 | 1.0 / 55.7 | 1.3 / 65.4 | 1.0 / 72.2 |
(discontinuity = largest sample-to-sample step within ±3 ms of the event divided by the steady-state maximum step; it depends on the waveform, which is why A's dirty fitted waveform gives 0.43 where the earlier clean-timbre measurement gave 19.6.)

Findings **[D]**:
1. For C–G the natural fundamental is already almost pitch-independent (0.7–0.8 dB over B0–G2), because every generator emits the fundamental at constant amplitude; the lock adds little for pitch. Its effect is on **timbre moves**: in the subtractive architectures a 4× cutoff change moves H1 by 4–11 dB naturally and by 0.0 with the lock, in E, F and G the fundamental is nearly independent of the brightness control by construction (0.0–0.6 dB), so compensation is largely redundant there.
2. **Applying the lock to C–G creates a discontinuity at legato jumps with Glide 0** (43–88 vs 1.0–1.3 natural), the same defect the previous study found in Bass V2, so it is generic to the lock construction rather than specific to the shaper.
3. Locked, headroom changes: crest factor of E, F, G rises by 2–5 dB because the lock adds a correction sine to an already-correct fundamental; for A and B it falls.
4. No candidate has meaningful infrasonic energy except A and B when unlocked (−32 and −17.5 dB re the 20–400 Hz band, caused by the fitted dirty shaper settings without the lock's compensation). All others are at −56.7 dB with the common 25 Hz high-pass.
5. Retrigger discontinuities are ≤ 1.0 for all architectures at the same pitch (8 ms choke).
6. **[H]** For C–G a lock is not needed for stability; it would be a design choice for level-neutral timbre sweeps (finding 1), not for sub stability.

## 6. Aliasing (measured, Sheet OSC-BANDLIMIT-001)
Worst-case bright settings (cutoff 3 kHz, resonance 0.6, saw, narrow pulse; PM index 8 and ratio 2.76; all partials at −3 dB), notes B0, F1, G2. Residual of the 8× render against the 16× render, in-band 20 Hz–20 kHz, dB re the 16× RMS (it measures alias plus residual filter differences, not alias alone):
C −56.6/−55.6/−51.5, D −54.9/−54.0/−49.8, G −60.2/−59.6/−55.2, **E −47.9/−46.9/−42.6**, F −127/−120/−99 (B0/F1/G2). At 1× the same values are −26…−41 dB (C/D/G), so the oversampling is needed; for E at extreme index even 8× leaves −43 dB at G2 against a reference that itself is 16×. Final renders use 16×. At the fitted (moderate) settings the residuals are smaller. No DPW/BLEP was tried. F is bandlimited by construction (8 partials ≤ 800 Hz).

## 7. Diversity of clean sounds reachable (random sampling, not fitted)
Random parameter sets (envelope excluded; E ratio drawn from the six; B with the register mechanisms neutral) rendered on F1; counted until 60 "clean" settings (250–1000 Hz ≤ −25 dB re 25–100 Hz) were found or 1200 tries. Cells = occupied 6 dB × 6 dB bins of (H2, H3) re H1, of 121.

| | A | B | C | D | E | F | G |
|---|---|---|---|---|---|---|---|
| clean fraction of random settings | 4 % | 4 % | 47 % | 34 % | 22 % | 91 % | 97 % |
| (H2, H3) cells reached | 15 (of 48 clean) | 16 (of 45) | 10 | 35 | 23 | 39 | 22 |
| H2 range among clean settings (dB re H1) | −60…−9 | −60…−11 | −60 | −39…+14 | −60…+26 | −60…−9 | −60…−22 |
This is a measure of **how much of the (H2, H3) plane an architecture can reach with clean settings**, not of musical value; V2 is designed so that its interesting region is dirty/industrial (clean fraction 4 %), which random sampling penalises. D reaches the largest H2 (up to +14 dB re H1, a thump family), E the widest range including a fundamental weaker than its harmonics.

## 8. Cost and controls
Measured prototype cost (8× oversampling, double precision control, one thread, wall time per audio second including process start and file IO, so only relative): A 0.009, B 0.008, C 0.025, D 0.025, E 0.026, F 0.033, G 0.026 s/s: **prototype figures are dominated by startup and IO and do not rank production cost.** Derived estimate for production (not profiled; assumptions: single voice, 44.1 kHz): C/D ≈ 8×(3 + 2×14) flops at 8× plus ≈150 MACs of halfband decimation plus one `tan`: ~0.4 kflop per sample; G ≈ 0.5 kflop (adds a 2nd-order filter and a sine); E ≈ 2 sines per oversampled sample: ~0.3–0.6 kflop at 4×; F ≈ 8 table sines at 1× without any oversampling: ~0.2 kflop; A/B: the existing shaper at 8× with the lock and high-pass (production figures in the earlier audits). All are of the order of 10–30 Mflop/s per voice: negligible on a desktop; a Ksoloti adaptation, which is not a constraint, would favour F, E at low oversampling and C/D with one oversampled filter. Numbers of fitted controls: A 6, B 9 (+2 envelope), C 6, D 8, E 4 + ratio, F 6 (14 if each partial is free), G 8 (+2 envelope). DRAW compatibility **[H]**: every control above is a smooth scalar and can be drawn; F's tilt, G's layer level, E's index and the subtractive cutoffs map naturally onto a per-note timbre curve.

## 9. Assessment matrix (what was measured; musical judgement pending the blind review)
| Criterion | Measured basis | Open |
|---|---|---|
| Musical diversity | sections 4, 7: reachable (H2, H3) region and clean fraction; C is structurally odd-harmonic only; D and E reach strong even harmonics; A/B reach it through dirty settings | everything audible: character, "life", appeal |
| Depth and physical weight | fundamental amplitude, sub-20 Hz content, headroom (section 5): equal for all at the same RMS | perceived weight at equal RMS is not equal loudness |
| Clean harmonic richness | ladder errors and clean fractions (4, 7): F, G, D, E reach clean ladders; C only odd | |
| Attack and articulation | onset shape term of the objective; discontinuities (section 5) | transients are not listened to |
| Sustained notes | amplitude trajectory term; sustain drift previously 0.12 dB (V2); the others hold the sub constant by construction | |
| Behaviour across registers | key-tracked parameters selected in the fits (ktrack 0.12–1.0 for C, D, G; idxKT up to the bound 1.2 for E; ro_k) and phrase 4 | |
| Simple parameter movements | brightness sweep (section 5): E, F, G keep H1 nearly fixed, C, D, A, B move level with brightness unless locked | |
| Stability and headroom | section 5, 6 | |
| Aliasing and infrasonic energy | section 6; section 5 item 4 | |
| Computational cost | section 8 | profiling |
| Number of controls | section 8 | |
| Real-time and DRAW suitability | section 8 | |
**Does one architecture cover the essential territory?** The measurements alone do not answer this: the single-architecture coverage question (can one generator span near-sine, even-rich thump and H3-led ladders) depends on listening. What the numbers do show is a division of structural capabilities: sine-plus-partials (F, G, and E at low index) reach the near-sine references; even-rich and H3-led ladders need independent control of individual harmonics (F, G), asymmetric waveforms (D) or shaping (A, B); C cannot make even harmonics. **Overlap [D]:** F and G fit the same references to within about 0.5 dB with similar parameter values (tilt 2–27 dB/oct, layer level −1…−12 dB), i.e. they overlap strongly; E at low index and C on near-sine references reduce to a filtered sine and overlap with both. No architecture is declared the winner; complementary combinations are a question for the blind verdicts.

## 10. Limitations
* **Nothing here has been listened to by me.** All sound judgements are yours; the objective measures spectra, ladders and envelopes only.
* The objective is mine **[X]**; its weights were not tuned against listening; the run-to-run variance of the optimiser was not measured, so differences under about 1 dB are unreliable; several fits are bound-limited (section 4).
* Stems come from Demucs: above ~150 Hz the stem drops content (Kitachi) and below 100 Hz stem and mix agree; the objective weights stem-unreliable harmonics at 0.3 but still compares with a stem, not with the instrument that played it.
* One 8 s window per reference (sections with different bass timbres in High Rise are not covered); the fits are phrase-level (6–11 parameters), not per-note.
* The phrase sounds are fitted to measured reference families, which narrows the difference between architectures (section 3). The free-character design round was not done.
* Level matching equalises the sounding RMS, not loudness; a few comparisons (Warming) involve gains of −15 dB.
* Prototype C/D filters have no drive or saturation (clean by design); real subtractive bass instruments often rely on filter nonlinearity (FILT-ZDF-002 was not built).
* Not built: feedback PM, wavetable/waveshaping, physical models, DPW/BLEP oscillators; no additional architecture was proposed because the reference analysis gave no compelling case beyond the seven.
* The lab renderer for C–G was validated by tests of alias, lock behaviour and level, not against a hardware reference. A and B use the engine-validated lab.
* The cost figures are not profiling.

## 11. Next steps (nothing started)
1. Blind verdicts, then open the key and compare with section 4 to see where the objective and the ear disagree.
2. Free-character phrase design per architecture, guided by what you liked.
3. If a hybrid is indicated: measure the overlap/complement of the two preferred architectures on the references (the sub from one, the harmonic layer from the other).
4. Repeat-fit variance and a wider parameter box for C and D; DPW or BLEP in D if the subtractive family is retained.
5. Only then: a production architecture proposal, with interface, DRAW and cost.

## 12. Files
`~/Music/RawDub Analysis/bass_v2/architecture_comparison/`: `blind/` (Protocol 1 and 2 blind files, with and without drums, phrases), `identified/` (comparison WAVs per reference and protocol, the phrases, the E-harmonic extras), `with_drums/` (same reference drum stem under every version), `individual_renders/` (raw float and matched per architecture), `original_phrases/`, `plots/` (`ltas_protocol2.png`, `objective_matrix.png`, `fundamental_and_diversity.png`), `measurements/` (`fits/`, `level_matching.json`, `alias.json`, `fundamental_and_articulation.json`, `diversity.json`, `objective_summary.json`, `truth_diagnosis.json`), `answer_key/`. Desktop: `RawDub Blind Listening/` (ten WAVs and INDEX.txt, no identities).
