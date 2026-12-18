# Bass V2, stage P4: continuous DRAW automation (2026-12-18)

Built on `bass/p3-cutover` (same branch, new commit). Local only.

## What it does

The six continuous Bass rows (Weight, Grit, Focus, Fold, Metal, Instability) are registered as control-grid lanes by the engine itself (`AudioEngine` constructor, from the `ParamRate::continuous` rows of `kBassParams`). While the transport runs, each lane is evaluated every 32 samples from the transport start at the musical position (DRAW curve, else section override, else the knob) and ramped per sample, as for any lane. `BassVoice::renderAdd` takes a `BassLaneView` (per-sample pointers per row) and reads the lane value where it starts its own 32-sample tick, so a DRAW curve now moves the timbre **inside a held note** instead of being sampled once per note. Priority in the voice: lane (this call) > per-note curve/override value > live knob. Stopped transport (manual trigger) and direct voice use keep the previous behaviour.

Interface and interaction are unchanged: the same rows, the same curve editors, the same undo path; nothing new on screen. Tune, Length, Glide, Drift, Metal Ratio stay per-note (trigger rate). No extra smoothing is added (D9): a lane value reaches the voice with the grid's one period of lag plus the voice's own tick ramp (at most 64 samples, 1.5 ms at 44.1 kHz).

## Tests (`RawDubTests`)

- A new engine has the six Bass lanes; the lane tests clear them first (`clearContinuousParams`) so their own lane stays lane 0.
- A Fold curve ramping 0 to 1 across the pattern, one 4 s note rendered through the engine: the high-frequency share rises from -77.3 to -52.4 dB within the single note (+25 dB); with no curve it does not move (-80.3 to -80.4 dB).
- The engine render is bit-identical at block sizes 1, 64, 511, 2048 and 512.
- A constant Fold lane renders exactly the same samples as the same knob.

## check.sh

All steps pass except the golden renders: **2 of 9 differ, Roots76 at 48 kHz and 96 kHz** (the other seven, and the block-size baseline, are unchanged; the Bass is bit-identical to before in all demos because their Bass knobs are constant). Cause (checked with lanes cleared, bass muted, voices soloed): with lanes present the engine renders in chunks of at most 32 samples, and three NON-bass voices are not chunk-size invariant at 48 kHz in Roots76: Skank (max difference 0.106), Hi-Hat (0.020), Perc (0.041); first difference 3.75 s, the same with the bass muted. The Bass alone is block-size invariant (tested). This is the existing block-size sensitivity of those voices (the block baseline already records it), made visible at 48 and 96 kHz because the grid changes the chunking. **The golden baseline is NOT re-recorded for this**: your consent covered the P3 changes. Re-recording needs your word.
