# Drum engine 7: Shaker

A bright noise that swells, peaks and dies away, built from the Alesis HR-16 "Shaker": `Source/ShakerCore.h` (voice-independent core), `ShakerShapes.h` (the fitted
shaker), `ShakerSynth.h/.cpp` (musical controls, Character, declick, drive). It shares the Perc tab with the Clap and Block rows; no existing engine, preset or golden changed.

## Measured (HR16A Shaker)
218 ms. Noise: spectral centroid 11.4 kHz, 10/50/90 % of the energy below 8.1/11.8/14.7 kHz, almost nothing below 2 kHz. The envelope SWELLS: -15 dB at 10 ms,
peak near 80 ms, a drop of 9 dB around 105 ms, then -40 dB at 200 ms. The spectral shape is nearly the same all along. The envelope fluctuates by about 35 % at
25 Hz (grains) - not reproduced; the user judged the first offline model "ok" without them.

## Model (derived, not in the DSP Integration Sheet; closest entry PROC-PHISEM-001, a random-event model whose grains this does not use)
    y(t) = env(u(t)) * Filter(white)
Filter = HP4 600 Hz + LP2 19 kHz + 15 peaking filters (Q 1.5, 800 Hz-17.5 kHz, third-octave spacing), gains by least squares on the smoothed Welch spectrum (1/6 octave)
with a smoothness penalty (without it the gains alternated +17/-16 dB: an artefact of fitting a noise), scaled to unit power. env: the sample's envelope every 5 ms
(4 ms RMS), linear interpolation of the amplitude. u(t): the rise before the peak is stretched by Attack, the fall after it by Decay. Spectral rms error 2.6 dB,
time-frequency band error 3.2 dB; engine vs approved offline model (same shape, another noise stream, best of 60 seeds): 2.1 dB.

## Controls
Character (Shaker) and Preset; Color (-1..+1 octave), Attack (0.25..4x), Decay (0.25..4x), Drive. One noise stream per Character: every hit is identical, like a sampler.

## Maracas (Characters 1 and 2)
Mara1 (HR16A): 74 ms, peak at 26 ms, centroid 8.2 kHz, envelope modulation 0.59; envelope step 2 ms; seed 17, band error vs approved model 2.1 dB.
Mara2 (HR16A): 25 ms, peak at 17 ms, centroid 9.1 kHz, modulation 0.42; envelope step 1 ms; seed 38, 2.6 dB. Same model as the Shaker, no grains; Maracas_test_1: "parfait".

## Cabasas (Characters 3-5)
Cabasa A (HR16A): 149 ms, swells to 61 ms, plateau to 100 ms, centroid 10.3 kHz; seed 31, band error vs approved model 2.5 dB.
Cabasa B (HR16B): 163 ms, peak 21 ms, -32 dB by 60 ms, centroid 10.9 kHz; seed 37, 1.9 dB.
Fast Cabasa (HR16B): 139 ms, peak 8 ms; it is Cabasa B with its first ~16 ms cut (correlation 0.91 at a lag of 724 samples), kept as its own Character; seed 52, 1.9 dB.
Envelope step 2 ms; `shakerMaxPoints` raised from 64 to 128 for them. Cabasas_test_1: "ok".

## Tambourines (Characters 6-7): noise plus rings
The plain shaker model was "ok" for nothing here (Tambourines_test_1: "il manque tintement et brillance"): a tambourine's jingles ring. Measured on both samples: about 100-150 narrow
components that stay 6 dB above the smoothed spectrum for 20-250 ms (the plain model had 9-18; the tail 120-250 ms was 76-80 % tonal energy, the model 39-45 %).
The shape therefore also holds `numModes` (<= 32) damped sinusoids: frequency, amplitude and decay time of each, found by (1) listing the persistent spectral components in two windows
(20-140 ms and 120-260 ms), (2) fitting the log-magnitude track of each over its run above the local floor, (3) keeping the 32 strongest, (4) stretching all decay times by one factor and
scaling the amplitudes by one gain so that their energy follows the sample's tonal-energy curve, (5) taking the noise envelope from what the rings do not explain, (6) fitting the noise bank on
the spectrum with the ring bins masked. Color moves the rings too; Decay stretches their time constants; the voice rings until the slowest is 80 dB down.
Ear corrections: highs -1.5 dB (Tamb) / -1 dB (Tambourine) above 8 kHz and the model level matched to the sample's RMS (it was +1.3 dB louder, which read as brightness); for Tambourine the seven rings
that exceeded the sample by 1.7-6.2 dB between 10 and 80 ms were lowered by that excess (11283 Hz, 5189, 13942, 5340, 10702, 11767, 11154). Verdicts: Tamb "parfait" (test 5), Tambourine "ok" (test 6).
Seeds 11 and 42, engine vs approved model 1.8 / 1.4 dB. `shakerMaxPoints` is now 192.

## Listening record (2026-12-25)
Shaker_test_1 (offline model): "ok" at the first round. Engine renders: see below.

## Open
Mara1, Mara2 (maracas), Cabasa, Fast Cabasa and the tambourines are other families: measured and listened to one at a time, then added as Characters. If a sound
needs the grains, add an amplitude-modulation stage fitted on the 25 Hz structure.
