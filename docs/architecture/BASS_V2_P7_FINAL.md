# Bass V2, stage P7: presets, gain staging and wrap-up (2026-12-18)

## Final state of Phase B (branch `bass/p3-cutover`, stacked on `bass/p2-skeleton`, `bass/p1-benchmark`, `bass/b0-e1-e2-grit` over `main`; nothing pushed)

| Stage | Result | Docs |
|---|---|---|
| P1 | C++ benchmark, 0.16 to 0.65% of a core | BASS_V2_P1_BENCHMARK.md |
| P2 | 16-entry table, tapers, 16 lanes | production plan section 10 |
| P3 | BassVoice replaces BassSynth, format 3, UI, presets, demos, 4th-order 25 Hz high-pass, +6 dB | BASS_V2_P3_CUTOVER.md |
| P4 | continuous DRAW: the six timbre rows are control-grid lanes read by the voice; lanes do not cut render chunks, so other voices are unchanged | BASS_V2_P4_DRAW.md |
| P5 | Settle/Speed, accents G3/G4 with Decay, carry-over | BASS_V2_P5_ARTICULATION.md |
| P6 | lane robustness at 44.1/48/96 kHz | BASS_V2_P6_LANES.md |
| P7 | presets with accents (Edge = G3, Bite = G4), gain validation, this note | this file |

## Gain staging (D6) on the final build, 40 s dry renders through the real engine and master `tanh(0.9 x)` (`Tools/analysis/p3_gain.py`, output in `~/Music/RawDub Analysis/bass_v2/P7/final_gain_report.txt`)

| Demo | pre-master mix peak | post-master mix peak (old bass) | bass solo peak / RMS, post-master (old bass) | kick line change, worst hit |
|---|---|---|---|---|
| Steppers149 | +1.5 dBFS | -2.0 (-2.2) | -9.9 / -15.1 (-9.8 / -15.3) | -0.40 dB |
| Rockers96 | +4.7 | -0.8 (-1.2) | -6.6 / -14.8 (-7.4 / -15.4) | -0.11 dB |
| Roots76 | +4.6 | -0.8 | -6.4 / -12.4 | -0.19 dB |

D6 criteria: (ii) kick line change below 1 dB: met (at most 0.40 dB). (iii) bass not quieter than the old one at equal Volume: met (peak within 0.1 dB or louder, RMS 0.2 to 0.6 dB louder). (i) "peak before the master at or below 0 dBFS": **not met, and not met before the change either**: the demos' other voices already sum above 0 dBFS before the master (the old Steppers149 post-master peak of -2.2 dBFS corresponds to about +1.1 dBFS before it); the new bass raises the post-master peak by 0.2 to 0.4 dB. The master stage stays the soft `tanh`; no limiter, pumping or dynamic compensation was added. Global gain staging of the mix is therefore a mix-level question (the demos' `trimMix`), not a bass one. The voice gain stays one constexpr (`BassVoice::voiceGain`, E9 gain + 6 dB).

## Baselines

Unchanged since the re-record of the P3 changes (`309b01a`): P4 to P7 leave all nine golden renders and the block-size baseline bit-identical (defaults: Settle 0, accent amounts 0; demos unchanged). The Linux golden is stale for the Bass change (no Linux machine here).

## Still open

- D7 (accent carry-over against cut at note end) and D9 (extra 0.5 to 2 ms smoothing): the user's listening verdicts (files `E9d/wav`). Implemented as carry-over, no extra smoothing.
- Settle, Speed, the accents and the new presets have been tested, not listened to in the app.
- Not tested: x86; the real-time thread in the running app beyond the 6 s launch smoke; denormals (flush-to-zero); sample rates other than 44.1/48/96 kHz; notes below about 18 Hz are attenuated by design.
- The Linux golden. The E7 click/zipper numbers on the C++ lanes. CPU of the full engine with six lanes in the app (P1 measured the voice alone).
- The old tag `bass-engines-final` keeps the retired engines; nothing else references them.
