# Bass V3 engine D (saw / pulse subtractive), production port (2026-12-22)

Source of the sound: lab arch 4 (`Tools/RawDubArchLab.cpp`), the engine behind the "fascinating" Truth sub (anchor `D_truth_fascinating`), Babylon and Prowling. Code: `Source/BassDDsp.h` (`bassv2::SawPulseVoice`), mapping in `Source/BassV2Mapping.h`, dispatch in `BassVoice::runTick`.

## What it is
A saw and a pulse mixed, two cascaded TPT state-variable low-passes (24 dB/oct, Q 0.541 and 1.307 x (1 + 4 Res)), cutoff with key tracking (fixed exponent 0.56, reference 60 Hz) and a decaying filter-envelope sweep, pulse width with its own 100 ms decay. Generated at 8x, decimated with the same halfband chain as engine A, then the 25 Hz high-pass. **No Sub Lock**: the lab anchors of D and C were made without it. The engine knows nothing about a bass: it receives a pitch, the note age and its own controls; the frame (envelope, glide, legato, Tone, gains) is outside it.

## Controls (the same seven rows, read by engine; picking D relabels them)
| Row (A name) | On D | Range |
|---|---|---|
| Weight | Cutoff | 50 Hz .. 3 kHz, log (`dCutoffHz`) |
| Grit | Sweep | 0 .. 3 octaves of filter envelope |
| Focus | Pulse | 0 = pure saw .. 1 = pure pulse |
| Fold | Resonance | 0 .. 0.8 |
| Metal | Width | pulse width 5 % .. 50 % |
| Instability | Width sweep | 0 .. 0.3 extra width at the note start |
| Speed (ms) | Sweep time | 20 .. 500 ms |
Metal Ratio is hidden on D.

## Accents on D (2026-12-22)
The two accent amount rows are renamed and act on D: **Accent Open** (A: Accent Metal+Fold) lifts the cutoff by up to 2 octaves at the start of an accented note, **Accent Pulse** (A: Accent Focus) pushes the Pulse row up by up to 0.6 (saw toward pulse); both fade with **Accent Decay** (same envelope and carry-over as A). Constants `kAccentOpenOct`, `kAccentPulse` in `BassVoice.h`, to be tuned by ear. Amounts at 0 leave an accented note identical to a plain one (tested). The value box shows Hz / oct / % and accepts them typed.

## Frame additions (any engine, defaults keep A bit-exact)
`Decay` (dB/s, 0 = flat hold) and `Release` (20..400 ms, default 100): the lab's `dec_db_s` and `rel_ms`, which the D anchor needs (24 dB/s, 118 ms). A legato retrigger restarts the hold, so it also restarts the decay (the lab continues it); the D anchor has no legato.

## Evidence (Tools/analysis/arch_d_production_check.py)
Anchor notes played through the production voice with the anchor's own parameters (mapped to rows), against the frozen lab render: harmonic ladder H2-H8 0.2 dB, long-term spectrum 0.2 dB, onset click +0.4 dB, crest +0.3 dB, waveform correlation 0.979 (not 1: fixed key tracking 0.56 vs 0.541 in the fit, 8x vs 16x). The first version reset the filters at every note and lost 6-10 dB above 320 Hz and the onset click: the lab keeps the filter state across notes and only restarts the phase, so does the port.
Level: `kEngineDGain` 3.5 (D crest 8.4 dB vs A 4.2 on the same notes; D peaks about 2 dB below A; equal RMS would reach -2 dBFS). To be judged by ear.
Extremes (every row at 1) reach a peak near 4.7 (resonance 0.8), as the lab: D is linear on purpose.

## Presets
`D Sub` (the Truth anchor), `D Round` (Babylon reduced refit), `D Reso` (Prowling reduced refit), all through `BassV2Mapping.h`.

## Open
Tone on D works (same post low-pass); engines F and C reserved (indices 2 and 3).
