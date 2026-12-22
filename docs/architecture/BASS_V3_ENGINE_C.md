# Bass V3, engine C (triangle / square) in production

Step 5 of the engine bank. Index 3 of the Engine row.

## Engine
The same two-cell TPT low-pass, key-tracked cutoff with a decaying sweep, 8x oversampling and tail as engine D (`SawPulseVoice`, `Source/BassDDsp.h`), with a triangle instead of the saw and a square (pulse width 0.5) instead of the pulse: `x = (1 - Square) * triangle + Square * 0.8 * square`. Two controls were added to the shared voice: `keyTrack` (D keeps 0.56 by default, bit-exact) and `triangle`. No Sub Lock, no refit: C's lab parameters (cut, ktrack, res, famt, fdec, mixC, dec, rel) map one to one on the six rows plus Speed.

## Rows on C
Weight Cutoff (50 Hz * 60^u), Grit Sweep (3 u octaves), Focus Square (lab mixC = u), Fold Resonance (0.8 u), Metal Key track (1.2 u; the lab anchors use 0.43..1.0), Speed sweep time. Instability is hidden (no pulse width). Accent Open: cutoff up to +2 octaves; Accent Square: pushes toward the square (same constants as D), both fading with Accent Decay. Tone, Decay, Release, glide, legato are the frame's.

## Checks
- Lab vs production on the two illbient anchor phrases (`arch_engine_production_check.py C anchor2|anchor5`, hold untrimmed): waveform correlation 0.98 / 0.99, ladder H2-H8 0.6 / 0.9 dB, long-term spectrum 1.3 / 1.5 dB, click +1.5 / -1.2 dB.
- Level: with resonance 0.8 C is loud (gain 3.5 gave peaks +9 dB). `kEngineCGain` = 0.8: C Illbient peak -3.9 dB / RMS -11 dB, Primitive -6.3 / -17, Babylon -6.6 / -16 on an 8-note phrase (A -4.7 / -9.9).
- A: 14 renders byte-identical; D anchor unchanged; `Tools/check.sh` PASS.
- Onset: as in the lab and on D, the filter and decimation state carries over from the previous note, which gives a faint tick at the start of a note that follows another (4x the first note's HF at the onset on C Illbient). Kept for fidelity; F, which had no such anchor, starts clean.

## Presets
C Illbient, C Primitive, C Babylon (lab settings).
