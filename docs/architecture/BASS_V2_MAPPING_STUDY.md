# Bass V2 Fold/Focus mapping study (2026-12-19)

**Status (2026-12-19, later): mapping B applied and the scaffolding removed - see "Applied" at the end.** Everything below up to there is the study as it stood, with the scaffolding then in place.

Status then: **investigation scaffolding, shipped behaviour unchanged** (mapping A, no smoothing are the defaults; `Tools/check.sh` all PASS, no golden or baseline touched).
Scaffolding to remove once a mapping is chosen: `BassV2Mapping.h` (`mappingSet()`, `knobSmoothMs()`, `depthMapped`, `foldSlider/focusSlider`), `BassV2TablesAlt.h`, the smoother in `AudioEngine::evaluateLanes` and `BassVoice::contKnob`.
Switches (environment variables, read once): `RAWDUB_BASS_MAPPING=A|B|C`, `RAWDUB_BASS_SMOOTH_MS=<ms>`. Launchers: `~/Music/RawDub Analysis/bass_v2/Parity/mapping_study/launch_mapping{A,B,C}_smooth{0,5}ms.command`.

## The three mappings (slider u 0..1 -> internal depth)
* **A** shipped taper (bite-based). Fold u .25/.5/.75/.9/.95 -> .046/.096/.17/.30/.43; Focus -> .033/.047/.18/.44/.54.
* **B** depth = u. The experiments' own axis (L3b/L4a sweeps are linear in depth).
* **C** slider travel proportional to the cumulative audible change along the depth axis: energy-weighted RMS over the 40-harmonic ladder (dB re H1, floor -70 dB), averaged over three bases (43.65 Hz g .4, 65.41 Hz g .8, 98 Hz b .2), 129 knots (`Tools/analysis/parity_mapping_c.py`). Fold u .25/.5/.75/.9 -> .32/.56/.78/.91 (mildly front-loaded); Focus .27/.50/.74/.89 (almost B). A first attempt with an unweighted ladder metric over-counted the -60 dB harmonics (it gave Fold .38/.61/.81/.92 and a more distorted Focus) and was discarded; kept in `mapping_c_unweighted.json`.
Full synthesis range kept by all three (0 and 1 map to depth 0 and 1; Fold/Focus depths themselves, mixes and the VPS v = .5 + 5f are untouched).

## Audible change per 0.01 slider step (energy-weighted dB; model, two bases)
| | A median / p90 / max | B | C |
|---|---|---|---|
| Fold | 0.18 / 0.88 / **8.4** | 0.88 / 1.17 / 1.3 | 0.86 / 1.00 / 1.2 |
| Focus | 0.11 / 2.39 / **11.3** | 0.98 / 1.65 / 2.3 | 0.97 / 1.24 / 2.1 |
A: by tenth of travel Fold 0.03 0.03 0.05 0.09 0.15 0.21 0.27 0.49 0.57 **3.97**; Focus 0.09 0.05 0.06 0.07 0.11 0.80 0.88 0.91 0.99 **4.19** (the first half of the slider is nearly inert, the last tenth does the work). B: 0.4 (first tenth) then 0.8-1.1 everywhere. C: 0.8-0.9 everywhere (Focus 0.94-1.1). So **B is already almost perceptually uniform**; C is B with a slightly stronger start for Fold and shaved edges. Centroid movement per step (octaves, median): A .017/.004, B .030/.015, C .026/.016.
About 1 dB per 0.01 step is itself coarse for a hand on a control (the harmonic ladder reacts strongly to depth): 0.002 gives about 0.2 dB.

## Sweeps through the real engine (slider dragged linearly 0 -> 1 over 6 s, level-matched, vs the experiment's corr segment)
| | harmonic evolution error (mean abs dB) | per-harmonic trajectory correlation | centroid range (octaves; experiment 2.4 Fold / 2.1 Focus) |
|---|---|---|---|
| Fold A | 22.6 | -0.03 | 1.7 |
| Fold B | **0.8** | 0.99 | 2.5 |
| Fold C | 5.8 | -0.02 | 1.9 |
| Focus A | 18.2 | 0.34 | 1.4 |
| Focus B | **1.1** | 0.98 | 2.1 |
| Focus C | 2.1 | 0.94 | 2.1 |
B reproduces the experimental sweeps with the slider (the experiment IS linear in depth, including its nonlinear sonic behaviour); C is a different, more even-per-step path that departs from them (Fold clearly, Focus slightly). Gallery: all seven presets render **bit-identical** (max difference 0.0000) under A, B and C, because presets are written as depths and converted through the active mapping (`foldSlider/focusSlider`); slider values for B are the depths themselves (Hint Fold .04, Focus .06; Rust/Rattle Fold .198; Wreck Fold .466); for C they are read off `mapping_c.json`; either way they are computed at load, nothing stored.

## Slider resolution and smoothing (Grit drag, 0.01 steps at 60 Hz; inharmonic residue re total, dB; experiment -72.6, DRAW ramp about -75)
| slider step \ smoothing | 0 | 1 ms | 2 ms | 5 ms | 10 ms | 20 ms |
|---|---|---|---|---|---|---|
| 0.01 | -60.0 | -61.0 | -61.9 | -63.4 | -65.3 | -67.8 |
| 0.005 | -63.4 | -64.4 | -65.3 | -66.8 | -68.3 | -70.0 |
| 0.002 | -65.1 | -66.2 | -67.3 | -69.1 | -70.3 | -71.4 |
| 0.001 | -65.3 | -66.5 | -67.6 | -69.6 | -70.9 | -71.8 |
* Smoothing has to act where the live knob enters while the transport plays: the control-grid lane (`evaluateLanes`), applied **only to lanes that follow the knob**, Bass only. `BassVoice::contKnob` covers the stopped-transport path.
* 1 / 2 / 5 ms buy 1.0 / 1.9 / 3.4 dB; step size buys more (0.01 -> 0.002: 5.1 dB). 0.002 with 5 ms gets within 3.5 dB of the experiment; neither alone does.
* **Programmed DRAW transitions are untouched**: a Grit curve jumping 0.1 -> 0.9 in 3 ms renders bit-identical (max difference 0.0) with smoothing at 1, 5 and 20 ms. A hand jump is smoothed (max change 0.13 / 0.17 re a unit signal at 1 / 5 ms).
* A slider that is moved on a row with a curve still deletes the curve (unchanged by decision).

## Files
`mapping_study/listen/`: `L3b_C2_fold_sweep__A_experiment__then_mapping_A_B_C_slider_sweep__matched.wav` (experiment, then A, B, C; same for Focus `L4a_...`), `..._hand_0.01_steps__matched.wav` (same drag as 0.01 steps at 60 Hz), `..._mappingB_hand_drag__...step0.01_smooth0ms__...` (0.01/0.002 steps x 0/5 ms), and the Grit version (six step/smoothing combinations). Playable projects: `proj/gallery_{A,B,C}/<Preset>.json` (the same sounds under each mapping), `proj/sweeps/*manual_start.json` (held note, drag the slider yourself) and `*M3_draw_ramp.json` (a straight DRAW ramp 0 -> 1: violent at the end under A, the experiment under B). Launch the matching `.command`, then File > Open. Step size 0.001-0.002 is a one-line change per slider (`MainComponent.cpp` specs) and was not applied.

## Recommendation (not applied)
B for Fold and Focus (slider = depth, nothing to remember, reproduces every experimental sweep, per-step change nearly uniform), Fold/Focus/Grit slider step 0.002 (display three decimals), knob smoothing 5 ms on Bass knob lanes only. C only if you prefer a slightly stronger start on Fold; its gain over B is small and it moves away from the experimental sweeps.

## Applied (mapping B, 0.002 steps, 5 ms smoothing)
* `BassV2Mapping.h`: `foldDepth(u) = focusDepth(u) = clamp(u)`; `kKnobSmoothMs = 5`. The Fold/Focus tapers, `BassV2TablesAlt.h`, the environment switches and the depth-conversion helpers are gone (the retired tapers: `Tools/analysis/legacy_fold_focus_tapers.json`). Presets store the depths directly (Hint Fold .04 Focus .06, Rust/Rattle Fold .198, Wreck Fold .466): the seven gallery renders are identical to the mapping-A renders (max difference 0 for five, 4e-6 for Hint and Wreck, float rounding of the preset values).
* Smoothing: one-pole 5 ms on the **live knob** only. While the transport plays that is the control-grid lane when it follows the knob (`AudioEngine::evaluateLanes`, Bass lanes); with the transport stopped, `BassVoice::contKnob`. Lanes that follow a DRAW curve, a section override or a programmed accent are not smoothed (test `testBassKnobSmoothing`: a hand jump and a 2 ms DRAW step of Grit 0.1 -> 0.9 differ right after the edge, converge to 0.17% of peak after 100 ms; an unmoved knob is bit-identical). The accent push is added in the voice after the lane value, untouched.
* GUI: Grit, Fold and Focus sliders step 0.002 (JUCE shows three decimals; double click on the value box types an exact value, quantised to 0.002); Shift while dragging switches to the velocity-based fine mode. Delay Send and the other rows keep 0.01. Slider-erases-automation unchanged.
* Old projects: Fold/Focus values saved under the old taper now mean depth; the shipped demos have Fold = Focus = 0, so they and all goldens are unchanged (`Tools/check.sh`: all PASS, no baseline modified).

## The three experiments through the production instrument with simple linear gestures (level-matched, vs the E6 corr segment; mean absolute harmonic-level difference over time, trajectory correlation)
| gesture | L3 Grit (B0) | L3b Fold (C2) | L4a Focus (B0) |
|---|---|---|---|
| slider dragged linearly 0 -> 1 (grit .05 -> 1) | 0.8 dB, 0.98 | 0.9 dB, 0.99 | 1.1 dB, 0.98 |
| 2-point DRAW ramp | 0.9 dB, 1.00 | 0.8 dB, 1.00 | 1.1 dB, 0.98 |
| hand speed: 0.002 steps at 60 Hz (5 ms smoothing) | 0.7 dB, 0.98 | 0.9 dB, 0.99 | 1.2 dB, 0.98 |
(before: Fold 22.6, Focus 18.2 dB.) Centroid range 2.5 / 2.1 octaves against 2.4 / 2.1; fundamental within 0.3 cents; the production voice driven with the experiment's internal trajectory is 0.0 dB. Files: `Parity/sweeps/listen/*__A_experiment__then_M1_M2_M3_M3b_M4__matched.wav`, projects `Parity/sweeps/proj/` (the pre-change versions are in `Parity/sweeps_before_mappingB/`).
