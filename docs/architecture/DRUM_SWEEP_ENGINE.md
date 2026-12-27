# Sweep: third engine of the Snare voice (provisional name)

Status 2026-12-23: built, gated (`Tools/check.sh` PASS, goldens unchanged), not committed. Ear validation by the owner pending.

## What it is
`Source/SweepCore.h` is a DSP core with no knowledge of any voice: a spec (up to 3 gliding-sine modes + a filtered two-decay noise) goes in at the strike, one sample comes out per call. `SnareSynth` is its first client (engine 2); toms, kicks and other percussion can reuse it later.

Model (the Sheet has no falling-pitch formula, so the closed form is `derived`, constants are `tested` against the sample):
- `f(t) = fe + (fs - fe) exp(-t/tp)`, phase `2 pi [fe t + (fs - fe) tp (1 - exp(-t/tp))] + phi0` (the integral of f, closed form: no drift), amplitude `A exp(-t/tau)`.
- Noise: unit-variance white, 2nd-order Butterworth high-pass (RBJ biquad) + optional low-pass, envelope `(1-w2) exp(-t/tau1) + w2 exp(-t/tau2)`.

## Anchor
Alesis HR-16A `Snar5` (the Aswad "Wrapped Up" snare; the sample itself is never copied into the repo). Fit: body 196.5 -> 111.7 Hz (pitch tau 71.8 ms, amplitude tau 61.4 ms), second mode ~2.2x, noise high-pass 714 Hz, tau 47 / 124 ms. Preset **Snar5** of the Snare voice. Through production: waveform correlation 0.90 with the sample (noise is random), RMS within 0.25 dB; blind tests 1-2 on the lab model: nominal tuning accepted.

## Musical controls (Snare rows, relabelled when engine = Sweep)
Pitch (= Tune, where the fall lands), **Drop** (semitones fallen from), **Drop Time** (ms), **Body** (= Ring, duration), Noise (= Noise Mix, balance), Noise Color (= Cutoff, 8000 = open), Noise Decay (= Decay), Drive. Resonance and Crack are hidden. The internal ratios (mode 2, noise filter, tau ratios) are fixed from the fit and not exposed.

## Untouched
Engines 0 (Classic) and 1 (Modal) take the same code path as before (a separate branch for Sweep in `renderSynth`); goldens identical. Project format: engine max 2, two new params (Drop, DropTime) appended to `SnareParamID`; the four demos gain only those two keys.

## Before any generalisation (owner's rule)
Study other HR-16A / HR-16B samples to find what this architecture really covers (snares 1-7, toms, claps, blocks); not done.

## Second client: the Kick voice (engine 1 = Sweep) - 2026-12-23
Built on the same `SweepCore` (no change to the core). Coverage map of the 152 HR-16A/B samples (automatic band-spectrogram fit, a metric, not a verdict): kicks and toms are the best-covered family.
Blind test 1 (Kick_Tom_test, balanced a/b, reference named): Sweep model preferred on 4 of 4 sounds against the existing Kick fitted on the same sound ("analog kick without matter or shape"); remarks: Bd9 noise sounded snare-like (fixed by constraining the noise: high-pass 250 Hz, low level), Bd1 needed more work.
Kick Sweep controls: **Pitch** (new, 20-250 Hz: Tune stops at 120 Hz, so toms such as Tom1 land at 142 Hz), **Drop** (= Sweep, semitones), **Drop Time** (= Sweep Time), **Body** (= Decay), **Noise**, **Noise Decay** (both new), **Noise Color** (= Cutoff, 8000 = open), Drive. Attack, Hold, Knock, Click, Asym, Resonance, Tune are hidden and unused in Sweep. Fixed inside: noise high-pass 250 Hz, a faint second mode at 2.5x (0.1, pitch tau x0.5, body x1.2), noise decays 1:3 (weight 0.1).
Presets (engine 1): Bd9, Rap Kick, Bd1, Tom5, Tom1, Tight, Bd10 (fits cost 3.5-5.7; production render within +-0.5 dB of the fit). Classic presets now also set the engine to 0 when applied.
Format: three new params appended to `KickParamID` (SweepPitch, SweepNoise, SweepNoiseDecay) plus the engine (0..1); the four demos only gain those keys; Classic renders are bit-identical (goldens).
Test 2 (Kick_Tom_test_2): reference vs the production render of 5 anchors - verdict pending.

### Listening round 2 (2026-12-23) and what it changed
User, on the first Kick presets: Bd9 "a snare", Bd1 "a bit like a snare", Rap Kick "no bite", Tom5 "too high", Tom1 "almost ok, a dissonance/tune problem". Causes found by measurement, not by guessing:
- Bd9/Bd1 snare-like: my band-spectrogram loss only looked at cells where the reference was loud, so a long hiss went unpunished (+25 dB at 70 ms above 500 Hz). Loss is now symmetric.
- Rap Kick, no bite: the reference has a 2-3 ms broadband tick (10-25 dB above the model above 1.5 kHz, crest 9.9 vs 5.9 dB). Core gained `SweepClick`; the Kick uses its existing Click knob for it.
- Tom5 too high: its pitch keeps gliding 188 -> 73 Hz over 300 ms; one exponential landed at 100 Hz. Core gained a slow tail on the fall (`tailShare`, `tailRatio` 6x; w = 0 is bit-identical to before). Kick knob: Tail.
- Tom1 dissonance: the second partial was fixed at 2.5x; measured 2.05 (Tom3 1.92, Bd1 1.66). Kick knob: Overtone (1.2-4), partial level fixed at 0.15.
- The global spectral fit is blind to these features (tail/click change it by <=0.15 dB), so pitch curve, overtone and click are now measured directly on the sample (pitch track by zero crossings, spectral peaks, energy of the first 4 ms), then body/noise are fitted. Lesson: a score that cannot see the feature the ear hears cannot choose it.
Kick Sweep rows: Pitch, Drop, Drop Time, Tail, Body, Overtone, Click, Noise, Noise Decay, Noise Color, Drive.
