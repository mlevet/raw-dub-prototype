# Bass V2: offline experiment findings (B0, E1 to E10)

Written 2026-12-18. Scripts: `Tools/analysis/e1_…` to `e10_run.py` (branch `bass/b0-e1-e2-grit`, local, nothing pushed).
Outputs and listening files: `~/Music/RawDub Analysis/bass_v2/E1 … E10, E9b` (not in the repository).
Labels follow the DSP Integration Sheet rule: **derived** (from a Sheet formula or algebra), **tested** (measured in these
scripts), **pending** (not done). Every number below is a model or analysis measurement; the listening verdicts are the user's.

## 1. Frozen decisions (user, after listening)

| Topic | Decision |
|---|---|
| Core | asymmetric shaped sine `y = tanh(k (x + b))`, DC removed; Weight = b, Grit = k |
| Grit | option A (drive), mapping **M5** (`E2/mapM5.npy`) |
| Focus | **full-range VPS** (`v = 0.5 + 5 f`); TPT retired; the reduced-range VPS was a comparison only |
| Sub Lock | **corr** only (one-cycle causal correlation), 20 Hz high-pass compensation; no hybrid, no quad |
| Oversampling | fixed **8x**, provisional, conditional on an optimised C++ benchmark; no selector, no dynamic switching |
| Controls kept | Weight, Grit, Focus, Fold, Metal (index and ratio), Instability, Settle (bipolar), Speed (provisional), plus Tune, Length, Legato, Glide |
| Musical references | G6 = permanent timbre; G3 = Metal + Fold accent; G4 = VPS accent; short (0.15 s) and long (0.6 s) accents both kept; pattern C's clean start is the preferred starting timbre |
| Interface | no engine selector, no oversampling selector, no visible Sub Lock; old bass engines need no compatibility |

## 2. Results by experiment

**E1 (upper bands, stems of Babylon and Nomadix only).** Normal notes are floor-limited from about H8 and above 300 Hz;
accent notes show real content to about H10 and the 1.2 to 2.4 kHz band. Babylon C2: H2 -26, H3 -18, H4 -31, H5 -30 dB re H1
(the assessment said -23/-26/-35/-44). The group medians still include two fade-out notes (negligible). [tested]

**E2 (Grit A/B/C).** Resting rms error over the stems: A 2.36 dB, B 7.64, C 2.35, C* 2.27. A is the baseline. B is clean at rest only
for kB <= 0.47 and Weight dies. C's top-of-range band collapse is a defect of its path. Mapping M5 gives about 8 dB per 0.1 g
at the steepest audible step (log-k mapping: about 25). Nomadix `err_band` = 0 is a metric blindness (all four targets are ceilings).
The fundamental rises +12.7 dB across Grit before the lock. [tested]

**E3 (Focus).** VPS places H4/H6/H10 at v = 2.5/3.5/5.5 (prominence 17 to 49 dB) but removes H1 (-65 to -118 dB without the lock).
VPS is a cliff near neutral. TPT cannot place a dominant peak and rings under cutoff sweeps. [tested]

**E4 (Settle, Speed).** Inconclusive: tau intervals 20 ms to 1 s. Only Babylon normal pitch is clean (+27 cents, tau about 58 ms).
A fixed tau of 100 ms imitates a 30 ms target to 2.3 dB rms and a 300 ms target to 5.5 dB. User: keep bipolar Settle, keep Speed provisionally.

**E5 (industrial corners).** Inharmonic Metal creates sub-audio partials |n - mR| f0 that a 20 Hz high-pass cannot remove
(sub share -11 to -13 dB at B0, R 1.41). 20 Hz high-pass costs the B0 fundamental -0.70 dB and 57.7 degrees (hence the phase
compensation); 25 Hz costs -1.55 dB and 73. C5 (R 1.41, fold 6) is promising; C6/C7 add Instability. [tested]

**E6 (Sub Lock).** Table lock rejected (residual up to 11 dB). `quad` is exact for harmonic cases (steady 0.000 dB, 0.00 degrees; N=1024
p99 0.010) but Metal-unaware: it fails when the carrier nulls (47 dB at C2, R 1.41, I 2.4). `corr` never exceeds 8.6 dB in the
E6 grid and is within 1 dB of the fundamental at every steady state in the re-measurement (96/96 at B0, E1, C2; long-window line).
Transients: cold start 3 dB off in the first half cycle at C2; legato E1 to C2 1.0 to 1.1 dB and 12 to 16 degrees; per-cycle phase
change 11 to 24 degrees under pitch glides. The lock flattens the Grit-driven fundamental, so loudness moves (+3.5 dB median for VPS,
+4 dB industrial). [tested]

**E7 (DRAW, zipper, alias).** Lanes at the 32-sample grid are clean: only 50 Hz Grit (line -76 dB re output) and 50 Hz VPS (-57 dB)
show a grid line more than 10 dB over the floor. A 128-sample grid is audible on Fold and VPS at 5 to 50 Hz (-71 to -30 dB).
Hard steps: only VPS through a lane (+3.4 dB against +0.6 for a 20 ms transition) and the Instability onset (+4.7 dB, its own noise)
exceed the baseline click level. Adversarial automation (new random target for every parameter at every control tick) is finite,
deterministic, peak +7.2 to +7.5 dB re A. Metal onset has no discontinuity (lock power moves <= 1.5 dB per half cycle, fundamental within 0.01 dB). [tested]

**E8 (independence).** Grit and Fold have cosine 0.95 at the clean core (both add bite) and separate at the G6 hint (0.43). Weight and VPS are
anti-correlated at G6 (-0.82). Instability acts only through Metal. Fold reaches the G6 bite level at 0.15 of its travel, VPS at 0.4, Grit at 0.85,
Metal index only at its top (3.0), Weight never. VPS is non-monotonic near neutral (-46 dB at 0.06, -51 at 0.1).
Accents: intensity and duration are controllable by amplitude and decay of an envelope on Fold, VPS, Grit (no new accent control is needed),
but duration grows with intensity because of the nonlinear maps. [tested]

**E7/E8 oversampling: CORRECTED in P1 (2026-12-18).** The first alias tables (4x: G3 -54, G4 -58, G6 -67, VPS 0.6 + Fold 0.2 -29 dB in 1-5 kHz; "1x is about 14 dB worse")
were **dominated by a measurement artefact**: `e6_lib.render` accumulated the phase with an inclusive cumulative sum, so renders at different oversampling factors differed by
1/os of a base sample in time, which shows up as a "difference" growing with frequency and shrinking with each doubling. It was fixed (exclusive sum) and the suites re-run.
Corrected error vs a 16x reference (20-1k / 1-5k / 5-16 kHz, dB re the reference, C2): G3 peak 1x -82/-86/-200, 4x -108/-112/-200, 8x -122/-126/-200; G4 peak 1x -86/-83/-78, 8x -124/-121/-116;
G6 hint 1x -92/-88/-85, 8x -131/-126/-124; VPS 0.6 + Fold 0.2 1x -81/-70/-77, 4x -107/-95/-103, 8x -121/-109/-117. At moderate settings aliasing is therefore at or below -68 dB even at 1x.
The cases that still alias at 8x are the extremes: C7 1x -26/-20/-15, 4x -48/-43/-38, 8x -73/-67/-63; "everything high" 8x -47/-41/-36; C6 8x -89/-84/-82; fold 1 at Grit 1 is clean from 4x up (1x/2x -32..-24).
So the case for 8x rests on C7 and the extremes, not on VPS + Fold at moderate settings (O4 was heard as problematic by ear; its cause is not the oversampling factor at these settings and is **not explained**).
A pre-shaper lowpass did not change the alias and altered the timbre (dropped). Adaptive ADAA is not available for the whole shaper (the sine fold alone has an antiderivative [derived: -cos(Gx)/G]). The Instability noise is now identical for every oversampling factor. [tested]

**E9/E9b (musical context).** Fixed bass gain 0.209 (= -6.6 dB re the 0.5/A voice gain; G6 line at -15.3 dBFS rms). E9 mix peaks before the master
reach +0.6 dBFS with G3 accents (after `tanh(0.9x)`: -2.5); E9b peaks stay <= -1.8 before the master. G6 as a permanent timbre with G3/G4 accents
works; B has the strongest rhythm, A repeats well, C is the preferred clean start; hi-hat 4 dB lower preferred.

**Accent carry-over between notes (user question, E9b pattern B).** It is **intentional-by-accident in the scripts, not a voice state**: `e9_gallery.py`
and `e9b_patterns.py` add `exp(-t/tau)` from the accent onset to the **end of the array**, so the accent keeps decaying through the following notes.
With tau 0.6 s, 36% of the accent remains at the next note (0.6 s later), 9% two notes later, 2% three notes later; the 200 to 5 kHz band of
those notes is 0.4 to 1.3 dB brighter. Gating the accent at the note end makes the long render identical to the short one on all later notes
(-16.2/-16.6/-16.3 dB in both). The voice has no other memory of that length (the corr window is one cycle, about 23 ms at 43 Hz; the high-pass about 16 ms; the lanes 32 samples).
The E9 files have the same property. The production decision (accent per note, or decaying through the line) is in the production plan. [tested]

**E10 (tempo-locked amplitude).** Babylon (148.9 BPM, beat/8th/16th lines): measured 7.4/7.8/1.7 dB; after gaps and per-note levels 1.1/2.4/0.8, so it is articulation.
Nomadix (135.5 BPM): 1.5/3.8/1.0 and 1.2/2.2/1.0 after the model: the 8th-rate line is only partly explained; a smooth leftover of 3.7 to 4.9 dB peak to peak
inside the beat (+2 dB at the beat start, -3 dB mid-beat), cause unknown (tremolo, sidechain, stem leakage). Solomon And Sheba (full mix, kick present): AM only 0.4 to 1.1 dB.
Recommendation: add nothing. Salvation was not available (WAV not on the machine; the user will supply it). [tested]

## 3. Open technical issues at the freeze

1. **Infrasonic energy.** Inharmonic Metal: energy between 2 Hz and 0.6 f0 re the fundamental, corr lock, 96-case Metal grid:
   worst -12 dB (B0), -9 dB (E1), -5 dB (C2); median -34/-31/-27 dB; 0, 2 and 4 cases exceed -10 dB at B0, E1, C2; adversarial automation -30 to -33 dB below 20 Hz. Not resolved. [tested]
2. **Gain staging** until E9 is judged by ear and measured against the whole demo set.
3. **Aliasing** at the extremes only (corrected numbers above: C7 8x -73/-67/-63, everything -47/-41/-36). Treated as roughness unless the user says otherwise.
4. **CPU.** Resolved by P1: see `BASS_V2_P1_BENCHMARK.md` (full voice 0.16 to 0.32% of one core at 8x, 44.1 kHz, Apple M5 Pro).
5. **Not measured:** Salvation; any variable-window lock under glide in fixed-point sample timing (the offline model uses the exact window length per sample); sample rates other than 44.1 kHz.
6. **Measurement limits to remember:** one-cycle excursion of the fundamental exceeds 3 dB in 55 of 96 Metal cases per pitch although the long-window level is exact
   (sideband beating); descriptors are not perceptual coordinates (PSY-GROUP-001); the bright metric floors at -91 dB for clean settings.
