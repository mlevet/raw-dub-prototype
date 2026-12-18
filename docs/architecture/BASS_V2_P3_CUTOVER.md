# Bass V2, stage P3: DSP and cut-over (2026-12-18)

Status: built on `bass/p3-cutover` (stacked on `bass/p2-skeleton`). Local only, not pushed. **Goldens and block-size baselines are NOT re-recorded** (the user's consent is to re-record after listening).

## What changed

- `Source/BassV2Dsp.h`: the P1-validated voice (8x shaper, halfband decimation, corr Sub Lock, 20 Hz compensation) ported unchanged; the only edits are the Grit table (now `gritK`, `BassV2Tables.h`) and `kMaxL` 4096 -> 8192 (a lock window for f0 down to 5.4 Hz at 44.1 kHz and 11.7 Hz at 96 kHz; the plan's P1 bound of about 23 Hz at 96 kHz is gone). `BassV2Coeffs.h` is the fitted sin/exp2 polynomials.
- `Source/BassVoice.{h,cpp}`: the production voice. 32-sample control tick, 3 ms raised-cosine attack, hold = Length, 100 ms raised-cosine release, 8 ms choke on retrigger, Legato and Glide (exponential, as before), Drift (as before), Metal ratio snapshot per note. Gains after the lock: `0.209 / 0.85 * stepLevel` (a Normal step plays at exactly the E9 gain; D6 constexpr, no control). The lock is reset at every new note (as the offline renders), kept in legato.
- The old `BassSynth`, its 20-entry `BassParamID` and engines are gone (tag `bass-engines-final` has them). `BassParamID` is now the 16-entry V2 enum, `kBassParams` the V2 table. `BassVoicingOverrides` is an array indexed by `BassParamID` with `unsetParam` as "use the knob" (Settle is bipolar, so -1 can no longer be the sentinel).
- Project format 3; `ProjectIO` has no Bass engine selector or AM settings any more. Version 2 files are refused.
- UI (`MainComponent`): the engine buttons, AM switch and ratio, transient headings and engine rows are removed. Rows: Timbre (Weight, Grit, Focus, Fold, Metal, Metal Ratio, Instability), Note (Tune, Length, Glide, Drift), Volume, Delay Send, Legato, presets. Settle, Speed and the three accent controls exist in the table and are curve-capable but are hidden, because they do nothing before P5.
- Presets: Round (the default), Edge (G6), Heavy, Metal, Glide. Demos regenerated from `RawDubDemo` (Round + Length 170 for Roots76, Heavy for Steppers149, Glide for Rockers96): only the Bass voice differs from the tracked files.
- `RawDubRender bass` takes the new parameter names. `Tools/baseline/known-failures.txt`: the two Bass Chamberlin lines are gone (ceiling 22 -> 20); the two Bass cases in `RawDubRegressions` now exercise the new voice (default; everything high at +36 st).

## Not wired yet (P4 to P6)

Settle, Speed, accents (D1/D7), per-tick lanes for the six continuous rows (they are read live from the knob once per tick, or from the per-note curve/override value), `Drift` is the old random wander.

## Measured [tested]

`Tools/analysis/p3_parity_d3.py` renders the production voice through `RawDubRender` and the offline model with the same settings through the same tapers; output in `~/Music/RawDub Analysis/bass_v2/P3/parity_d3.txt`.

- Fundamental: within 0.004 dB of the target in 72 contract renders (44.1/48/96 kHz, Weight x Grit x Focus x Fold grid), and within 0.001 dB of the offline model in the parity set.
- Harmonics H2 to H4: within 0.1 dB of the offline model for every setting without Instability (Metal 0.61 + Fold 0.67 with Instability 0: 0.01 dB at B0, E1, C2). With Instability on, the two noise generators differ (different seeds and generator), so lines wander by up to 1.6 dB; that is a realisation difference, not an error.
- The 1-5 kHz band share differs by up to 4.5 dB only where the share is below -100 dB (float32 against float64 floor).
- Block-size invariance: bit-identical for blocks of 1, 32, 64, 511, 2048 (Metal and Instability on). Adversarial automation (random value for every continuous knob at every tick, 3 s): finite and repeatable; peak < 1.0.
- Peak re the fundamental: +1.5 to +4.8 dB in clean and VPS+Fold settings; up to **+9.3 dB** for Metal 0.61 + Fold 0.67 at C2 (the plan allowed +8.6).

### D3: infrasonic criterion (moderate settings, 2 Hz to 0.6 f0 re the fundamental)

| setting | B0 | E1 | C2 |
|---|---|---|---|
| default (clean) | -110 dB | -110 | -114 |
| Heavy (Weight 0.5, Grit 0.6) | -111 | -110 | -115 |
| VPS 0.6 + Fold 0.4 | -111 | -110 | -114 |
| Edge (G6: hint of Metal, Fold, Instability) | **-17** | **-14** | **-11** |

Absolute energy below 20 Hz (dB, amplitude re 1): clean and VPS+Fold -122 to -132; Edge -29 (B0), -29 (E1), -61 (C2); Metal 0.61 + Fold 0.67 + Instability 0.3 -16 (B0), -13 (E1), -33 (C2).

**The criterion is not met when Metal is on at B0 and E1.** The energy is not noise: the strongest sub line sits at 0.41 f0 and 0.59 f0, the difference tones |R-1| f0 and (2-R) f0 of the inharmonic Metal ratio 1.41 produced by the shaper. At C2 and above they are above 20 Hz (26.7 Hz at C2) and are Metal's own inharmonic partials; at B0 (12.8 Hz) and E1 (16.8 Hz) they are infrasonic. The 20 Hz high-pass (2nd order) attenuates 12.8 Hz by only about 8 dB. The clean timbres are far inside the criterion. Extreme settings were measured only to +36 st on "everything high" (it degenerates to a pure locked sine: sub -110 dB) and Metal at C5 and C7 (-59 dB and -61 dB below 20 Hz).

Remedy not chosen yet (D3 says to decide after this measurement). Candidates [pending, untested]: (a) accept, since these are the Metal's own components and only the lowest notes are affected; (b) per note keep |R-1| f0 and (2-R) f0 above 20 Hz by moving the ratio (changes what Metal Ratio means on B0 and E1); (c) a steeper high-pass with an analytic compensation at f0 (the compensation is exact only while f0 is above the corner, so the lowest notes cost phase accuracy).

### D6 gain, on the regenerated demos (dry, 40 s)

Bass solo, new against old, at equal Volume: Steppers149 peak -15.4 against -9.8 dBFS, RMS -21.8 against -15.3; Rockers96 peak -12.9 against -7.4, RMS -21.7 against -15.4. Full mix peaks: -2.6 against -2.2 and -1.2 against -1.2. So with the E9 voice gain the demo bass is about 5.5 dB lower in peak and 6.4 dB lower in RMS than the old bass: criterion (iii) of D6 (not below the old bass) is not met by 0.209. The E9 level assumed Volume 1.0 and long held notes; the demos play short notes at the default Volume. This is the number to decide on in P7, not changed here.

## check.sh

PASS: configure, build, RawDubTests, RawDubRegressions, allocations (zero), launch smoke, known failures (20), the three edit-path guards. **FAIL: golden renders (9 of 9 differ) and block-size baseline (6 errors grew by up to 5 percent)**: both are consequences of the intentional change of the Bass voice and wait for the re-record.

## Not tested

x86 and Linux builds; real-time thread in the running app (only a 6 s launch smoke); CPU in the app (P1 benchmark: 0.16 to 0.65% of a core); denormals; sample rates other than 44.1/48/96 kHz; the UI by eye (it builds and launches, nobody looked at the page); undo of the new rows beyond the existing edit-path guards.

## Approved after the P3 listening (2026-12-18) and the baseline re-record

Decisions: Roots76 click fix approved; bass gain +6 dB approved (voice gain `0.209 * 10^(6/20) / 0.85` per step-level unit; global gain staging stays open for P7); 4th-order 25 Hz high-pass approved, with the low-note and bounded-compensation tests; baselines may be re-recorded once these are integrated and verified.

- **Click fix** (`4ac05a7`): a legato retrigger moves the step level to its new value over the 3 ms attack time instead of instantly (cause: a gain step inside a held waveform, Ghost to Normal = 1.69x; 169 jumps above 0.012 in the Roots76 render, largest 0.0608; after: largest 0.00747, none above 0.012). Regression: `testBassLegatoLevelChange`.
- **High-pass** (D3): two Butterworth sections (Q 0.5412 and 1.3066) at 25 Hz after the lock. The lock compensates the product of their responses at f0, **bounded at +12 dB** (`|H| >= 0.25`, f0 >= about 18 Hz exact; below that the fundamental is attenuated by the filter, infrasonic by design). Regression: `testBassLowNotes` (f0 10, 12, 15, 18, 19, 20, 22, 25, 28, 30 Hz): fundamental within 0.001 dB of the target for f0 >= 18 Hz, and exactly the bounded value (to 0.001 dB) below; finite; peak below +9 dB re the target. Offline parity (`p3_parity_d3.py`, the offline model switched to the same filter): H1 within 0.033 dB and H2 to H4 within 0.22 dB for Metal 0.61 + Fold 0.67 (Instability 0), 0.00 to 0.10 dB for the others without Metal; output in `P3/parity_d3_after_hp4.txt`. Absolute energy below 20 Hz, at the +6 dB gain, before the filter change -> now: Edge -23 -> -32 dB (B0) and -23 -> -32 (E1); Metal preset (Instability 0) -10 -> -24 (B0) and -7 -> -17 (E1) (before-values are the earlier measurements plus 6 dB).
- **Gain**: unit tests moved with it (choke-dip threshold 0.02 -> 0.04; adversarial peak bound 1.0 -> 1.8).

### Intentional differences in the re-recorded baselines (Tools/baseline, macOS arm64)

All nine golden renders changed, because the Bass voice is new (BassVoice replaces BassSynth; new presets and parameters in the demos; +6 dB; new high-pass; click fix). Peak / RMS of the 60 s full mix at 44.1 kHz, before -> after: Rockers96 0.8755 / 0.2503 -> 0.9143 / 0.2412; Roots76 0.9110 / 0.1960 -> 0.9097 / 0.2291; Steppers149 0.7839 / 0.2252 -> 0.7913 / 0.2145 (48 and 96 kHz move the same way). Nothing is non-finite. The block-size baseline was re-recorded for the same reason; the errors come from the other voices (the Bass voice alone is bit-identical at 64, 512 and 1024 frames in all three demos, checked with the bass soloed and with the bass muted). The Linux golden (`golden-linux-x86_64.txt`) was NOT re-recorded (no Linux machine here); it is stale for the Bass change and will fail on Linux until it is re-recorded there. Regression coverage kept and extended: contract tests, block-size invariance, low-note test, legato-level test, parity script.
