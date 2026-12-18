# Bass V2, stage P1: optimised C++ benchmark (result)

2026-12-18. Harness: `Tools/bench/` (standalone, clang++ -O3 -march=native; nothing in `Source/` or the CMake build changed). Run: `Tools/bench/run.sh`.
Logs: `~/Music/RawDub Analysis/bass_v2/P1/`. Labels: **tested** unless stated. One machine only: Apple M5 Pro (arm64, NEON), single thread, not on a real-time audio thread.

## What was built

`bassv2_voice.h`: the frozen voice as the plan describes it, one 32-sample control tick at a time. Lanes ramp from the previous target (the ControlGrid rule); parameters (Weight, Grit via M5, Fold, Focus/VPS, Metal index, Instability, Metal ratio per note, pitch) are linear within the tick.
Shaper at 8x on blocks of 256 samples (VPS phase map, PM with unwrapped modulator phase, carrier, tanh with Weight bias, sine fold with the m-mix) in float, with fitted polynomial `sin` and exp2-based `tanh` (coefficients generated in this repository by `gen_coeffs.py`, errors 4e-14 abs and 2.6e-9 relative before float rounding; none from memory).
Decimation by three cascaded halfband FIR stages designed in code (Kaiser window, I0 by series [derived]); each stage is the smallest odd length that meets the budget **verified on a dense grid** (FIR-DESIGN-TECHNIQUES-001): protected band 16 kHz, alias rejection >= 100 dB, passband ripple <= 0.02 dB.
Sub Lock `corr`: running sums over a ring of one cycle, **variable window** (follows `round(fs/f0)` sample by sample, drift-free: 4e-12 after 600 s), the carrier phase delayed by the exact decimator latency so the lock sees `Y` and `theta` aligned; analytic compensation target `A / H_hp(f0)` from the same biquad; 20 Hz Butterworth by bilinear transform [derived].
Instability noise: xorshift + Box-Muller at the base rate, 1.5 kHz 2nd-order lowpass, unit-variance normalisation from the filter's impulse-response energy, linear interpolation to 8x.
No allocation after `prepare()` (all state and scratch are members or stack arrays).

## Results

**CPU** (ns per base sample, % of one core; pitches B0, C2, C3 give the same within noise; 8 settings: core, G6, G3 peak, G4 peak, VPS 0.6 + Fold 0.2, C5, C7, everything at maximum):

| fs | fast math | libm (reference, C2) |
|---|---|---|
| 44.1 kHz | 35 to 72 ns = 0.16 to 0.32% | not run |
| 48 kHz | 34 to 71 ns = 0.16 to 0.35% | 63 to 140 ns = 0.30 to 0.67% |
| 96 kHz | 33 to 67 ns = 0.31 to 0.65% | not run |

Per-buffer time against the buffer duration (20 s of audio per cell, B = 64, 256, 512): mean equals the table above; **p99 <= 2.7% of the buffer in every cell** (typically below 1%). Single worst callbacks (up to 52% at B = 64) are scheduler and timer outliers of a non-real-time thread: they appear on every setting including the cheapest, so they are not the DSP; a real-time test inside the app is still **pending**.
Against the proposed pass criterion (<= 3% mean and <= 5% p99 at 48 kHz, 256 buffer, worst setting): met by a factor of about 9 on the mean (0.35%) and about 2.5 on p99 (2.0%) on this machine. Other machine classes and x86 are **not tested**.
The existing budget for comparison: 16 drum slots rolling x8 about 1.9% mean and 2.8% p99 at 48 kHz.

**Fast approximations against libm in the same chain** (difference rms / peak, dB re signal rms): core to C5 -134 to -146 / -111 to -133; C7 -127 / -105; "everything" -101 / -65 (steep tanh with k up to 64 turns 1e-7 differences into sample-timing differences at the edges; far below the roughness of that setting).

**Parity with the offline prototype** (`e6_lib.render`, os 8, corr, vps_full; 8 settings x B0, E1, C2):
- H1 line within 0.02 dB (worst), harmonics H2 to H10 within 0.03 dB, relative harmonic phases within 0.4 degrees, band shares within 0.9 dB (the 0.9 dB cases carry Instability noise with a different realisation).
- Waveform null after delaying the offline render by the decimator latency: -67 to -85 dB re signal (core, G3, G4, VPS 0.6 + Fold 0.2, C5 at B0 and C2). The residual is the different decimation filter.
- Glide E1 to C2 over 1 s on G6 (variable lock window, lane-lagged pitch): null -68 dB.

**Soak** 600 s at 44.1 kHz of adversarial automation (new random Weight, Grit, Fold, Focus, Metal, Instability at every tick, random pitch 30 to 140 Hz gliding every 0.5 s, random ratio): no NaN or Inf, peak +8.2 dB re A (offline adversarial runs: +7.2 to +7.6, grid worst +8.6), running-sum drift 4e-12 (-228 dB re A).

**Latency and filters**: decimator group delay 16.375 base samples (0.371 ms) at 44.1 kHz, 14.375 (0.299 ms) at 48 kHz, 8.625 (0.090 ms) at 96 kHz; halfband lengths 19/23/51 (44.1), 19/23/43 (48), 15/19/23 (96).

## What this changes in the plan

- **A correction found while doing P1.** The earlier alias tables (E7, E8) were inflated by a phase-accumulation artefact in the offline model; corrected numbers are in the findings. Moderate settings alias at or below -68 dB even at 1x; the case for 8x is C7 and the extremes (4x -48 dB, 8x -73 dB for C7). Because the cost is 0.16 to 0.35% of a core, fixed 8x stays. The O4 problem heard by ear is not explained by oversampling at its settings.
- **D4 (latency):** 0.3 to 0.4 ms of fixed delay on the bass against the kick at 44.1/48 kHz (0.09 ms at 96 kHz). Proposal: no compensation (below the roughly millisecond scale at which a kick/bass offset is usually perceptible; to be confirmed by ear). Alternative if wanted: a matching delay on the other voices, or a minimum-phase decimator.
- **D5 (sample rate):** fixed 8x costs 0.31 to 0.65% at 96 kHz; no selector needed. Proposal: keep 8x at every rate.
- The variable-window lock is validated against the offline result (this was listed as pending in the plan).
- Remaining before P2: user verdict on P1; denormal behaviour (the voice never idles in the benchmark; production needs flush-to-zero around the callback, as the rest of the engine); a real-time measurement inside the app later.

## Not done / limits

x86 and other machines; the app's real-time thread; the note envelope, retrigger and legato handling of the lock sums (P3); denormals; sample rates other than 44.1, 48, 96 kHz; parity of the Instability noise sample by sample (statistical only).
