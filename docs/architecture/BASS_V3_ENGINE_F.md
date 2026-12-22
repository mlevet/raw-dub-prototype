# Bass V3, engine F (additive) in production

Step 4 of the engine bank (see BASS_V3_INTEGRATION_PLAN.md). Index 2 of the Engine row.

## Engine
Eight sine harmonics of the fundamental, generated at 8x with a rotation recurrence, then the common tail (`Source/BassTail.h`, extracted from D: three halfband stages and the 25 Hz high-pass; D is bit-exact after the extraction). No Sub Lock (as in the lab). Per harmonic k: amplitude `-tilt*log2(k)` dB, a 4th-order rolloff on the harmonic ladder (cutoff `ro_hz * (f0/60)^roK`), even harmonics scaled by `evenDb`, and for k >= 2 a 10 ms rise after `hiDelay` then a decay of `hiDecay*(k-1)/7` dB/s. Code: `Source/BassFDsp.h`; mappings `BassV2Mapping.h` (f*).

## Rows on F
| Row | F reading | Range |
|---|---|---|
| Weight | Tilt | 0..40 dB per octave of harmonic number |
| Grit | Even | -30..+6 dB on harmonics 2,4,6,8 |
| Focus | Hi decay | 0..40 dB/s |
| Fold | Rolloff | 100 Hz..3 kHz (log) |
| Metal | Hi delay | 0..200 ms |
| Instability | Rolloff track | 0..1 |
Metal Ratio and Speed do nothing on F (Metal Ratio is hidden). Accents: Accent Open lifts the rolloff up to +2 octaves, Accent Bright lowers the tilt by up to 8 dB (`kAccentOpenOct`, `kAccentBrightDb`), both fading with Accent Decay. Tone, Decay, Release, glide and legato are the frame's.

## Checks
- Lab vs production (`Tools/analysis/arch_engine_production_check.py F <ref>`, hold left whole with `GATE_TRIM=0`): harmonic ladder H2-H8 0.0 dB, long-term spectrum 0.7 dB (Prowling), click +1.2 dB. With the hold trimmed by 3 ms a legato note starting exactly at the previous hold's end becomes a retrigger in production: the check, not the engine.
- Level at gain 1.0 on a 8-note phrase: RMS -11..-13 dB, peaks -4..-6 dB (A: -9.9 / -4.7, D: -13.7 / -4.2). `kEngineFGain` = 1.0.
- Tests in RawDubTests: index, mappings, determinism and bounds, tilt/rolloff darkness, Hi delay, Accent Open, presets. A renders (14 files) byte-identical; `Tools/check.sh` PASS.

## Presets
F Truth, F Babylon, F Prowl, F TNT (reduced refits). Not refitted again.
