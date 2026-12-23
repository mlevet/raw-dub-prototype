# Bass V3, Register on engine A

Last step of the first wave of the engine bank (A with Register, D, F, C). Decided 2026-12-22: Register is the former engine B reduced to an option of A.

## What it is
Two appended Bass parameters, `RegisterWeight` and `RegisterGrit` (BassParamID 20 and 21, Count 22; range -1..1, default 0). In A's path, per control tick: `Weight' = clamp(Weight + RegisterWeight * log2(glideFreq / 43.65))`, `Grit' = clamp(Grit + RegisterGrit * log2(...))`, exactly the lab's `pdW`/`pdG`/`pd_ref` (Tools/RawDubBassLab.cpp). Both at 0 take the old code path: A is bit-exact with V2 (14 reference renders identical). The reference pitch is the slope's zero (kRegisterRefHz), independent of Tune; the octave count follows the gliding pitch, so a legato glide moves the timbre with it. The rows are hidden on D, F and C (no generalisation before it is heard); the post low-pass that was part of B is the Tone control; the lab's envelope-by-fit part was not carried over (the frame has Length, Decay, Release).

## Checks
- Anchors through production (`Tools/analysis/arch_register_production_check.py <anchor>`): B_elastic_legato (Register +0.7205 / -0.1576, Tone 190.9 Hz), R1_filter_only_superbe and L130_superbe: waveform correlation 1.0000, ladder 0.00 dB, long-term spectrum 0.00 dB, click +0.00 dB.
- Tests: Register at the reference pitch does nothing (< -100 dB), one octave up it equals Weight + slope (< -60 dB), Grit moves too, the Elastic preset carries the anchor values; project files without the keys read 0; demos regenerated (only the two keys added).
- Old projects: ProjectIO's "newer default" rule (id >= Tone) gives 0 to a project saved before.

## Preset
"Elastic": the frozen anchor (Weight 0.2117, Grit 0.6496, Fold 0.4762, Focus 0.1078, Metal 0.3722, Metal Ratio 2.983, Register 0.7205 / -0.1576, Tone 0.1679 = 190.9 Hz, Glide 70, Release 160, legato on, Length 1000).

## Open
Test 38's verdicts on Register were mixed (very nice on elastic legato, boring on Truth): it is an option, not a default. Whether it should reach D, F and C stays undecided until it has been used.
