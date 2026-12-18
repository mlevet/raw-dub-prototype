# Bass V2 sonic parity audit (2026-12-18)

Question: why does the production Bass V2 sound poorer and less versatile than the offline experiments?
Rule for this audit: **no synthesis or architecture change** (nothing under `Source/` was touched). Measurement tools only.

## What was done
* `Tools/RawDubBassParity.cpp` (new target `RawDubBassParity`): builds a RawDub project from slider values, step levels, per-step Decay scale and drawn curves only,
  saves it as a normal v4 project, and renders it through the **real `AudioEngine`** (play, step sequencer, Bass voice, mix, master `tanh(0.9x)`), left channel, 44.1 kHz.
* `Tools/analysis/parity_*.py`: experiment references, the Python model fed with exactly what the sequencer plays, ladder, static DSP test, per-note comparison.
* Cases G1, G3, G4, G6 and C5/C6/C7 (= E7 G14/G15/G16) with the original 12-note Babylon phrase. The experiment's *own* WAV segment (Sub Lock = corr, raw gain 0.5/A) is the reference (L0 below reproduces it to 4e-3..2e-1 peak diff, the largest on C7 from the Instability noise).
* Listening files: `~/Music/RawDub Analysis/bass_v2/Parity/listen/<case>__A_experiment__B_production__{raw,matched}.wav` (A, 1 s silence, B), plus `..._B_model_on_grid.wav` and, for G3/G4, `..._B_production_drawn_curves__matched.wav`.
  Playable projects: `Parity/proj/<case>.json`. Plots `Parity/plots/`, numbers `Parity/report/per_note.json`, `static_parity.json`, ladder wavs `Parity/ladder/`.

## Result in one paragraph
The **production DSP is at parity with the Python model** (held notes: harmonic ladder within about 1 dB RMS above -60 dB; spectral shape of the phrases within ~0.5 dB per band for the steady cases, 8x vs 4x shaper changes < 0.5 dB). The sliders reach every sustained experimental setting (C5/C6/C7 to within 0.4 dB per band, level aside). What differs is **(1) the accent semantics** (G3 and G4 are not reproducible with the Accent knobs: production caps the push below the experiment and has no Grit push), **(2) level** (production is 1.8-2.3 dB quieter than the raw experiment files at equal settings, which also makes raw A/B comparisons feel poorer), **(3) sequencing resolution** (16th grid, integer semitones, one Length knob), and **(4) a very low (about -70 dB re the main band) broadband floor** that the model does not have. None of this is a synthesis flaw big enough to explain "considerably poorer"; if the app sounds poorer than the experiments, the most likely causes are in **how a sound is reached** (default state, 16-slider page, tapers, accents) rather than in the DSP. That last part I could not settle without your ears; see "What I cannot conclude".

## Ladder: one factor at a time (shape = band level re L0 after removing the overall level change; overall RMS change in brackets)
Rungs: L0 experiment (4x) -> L0b 8x -> L1 slider-reachable values -> L2 production grid (tempo grid, semitone pitch, per-step lengths) -> L3 production accent semantics and voice gain -> L4 master tanh -> L5 real engine.

| case | 8x | sliders | grid | accents+gain | master | engine vs model | overall level L5 vs L0 |
|---|---|---|---|---|---|---|---|
| G1 | 0 | 0 | <=0.4 dB | +0.5 dB HF | +1.2 dB mid/HF | 0 | -1.8 dB |
| G3 | <0.4 | 0 | +1.4 dB 1-3k | **-7.5 dB at 1-3k, -3.3 at 400-1k** | | 0 | -0.9 dB |
| G4 | <0.2 | 0 | +3.3 dB 3-8k | 3-8k +4 dB, 1-3k -1.6 | | 3-8k differs 4 dB at -60..-90 dB abs (inaudible) | -1.0 dB |
| G6 | <0.4 | Focus u .53 gives f .051 not .06: +2.2 dB at 3-8k | 0 | | +1 dB HF | 0 | -2.3 dB |
| C5 | <0.4 | 0 | +1.2 dB 3-8k | | +0.6 dB HF | HF floor (below) | -2.3 dB |
| C6 | 0 | 0 | 0 | | -0.3 | 0 | -2.3 dB |
| C7 | 0 | Metal 1.96/2.0, Fold .434/.466: +-0.5 dB | 0 | | | 0 | -2.2 dB |

Level: the voice gain (0.209*2/0.85 times step level 0.85) plus the master tanh give about -2 dB against the experiment's 0.5/A reference. The master stage adds a little saturation at the loudest notes (peaks 0.5-1.3 in the raw experiment files would clip, the tanh rounds them).

## Findings by category
### DSP discrepancies
1. **Focus = 1.0 (static, held note)**: production differs from the model by 5.8 dB RMS over the harmonic ladder (worst 22 dB at H13, bands -6.8 dB across the spectrum). Focus 0.05-0.5 agree (0.7-1.1 dB). Not reachable by any case in this audit, but it is a real model-vs-code difference to investigate in the next step (probably the VPS at v=5.5 and its clamp/hysteresis).
2. **HF floor**: with Metal/Fold engaged (C5) the production render has 8-20 kHz energy 55-60 dB above the model (about -70 dB below the strongest band, absolute about -8 dB re bin energy vs -65). Also an onset-click floor in G1 (1-3 kHz, -70 dB re the main band). Both the model-on-grid render and the experiment lack them, so they come from the production implementation (float32 chain, polyphase decimation/HP/tick interpolation). Inaudible at normal listening levels, but they are not parity.
3. Everything else in DSP matches within the measuring noise (the sub-1 dB differences are Sub Lock realisation and phase).

### Parameter mapping
* All tapers reach the experimental maxima (Metal 3.0, Fold 1.0, Focus 1.0, Instability 1.0, Grit 0..1, Ratio 1..8, Weight b up to 1.5).
* Slider quantisation (0.01) is fine except at the very low end of Focus: **the first slider step already gives f = 0.022**, the experiment's "hint" f = 0.06 lands at u .53 (f .051), and G6's Metal 0.2 sits at u .03 (only 3 steps from zero). So "hints" are reachable but the taper makes the useful gentle region narrow: that is mapping, not DSP.
* Production mapping adds nothing unexplained: b, g, w, f, I, sigma, R all follow the model once the taper is applied.

### Accent semantics (the audible loss)
* Experiment G3 pushes Metal index +0.45, Fold +0.12 with tau 0.12/0.15 s; G4 pushes Focus +0.25, tau 0.15 s; and **every accent in the experiment phrases also pushes Grit by +0.25 (tau 0.1 s)**. 
* Production: the Accent knobs (amount 1.0 maximum) give Metal +0.25, Fold +0.08, Focus +0.20, **one shared** AccentDecay for both, and **no Grit push at all**. So at the maximum setting G3 loses 7.5 dB at 1-3 kHz and 3.3 dB at 400-1000 Hz in accent notes (clearly audible: the accent "bite"), G4 loses the Grit element and decays differently.
* The accent step also plays 2.6 dB louder (step level 1.15 vs 0.85); the experiments do not.

### Preset / default-state design
* A new Bass has Fold = Focus = Metal = Instability = Accent amounts = 0: it is G1 without the accent Grit push. Everything beyond G1 is silent until several of the 16 Bass sliders are set together (G6 needs Fold .21, Focus .53, Metal .03, Instability .36, Ratio 1.41; C7 needs Fold .95, Metal .84, Instability 1.0, Ratio 2.76). There is no Bass preset set that reproduces the gallery. (This is a design gap rather than a DSP one; I did not add presets.)

### Interface accessibility / lost territory
* Reachable by sliders: G1, G6, C5, C6, C7 (as steady timbres).
* Reachable only by drawing curves: the G3/G4 accent depth (curve points on Metal/Fold/Focus with the experiment's depths recover 400 Hz-3 kHz to within about 1-4 dB per band, `listen/..._drawn_curves__matched.wav`; the piecewise-linear curve cannot make the exact exponential, and it takes 14 of the 16 allowed points per curve for this three-accent phrase), and the Grit push on accents.
* Not reachable at all: arbitrary note onsets (grid 16ths: 5.3 ms RMS error on the phrase, the largest about 14 ms), pitches in Hz that are not 12-TET from Tune (the phrase uses 43.67/43.92/65.43 Hz; the grid plays 43.65/65.41, a 2-10 cent difference), independent Metal/Focus accent decay, accent push beyond the capped amounts, the experiment's "no Sub Lock" version (the production always locks, which matches the corr half of the files, so nothing is lost for the comparison but the A/B choice is gone).
* Per-note hold: one Length plus a per-step Decay scale (1/8 octave steps): fine.

## What I cannot conclude
* I rendered through the engine with UI-range values, not by clicking the GUI; GUI-only problems (slider drag resolution, hidden controls, value display) are not covered.
* Whether "poorer" in the live app also comes from the default sound or from monitoring/level/delay chain I did not model: the audit only covers the Bass signal into the master tanh, delay send 0, bypassed.
* The A/B listening is yours to do; the numbers show where to listen: accent notes in G3/G4, level in all.

## Next steps (not done; need your decision)
1. Decide on accent semantics (raise the caps toward the experiment's depths, add a Grit accent amount, separate decay for Focus), plus consider +2 dB of level. Each is a mapping change in `BassVoice.h/.cpp`, not a synthesis change.
2. Investigate Focus = 1 and the HF floor in the DSP.
3. Optionally add Bass presets for G1/G6/C5/C6/C7 once the accent set is settled.
