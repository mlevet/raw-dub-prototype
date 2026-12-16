# RawDub handoff (2026-12-16)

## Status
- Repo `mlevet/raw-dub-prototype`; work branch is local `main` (HEAD `78e92f9`). This doc lives on `docs/handoff-2026-12-16`.
- **Nothing below is committed on `main`.** Uncommitted local files: `CMakeLists.txt` (new `RawDubBabylonKB` target), `Tools/RawDubBabylonKB.cpp`, `Tools/analysis/fdn_reverb.py`, `Tools/analysis/fdn_contract_test.py`, `BABYLON_KICK_BASS.txt`, `demos/BabylonKickBass*`.
- `Source/` untouched. RawDub still has **no reverb** (only `DubDelay`). No app feature was added in this phase; user said not to implement yet.

## Babylon kick+bass reconstruction (0:30-0:46)
- Loop is DAW-sequenced: cycle 3.2247 s = 148.85 BPM, 32 sixteenths of 0.100766 s, grid origin T0 = 30.3965 s.
- Kick steps 0 4 8 12 16 18 20 24 26 28. Bass (step: semitone, length ms; Tune 65.7 Hz): 0:0:237, 4:0:200, 6:+7:245, 14:0:110, 16:-2:83, 18:-5:81, 20:-7:309, 24:-7:214, 28:0:131, 30:0:140.
- V0 (PD bass + fitted kick) was heard as "muffled, not defined". Cause: my fit only covered <400 Hz; above 600 Hz the render was 40-100 dB under the reference.
- A/B/C variants (better kick / FM per-note bass / both): bass band error 31.7 -> 3.7 dB, but accented notes need feedback 0.98-0.99 and cutoff ~3.9 kHz (end of ranges); kick gain only 1-3 dB. User verdict: "not quite it".
- Kick engine limits: amplitude is Attack->flat Hold->exp Decay (reference peaks at ~80 ms then drops hard); pitch sweep is pure exponential (reference holds ~155 Hz for 15 ms); Knock is noise, no pitched low-mid layer.
- Stem caveat: Demucs splits one harmonic-rich bass voice between `bass` and `other`; reference bass = bass+other.

## Bass synthesis limitations (RawDub `BassSynth`)
- Engines Classic/Analog/PD/FM; fixed 3 ms attack, fixed 100 ms release, key-tracked cutoff, no pitch envelope on reference side.
- Grit (accented notes) is 15-20 dB brighter at 0.6-2.6 kHz; harmonics are exact integer multiples of the fundamental (one voice, up to 2-3 kHz). Dry-synth valleys between harmonics are too clean (peak-to-valley 17.0 dB vs 10.3 dB in reference).
- Timbre difference of the dry bass is NOT solved by reverb.

## Reverb investigation (user's hypothesis: metallic reverb colours the bass)
- Harmonic shape follows the note pitch (cross-pitch residual correlation 0.16-0.37 vs 0.57-0.71 same pitch): no strong fixed resonance.
- Reference is near mono during notes (side/mid -30 dB mids, -23 dB highs), wider in rests (-12 to -23 dB). Dry RawDub is mono.
- Narrow 1.0-2.2 kHz lines persist in rests in `other` stem (300-500 ms) while bass stem is dry; not proven (few clean note ends, vocals). Selective-send hypothesis: no sign (two measurable rests only).
- Experiments (offline Python, wet high-passed 250 Hz, dry sub unchanged at -16.5 dB), metrics = peak-to-valley / tail after G2 / tail after F1 (dB re note) / side-mid 3-8k / 0.6-1.5k:
  - reference: 10.3 / -9.5 / -10.4 / -23.2 / -29.7
  - R0 reference bass+other; R1 B dry (17.0 / -83 / -154 / mono / mono)
  - R2 early reflections + comb: 14.6 / -34.5 / -29.9 / -24.3 / -13.8 (no tail)
  - R3 own FDN RT60 0.9: 13.1 / -18.7 / -8.0 / -43.5 / -25.7
  - R4 own FDN RT60 1.8 send 1.4: 10.9 / -8.9 / -1.4 / -36.1 / -17.7 (best spatially, user's pick)
  - R5 R4 on bright notes only: 10.9 / -14.4 / -1.4
  - **R6 Sheet FDN RT60 1.8 flat**: 12.4 / -8.9 / -2.7 / -34.7 / -22.3
  - **R7 same, HF T60 x0.4**: 12.7 / -11.2 / -3.8 / -36.8 / -22.9
  - **R8 RT60 0.9, HF x0.15, send 2.0**: 13.9 / -16.0 / -10.1 / -39.7 / -23.8
- Limits: few metrics; "other" stem holds non-bass material; send 1.4-2.0 means wet exceeds dry in the highs; output vectors are frequency-independent so stereo is too wide in mids, too narrow in highs; no setting hits all targets. R0-R8 only 6.45 s (2 cycles), level-matched to reference (-14.5 LUFS). **Not yet auditioned by the user for R6-R8.**
- Delay lengths (683-1597 samples @44.1k), N=8 and tolerances are arbitrary test stimuli, not Sheet values.

## DSP Integration Sheet (binding rule: only DSP source; `DSP_SOURCE_RULE.md`)
- Location: `~/Downloads/DSP_Integration_Sheet_2026-08-15/` (canonical `audio-dsp-engineering/references/dsp-bible.md`; cards in `.../references/source-cards/`). Not in the repo.
- Used: `REVERB-FDN-001` (§8.3, cross-verified; S021 ch.7, S048 ch.7, S079 ch.33), `REVERB-DIFF-001` (§8.2 Schroeder combs/allpass), `REVERB-PEQ-DECAY-001` (§8.3.3, S162), S483 ch.2 Eqs 2.12-2.14 (induced-norm certificate, LTI only), `DAFX2017-11-FDN-T60-TLS-001`, `SPAT-TV-GBI-001` (Lokki modulation, candidate), `DAFX2018-40-ROOM-RESIZE-001` (heuristic), fixture `POLYLANE_FDN_HADAMARD_FIXTURE_V1.json`.
- Dattorro: only S525 (Beltran DAFx 1999), candidate-correction. Moorer reverberator: absent (Moorer appears only as ASP §45.40 and S480 pitch-sync). Spring: no reverb claim; leads `TF-MODAL-DISPERSIVE-001`, `DAFX2010-PP80-CAND-001` (reproduction pending), `DAFX2018-22-GROUP-DELAY-ALLPASS-001` - all `pending` for production.
- Errata honoured: `S079-CH33-RT60-ENERGY` (-60 dB = 1e-3 amplitude = 1e-6 energy), `S079-CH33-DELAY-MS`. None found for S483/S525/S021/S048.
- Earlier "recommendations" I made from memory (8 lines, Hadamard, RT60 ranges) were NOT Sheet-sourced.

## Pending decisions / next experiments
1. User listening verdict on R6/R7/R8 vs R0/R4 (what is missing: metallic colour during note, rest ringing, width, attack grain?).
2. Decide whether RawDub gets a shared reverb (send per instrument, default 0, ids appended, dry sub via HP on send input, delay-like minimalist UI: t60, HF ratio, fc, send). Do not implement before approval.
3. Frequency-dependent stereo (output vectors) and early reflections in front of the FDN; test per-band damping with modulation (SPAT-TV-GBI-001) - needs time-varying stability tests.
4. Spring character: dispersive allpass/modal bank (pending) - offline test first.
5. Bass timbre: accent grit still unmatched; consider what existing engines cannot do (per-note filter/FM at range ends, release/attack fixed). Kick: amplitude shape and pitch S-curve limits.
6. Option B (new minimal original track built like Babylon) only after A is understood.

## Paths (local machine)
- Repo: `~/PycharmProjects/RawDubPrototype`; scripts `Tools/analysis/{fdn_reverb,fdn_contract_test}.py` (run `~/.venvs/rawdub-analysis/bin/python -I`; contract test = 52 pass, 0 fail, 2 report-only), `Tools/RawDubBabylonKB.cpp` (target `RawDubBabylonKB`), notes `BABYLON_KICK_BASS.txt` (full findings), demos `demos/BabylonKickBass*`.
- Audio: `~/Music/RawDub Analysis/reverb_tests/R0..R8*.wav`, `.../comparison/` (iteration 1, 01-06), `.../comparison_v2/` (V0, A, B, C and solos), stems `.../stems/{babylon,nomadix}/`.
- Analysis scripts copies: `~/Music/RawDub Analysis/kb/` (rv*.py, r4v2.py, r4exp.py, ...); originals in the session scratchpad (may be cleared).
