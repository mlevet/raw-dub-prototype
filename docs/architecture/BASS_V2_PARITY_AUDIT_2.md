# Bass V2 parity audit, part 2 (2026-12-19)

Follows `BASS_V2_PARITY_AUDIT.md`. Listening material: `~/Music/RawDub Analysis/bass_v2/Parity/` (`listen2/`, `sweeps/listen/`, `gallery/`, `sweeps/proj/`, plots in `sweeps/plots/`).
Gain is unchanged (production stays 1.8-2.3 dB under the raw experiment files); every timbre comparison is level-matched.

## 1. Focus = 1 (explained, not a bug)
At Focus 1 the VPS parameter is v = 5.5. There the warped phase makes the even harmonics of the shaped waveform (nearly) cancel: the model has H2/H5/H7 at -80/-75/-70 dB re H1, the engine at -46/-64/-34 dB, and f = 0.98 (model) already shows -28 dB. The bite itself (H8 to H12 at -12/-6/-3/-6/-12 dB) agrees within 1 dB between engine and model. So the large "ladder difference" was the float32 chain (fast sine/tanh approximations, 8x polyphase) leaving a residue at a knife-edge null; the normaliser I used (60-150 Hz band) sat on that null too, which exaggerated the band shape. Scored with the harmonics above -45 dB: 2.0 dB RMS at Focus 1.0, 1.2 / 2.6 / 1.5 / 1.8 dB at 0.8 / 0.9 / 0.95 / 0.98 (the bite region is hypersensitive to f there, a property of the experiment too). No code change.

## 2. Accent ranges restored (BassVoice.h/.cpp)
Amount 1.0 now pushes Metal +0.50 (experiment G5; G3 = +0.45 = amount 0.9), Fold +0.12/0.9 (G3 at amount 0.9 = +0.12), Focus +0.25 (G4). Before: 0.25 / 0.08 / 0.20.

## 3. Grit accent, prototyped on the existing controls
Rule: Grit +0.25 on every Accent step, scaled `min(1, 16 * max(AccentMetalFold, AccentFocus))`, same AccentDecay. The first 6% of either amount therefore opens Grit alone (the experiment's G1: Round uses AccentFocus 0.06 with a Focus push of 0.015, inaudible), and Metal/Fold/Focus join as the amounts rise. Measured against the experiment (mean band-shape difference per accent note, dB, floor excluded): G1 0.75 (before, with a hand-drawn Grit curve: 0.67), G3 0.80 (before 2.73), G4 0.39 (0.64), G6 0.58 (1.04), C5 0.83, C6 0.49 (0.57), C7 0.52 (0.88). Normal notes 0.4-1.8 dB (the C5 1.8 is the HF floor of part 1). No new slider.

## 4. Shared AccentDecay: enough, on this evidence
Experiment time constants: Grit 100, Metal 120, Fold 150, Focus 150 ms. One shared value, accent-note timbre distance (dB): G3 90/120/150/200 ms: 1.68 / **0.80** / 1.65 / 2.83; G4: 0.92 / **0.39** / 0.96 / 3.44; G1 (Grit only) 60/100/150/200: **0.44** / 0.75 / 1.30 / 1.71. The best shared value is 120 ms for G3/G4 and about 100 for Grit-only, with residual error at the level of ordinary note-to-note variation (0.4-0.8 dB). Independent decays are not necessary for these sounds; the presets store 120/100. Listening: `listen2/decay__*__A_experiment__then_shared_*ms.wav`. Not covered: the E7 G5 Instability push (+0.15, 80 ms) has no control at all; if G5 matters musically that, not the decay split, is the missing piece.

## 5. Presets and demonstration phrases
`InstrumentPreset.h`: Round = G1, Snap = G3, Bite = G4, Hint = G6, Rust = C5, Rattle = C6, Wreck = C7, plus Edge (G6 with the G3 accent), Heavy, Glide. Slider values are the inverse tapers to 4 decimals (the slider shows two). Gallery presets set Length 400 ms, AccentDecay 100-120, Accent amounts as in section 3.
`examples/bass_gallery/G1_Round.json ... C7_Wreck.json`: the 12-note Babylon phrase on the 16th grid (74.47 BPM, 64 steps, accents, per-step Decay scales), made by loading the preset only. Preset-only renders vs the experiment: `listen2/<case>_<Preset>__A_experiment__B_before__C_preset__{matched,raw}.wav` (before = the engine with the old accent semantics plus a hand-drawn Grit curve). `RawDubDemo` regenerates the existing demos exactly as before (it resets the new accent fields after applying Round/Heavy/Glide).

## 6. GUI slider mappings, resolution, DRAW (audit, no change)
* All Bass sliders are plain linear sliders, step 0.01 for the normalised ones (101 positions), the taper is applied after the slider (BassV2Mapping.h); DRAW curves store the same normalised value (linear in slider space), interpolated linearly between at most 16 points and read per 32-sample tick.
* Audible change per two slider steps (RMS over the 40-harmonic ladder, held note): Fold 0.5-0.9 dB for u < 0.55, then 1-4 dB to 0.9, **6.7 / 8.7 / 13.3 dB** per 0.02 above 0.9. Focus 0.2-0.4 dB below u 0.3, 0.8-1.4 dB to 0.5, then 2-9 dB per step with large jumps (the "non-monotone" region), 13-20 dB at the very top. Metal 0.4-0.7 dB up to u 0.5, 1-3 dB above. Grit 0.4-2 dB (peak 3.6 dB at u 0.85-0.95). Instability 0.7 dB (flat). Weight 0.5-4 dB (irregular above 0.45).
  So: Fold and Focus put most of their audible travel in the last 5-10% of the slider and are coarse there (a step is 6-13 dB), while the first half of the slider is fine but nearly static.
* Internal value reached by the slider: Fold u 0.25/0.5/0.75/0.9/0.95/1.0 = depth 0.046/0.096/0.17/0.30/0.43/1.00; Focus 0.033/0.047/0.18/0.44/0.54/1.00. Half of the slider covers 10% (Fold) and 5% (Focus) of the experimental range.
* In the GUI, moving a slider on a row that has a DRAW curve **deletes the curve** and sets the base value (`EditController::setRowValue`); at engine level the curve beats the knob (test: a hand move of Grit 0.1 -> 0.9 with a flat or a ramp curve present changes nothing: output identical, max difference 0.0). Without a curve a held note follows the slider (HF/LF -144 dB -> -48 dB after the move).

## 7. Continuous sweeps (E6 L3_B0_grit_sweep, L3b_C2_fold_sweep, L4a_B0_focus_VPS_full)
Experiment = the corr segment (re-rendered with e6_lib exactly as e6_listen: correlation with the published WAV 1.0000 / 0.9997 / 0.99998; the 4x shaper, 6 s, 20 ms/200 ms envelope, 0.5/A gain). Pitches reached through the sequencer: B0 = Tune 43.65 with -6 semitones (30.866 Hz), C2 = +7 semitones (65.41), note held 6.17 s (Length 4000 with the 1.54x step scale; Length tops out at 4 s per slider but the per-step Decay scale reaches 16 s). Comparison window 0.3-5.6 s, harmonics within 70 dB of the loudest, level-matched. `harm |d|` is the mean absolute harmonic level difference over time.

| method | Grit | Fold | Focus |
|---|---|---|---|
| M1 production voice DSP, experiment's internal trajectory (no UI, envelope, mix, master) | 0.0 dB | 0.0 | 0.0 |
| M2 engine, slider moved linearly in UI space (stores every block) | 0.8 | **22.6** | **18.2** |
| M3 engine, 2-point DRAW ramp 0 -> 1 | 0.9 | **22.5** | **18.3** |
| M3b engine, 16-point DRAW curve fitted to the experiment's trajectory (inverse taper) | 0.9 | 1.0 | 2.3 |
| M4 hand-speed drag (0.01 steps at 60 Hz) | 0.8 | **22.6** | **18.0** |

Trajectory correlation (per-harmonic level over time, H1-H20): Fold M2/M3/M4 = -0.03 and Focus 0.34 (M3b 0.98 / 0.93; Grit 0.9-1.0). Spectral centroid range (octaves): experiment 2.4 (Fold) / 2.1 (Focus); linear slider 1.7 / 1.4; M3b 2.6 / 2.3. Fundamental: H1 level stable within 0.02 dB (Grit), 0.04-0.06 (Fold), 0.25-0.27 dB (Focus under the slider path vs 0.09 in the experiment), fundamental frequency within 0.3 cents of the experiment's in every case, std 0-1.4 cents.
Findings:
1. **DSP: no discrepancy.** With the same internal trajectory the production voice reproduces the experiment to within 0.0 dB over time, harmonics, bands, centroid, H1 and f1 (the sweep is exactly the experiment's; the 8x vs 4x shaper and the fixed-point/float details are inaudible here).
2. **The Grit sweep is fully reproduced by the slider** (Grit slider = g): 0.8-0.9 dB, the 3-5 dB mid-band differences are floor-level (-60 dB and below).
3. **Fold and Focus sweeps are not reproducible by moving the slider or a straight DRAW ramp.** The range is preserved at the ends (u = 1 gives depth 1.0), but the path is not: the taper compresses the experiment's gradual evolution into the top of the slider (Fold depth 0.10 at the middle, 1.0 at the end). The listener hears nothing for the first half and a violent change at the end; the harmonic evolution has no correlation with the experiment. This is a **mapping** discrepancy, not DSP.
4. A hand-drawn curve can reproduce them (M3b, 16 points, internal error 0.014 Fold / 0.04 Focus max), but nobody can discover that by feel: it needs the inverse taper. This is the lost territory for "continuous timbral transformation".
5. **Manual stepping adds a zipper residue.** Inharmonic energy during the Grit sweep (re total): experiment/DRAW -89..-61 dB; knob stores per block -63..-60; 0.01 steps at 60 Hz **-56..-52 dB**, i.e. 25 dB (early) to 9 dB (late) above the automation. The knob path has no smoothing beyond the linear interpolation between 32-sample ticks, so each 0.01 step is an audible little jump (listen to M4 vs M3 in the A/B file). Proposed, not done: a short parameter smoother on the Bass knobs (not on the lanes).
6. Controls do update during held notes (section 6); a DRAW curve overrides hand moves at engine level, and in the GUI a hand move deletes the curve.
7. Level: matched-gain offsets +1.9 (Grit) to +2.5/+3.7 dB (Fold/Focus linear) are the known gain staging, the larger Focus value being the different spectrum.

Files: `sweeps/listen/<experiment>__A_experiment__then_M1_M2_M3_M3b_M4__matched.wav` (experiment, then M1, M2, M3, M3b, M4, 0.7 s apart, 200 ms fade out added to the productions), plots `sweeps/plots/<experiment>.png` (centroid, H1, 1-3 kHz over time), playable projects `sweeps/proj/<experiment>__{M3_draw_ramp,M3b_draw_fit16,manual_start}.json` (M2/M4 are hand moves: open `manual_start` and drag the slider; M2/M4 projects hold only the start state).

## Decisions needed before any change
1. Fold/Focus taper vs continuous musical use: either a re-shaped (flatter at the top, steadier per step) mapping or a "sweep-friendly" second curve; one design question: should equal slider travel be equal harmonic change (as the experiments' linear sweeps were)? The current taper was fitted on "bite", not on the harmonic ladder.
2. Knob smoothing for steps (item 5).
3. Whether a slider move should delete a DRAW curve (current) or be offset on top of it.
4. Instability accent push (G5) as a new accent control or not.
