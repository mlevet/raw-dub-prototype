# Bass reference families: listening summary (blind tests 20-36, 2026-12-20/22)

Status: **study notes, not decisions.** One listener, one passage per reference, two files per test at most. Nothing here changes production DSP, the interface, the project format or goldens. Reference audio and renders stay local (`~/Music/RawDub Analysis/`, never committed). Companion documents: `BASS_SYNTHESIS_COMPARISON.md` (seven architectures A-G), `BASS_COMMON_OSCILLATOR_STUDY.md` (tests 12-19), `BASS_V2_REFERENCE_STUDY.md` (families and measurements).

Architectures in the lab: A Bass V2 (current), B improved V2 (register mechanism), C triangle/square subtractive, D saw/pulse subtractive, E two-operator PM, F additive, G hybrid sub+layer. Lab code: `Tools/RawDubArchLab.cpp`, scripts `Tools/analysis/arch_*.py`.

## 1. Method

Each file holds the reference (sound 1, not judged) and four candidates, level-matched on active RMS, one second of silence between sounds, no limiter, one common trim per file. Two files per test with the same sounds in opposite orders (a rotation, not a full Latin square). The listener describes sounds freely; the key is opened only after the verdict on a file. Rules kept from earlier rounds: first-position bias (9/10 in earlier tests) means a consistent ranking along positions is not evidence; contradictory verdicts across the two files are reported as contradictions, never tallied.

## 2. Results by reference

| Reference (family) | Test | Result |
|---|---|---|
| Warming, Heights (near-sine) | 20, 21 | F closest to the reference in every file where proximity was stated, "un peu simple, moins de puissance". A has a stable "Kitachi" character (clicks, crackle). E irregular. All candidates lack weight and authority. Applying the reference's level contour to A and F (test 21) did not help: F with contour was less clean, A kept its character. |
| Truth Dub (even-rich thump, onset pitch fall) | 22 void, 23 | Reference replaced by the listener's own cleaned stem (see 3.1). F close to the stem and powerful in both files, A good attacks but "basse électrique" timbre in both, D soft in one file and "proche mais manque de puissance" in the other, B contradictory. |
| Nomadix (even-rich) | 25 | Listener's own separation. A "Kitachi/basse électrique", less body and power (both files). F, D, B contradict each other across the two files; the best-rated sound sat at position 4 in one file and position 2 in the other. No winner. Timing is fine; F is too flat and sustained compared with the stem's level contour (above -12 dB 94 % of the time against 70 %). |
| Way Down in Babylon (odd-led, staccato; proxy for High Rise) | 27, 28 void, 29 | With the corrected timing (test 29): A and B bad in both files; D good in both ("vraiment convaincant", then "pas mal, moins précis"); F contradictory ("se dégrade", then "bien mieux"). D and F are the two that hold, order undecided. Test 27 (early, over-long notes) gave the opposite picture (F alone good, D soft): the timing error penalised D. |
| Kitachi In Dub (odd-led, staccato) | 24, 30 void | Not usable: the bassline starts with the same note repeated several times, glued; the transcription played one long note (see 3.2). The "ondulation" heard in A and C was most probably the stem's repeated attacks missing from the renders. Test 30 (auto split at envelope dips) was rejected by the listener before listening. |
| Prowling Lion (Disciples; even-rich, legato line, ladder H2 -8 dB, H3 -14.5 dB; listener's own "basse" extraction) | 31, 32 void, 33 rejected, 34 | After four transcriptions (see 3.2) the line was a grid of 0.231 s, 32 steps, cycles of four (three low notes of about 39 Hz re-triggered, then one at 46 Hz; two cycles go 39, 46, 58, 46), legato only on pitch changes. Test 34: **F "assez fidèle et efficace" (file 1, position 4) and "un peu mieux" (file 2, position 3)**; D loses power and attack on the high repeated notes in both files; A is thin ("manque de corps et de basse", "rachitique mais régulier") in both; B contradictory. The listener: "notre meilleur candidat était dans le fichier précédent" (F), and the transcription is "bien améliorée". |
| TNT Roots, Hail Yahweh Almighty (serpentine legato line, listener's kick-subtracted "basse" extraction, 15 s) | 35 void, 36 | 36 notes, all legato, three main levels (about 39, 44, 52 Hz) plus short low notes at 29-31 Hz (the listener first called them pitch falls, then corrected: they are notes). Test 36: **F is the only sound validated in file 1 (position 2) and the best in file 2 (position 5, "moins bon que le 2 du premier fichier")**; B "tout à fait sourd"; A "clics, manque de puissance"; D "bof malgré un son intéressant". The transcription is "toujours pas parfaite" (location unknown). The test-35 verdicts (dips absorbed, wrong) also pointed to F. |
| High Rise | none | Stem contaminated (1-4 kHz at -26 dB re bass); Babylon used instead (same musicians). |

Cross-family pattern, with the caveats above: F is most often the closest or crispest (near-sine, Truth, Babylon in one file), but dull or dry in some files (Nomadix, Babylon "un peu sec"); A is a distinct character (Kitachi / electric bass: strong attacks or clicks, less body) and was never the most faithful; D improves strongly once timing is right; B and C show nothing stable. **No architecture wins everywhere**, which fits the earlier design remark that the bass need not unite all qualities and could move between them through parameters.

## 3. What the study got wrong first (and what it taught)

3.1 **Reference quality.** The Demucs stem of Truth (excerpt at 58.7 s) was judged "très mauvais" by the listener. The listener's own versions are the same Demucs stem with a sharp low-pass around 400-500 Hz (500-1000 Hz band at -115 dB instead of -64 dB) and come from a different passage (34.35 s, correlation 0.996 with the stem), so the old renders did not even play the same notes. Before building a package: listen to the reference, or ask for the listener's cleaned stem.

3.2 **Transcription errors dominated several verdicts.**
- Nomadix: the earlier note list (204 accent-based notes) misses 45-50 % of the active envelope; replaced by a pyin-based tracker on the listener's separation.
- Babylon: the first tracker put note starts at the centre of the 100-130 ms dips between notes: starts 40-77 ms early, ends up to 150 ms late, rests filled; also a short 98 Hz note had been merged into the preceding 65 Hz note. After correction the envelope correlation with the stem rose from 0.61 to 0.86 and the fit objective from 11 to 5.7 for the same F parameters; D moved from "mou" to "convaincant". `Tools/analysis/babylon_track.py`, `babylon_refine.py`.
- Kitachi: repeated glued notes transcribed as one long note; automatic splitting did not recover what the listener hears. `timing_check.py` shows Kitachi (other notes), Truth and Nomadix have no onset offset.
- Prowling Lion took four attempts. 44 notes from envelope dips and pitch jumps gave "la cavalcade" (test 31); legato playing gave "moins la cavalcade, toujours pas ça" (32); the listener then supplied the structure in one phrase ("1 2 3 4 1 2 3 4"), which a grid fit (0.231 s) confirmed and which gave "beaucoup mieux" (33); the last defect was that same-pitch legato notes do not re-trigger in the voice, so three repeated notes played as one long note (34 fixed it). The decisive information came from the listener's description of the musical structure, not from any measurement. Articulation depth (dip before each onset: stem 14-15 dB, renders 19-22 dB when detached) was a useful diagnostic but did not find the grid.
- TNT Roots: the listener's statements "no identical repeated notes in a row" and "the low dips are notes" corrected the segmentation; the first answer ("pitch falls") was a mistake of the listener, caught and reversed after listening.
- Metrics cannot judge this: envelope correlation, band shares and even a modulation-depth match (17-18 % in the stem) did not predict whether a transcription was acceptable. Only the listener knows the line.

3.3 **Fit bounds hide problems.** F on Babylon sat at its envelope bounds (decay 24 dB/s, release 40 ms) with the wrong note timing; sliding the bounds would not have found the timing error.

## 4. What is established, contradicted, open

Established (more than one file, same direction):
- A keeps a recognisable Kitachi / electric-bass character across near-sine, Truth, Nomadix and Babylon, with strong attacks or clicks and less low-end body.
- Sweep duration is a near-switch between kick and dub (tests 14-16, earlier document); it is not the lever for near-sine or odd staccato references.
- Reference level contour (test 21) is not the missing ingredient for near-sine bass weight.
- Timing and note placement of the transcription matter more for perceived fidelity than the architecture differences in Babylon.

Contradicted or unresolved:
- Best architecture per family: no stable winner on Truth beyond F/A, none on Nomadix, D vs F open on Babylon.
- Why every candidate lacks weight/authority on the near-sine references (band shares match within about 1 dB at 40-100 Hz; reference crest factor is 1.5-2.4 dB higher with a soft onset).
- Kitachi: nothing can be concluded until the repeated-note transcription is made by hand from the listener's description.

## 4b. Lessons and proposed decisions for the Bass V2 synth (to be decided with the listener)

These are proposals drawn from tests 20-36; none is implemented or decided.

Lessons:
1. **Two families of references work out the same way.** On Truth (even-rich thump), Prowling Lion (even-rich legato) and TNT Roots (serpentine legato), the additive-type sound F was judged the most faithful and powerful in both files of each test, in different positions (so not an order effect), and was also the closest on the fit objective (TNT 4.4 against 6.7-8.1; Prowling 4.5-4.8 against 4.1-5.9 and 10.3). On near-sine references F is also the closest but "un peu simple". On odd-led staccato bass (Babylon) D, not F, held; Kitachi is unresolved.
2. **A (the current Bass V2) keeps one character**: strong attacks or clicks, a plucked / electric-bass colour, less low-end body and power ("rachitique", "manque de corps et de basse"). It was never the most faithful of the four on any reference. Useful as a voice, not as the universal one.
3. **B (register mechanism) and D are unstable**: B alternates between "plus grave" and "sourd" or "manque de puissance sur les aigus"; D loses power on high repeated notes (Prowling) but is the best on Babylon.
4. **Weight and power in the low register is the recurring complaint** about every candidate except F, and on the high notes of a line (46-58 Hz) for B and D.
5. **No single architecture serves every family**; the listener's aim is versatility within one instrument ("une certaine versatilité via cet instrument bass").

Decisions D1-D5 were **accepted by the listener on 2026-12-22** (still study-level decisions: no DSP, interface or format change has been made; each implementation step will be proposed separately):
- D1. Treat Bass V2 as having **at least two voices**: the current plucked / staccato voice (A) and a body voice for legato, even-rich lines (F-like, additive harmonic ladder with a controllable H2/H3 balance). Open question: voice switch, morph slider, or a "Body" control that moves the existing engine toward it.
- D2. Before touching the DSP, **characterise what F has that A lacks** on the three even-rich references: harmonic ladder (H2 -8 dB, H3 -14.5 dB on Prowling), steady low-end energy, no onset click. Then check whether the existing Weight, Fold or Focus controls can reach it.
- D3. **Odd-led staccato (Babylon, Kitachi, High Rise) is a separate target** where D (saw/pulse subtractive) held; do not design the legato voice for it.
- D4. **Do not use B's register mechanism as a general solution** until it is judged on a transcription the listener has accepted.
- D5. **Method rule for any future reference test:** the listener approves the transcription (structure of the first bar in one phrase, count of repeated notes, whether low dips are notes) before any fit or render; same-pitch legato notes need an explicit re-trigger; check articulation depth against the stem.

Not decided and not tested: the onset pitch fall within notes (stem about 1.2 semitones start to end on Prowling; only B reproduces it, F, A and D play straight notes), kick and percussion reference work (TNT Roots uses the non-subtracted version for that), and Nomadix level contour.

## 5. Limits

One listener; one passage per reference; at most two files per test (so position effects can be reduced, not excluded); level matching on active RMS is not equal loudness; fits are single parameter sets per phrase; tests 22, 24, 26, 28, 30, 31, 32, 33 (rejected) and 35 are void for the reasons above and kept only for the record.

## 6. Suggested next steps

1. Kitachi: the listener writes the note structure of the first bar (count, rhythm, rests); transcribe by hand, refit, new package.
2. Babylon: a dedicated D vs F test (both orders) to settle the order.
3. Near-sine and Truth: re-check the transcriptions with `timing_check.py` before any further listening; Truth passed, near-sine not yet re-checked.
4. Nomadix: a test where the candidates follow the stem's level contour more closely (softer falls between notes), since timing is fine and the shape is the mismatch.
5. Whatever is learned should feed Bass V2 parameter ranges only after a verdict that survives a transcription the listener has approved.

## 7. Files and data (local)

Fits: `~/Music/RawDub Analysis/bass_v2/architecture_comparison/measurements/fits/{truthg,nomadix2,babylon2,babylon2_before_refine,kitachi_split,prowling,prowling_detached,prowling_44legato,prowling_grid_alllegato,tnt,tnt_dipsabsorbed}.json`. Literals: `references/analysis/{prowling,tnt}/literal_A*.json` (earlier versions kept as `literal_A_44notes`, `_detached`, `_alllegato`, `_dipsabsorbed`), grid in `references/analysis/prowling_grid.json`. Keys: `answer_key/blind_test_{20..36}_key.json` (26, 30, 31, 32, 33 never opened; 35 opened for the decoding only after the listener's verdicts). Packages: Desktop `RawDub Blind Test 20-36`. Prowling and TNT scripts: `Tools/analysis/arch_prowling*_test.py`, `arch_prowling_run.py`, `arch_prowling_fall_run.py` (stopped, unused), `arch_tnt_run.py`, `arch_tnt_test.py`, `arch_tnt2_test.py`. Scripts: `Tools/analysis/arch_family2_test*.py`, `arch_truthg_run.py`, `arch_nomadix2_run.py`, `nomadix_track.py`, `arch_babylon2_run.py`, `babylon_track.py`, `babylon_refine.py`, `arch_babylon4_test.py`, `arch_babylon_fbody_test.py`, `kitachi_split.py`, `timing_check.py`. Python: `~/.venvs/rawdub-analysis/bin/python -I`. Everything is uncommitted.
