# Five new bass references vs Bass V2 (2026-12-19)

> **Erratum (2026-12-19).** Superseded in part by `BASS_V2_ENVELOPE_REGISTER_STUDY.md` §0: the Truth Dub 86.4 Hz group is the 43.2 Hz fundamental with H2 ≥ H1 (the 22 dB register claim is withdrawn); the Kitachi consensus mixed a sustained and a staccato section; the decay slopes are unreliable; the pitch-dependent ladder recommendation rests on High Rise and Kitachi only.

Scope: musical and sonic analysis of five recordings, and an assessment of the **current production engine** against them. No production code, interface, preset or project was changed. Nothing was committed or pushed. All audio (stems, excerpts, engine renders, spectrograms) stays in `~/Music/RawDub Analysis/bass_v2/references/` (outside the repository). This document holds only numbers and prose.

Labels: **[M]** measured, **[D]** derived from measurements, **[I]** musical interpretation, **[H]** speculative hypothesis. No synthesizer or synthesis method is inferred from spectral resemblance.

## 0. Method and limits
* Sources: `Mixman Feat. D. Maximillian - Truth Dub.mp3` (239 s), `FISH & GOAT AT THE CONTROLS - Dub Warming (1).mp3` (391 s; the file without "(1)" is also in Downloads, 44.1 kHz, same length, not used), `Higher Heights.mp3` (230 s), `Kitachi - Kitachi In Dub (Iration Steppas Remix).mp3` (329 s), `HIGH RISE VIBRATIONS - IRATION STEPPAS.mp3` (773 s, analysed in full). Originals untouched; decoded copies in `references/src/`.
* Stems: Demucs htdemucs, CPU (as in the Babylon study), in `references/stems/`. Demucs writes 44.1 kHz while the sources are 48 kHz; `ref5_lib.load` resamples stems to the source rate (an early mix-up of the two rates was found and fixed before any result below).
* **Stem reliability [M]:** below 220 Hz the bass stem and the original agree sample-for-sample in the passages checked (overlay of both, Truth Dub 41-43 s). Above 150 Hz the stems drop content (Kitachi: upper-register synth lines present in the original are mostly missing from the bass stem). All harmonic ladders below are from the stem and are valid for H1..H5 at these pitches; H6+ are near the stem noise floor. The drums stem contains almost no sub energy in Truth Dub, Higher Heights, Dub Warming and Kitachi, so "kick vs bass" cannot be separated by stems there (see section 1).
* **Measurement artefact to remember [M]:** narrow-band harmonic envelopes of a 40-60 Hz fundamental respond slower than those of H2/H3, so "H2 re H1" looks large in the first 20-40 ms of any note. The same effect appears in RawDub renders analysed with the same chain (`ref5_compare.py`), so reference-vs-engine comparisons below use the **same chain on both**; absolute onset ladders should not be read alone.
* Tempo and grid: refined on 60-200 s of bass onsets (comb fit, 0.005 BPM steps). Pitch: spectral peak with parabolic interpolation on the steady part of each note; pitch tracks from the analytic signal of the band around the fundamental.
* Tools (scripts only, in the repository): `Tools/analysis/ref5_lib.py, ref5_analyze.py, ref5_summary.py, ref5_sound.py, ref5_transcribe.py, ref5_plot.py, ref5_sections.py, ref5_families.py, ref5_fit.py, ref5_recon.py, ref5_compare.py`. They reuse the Babylon environment (`~/.venvs/rawdub-analysis`, Demucs) and `RawDubBassParity`.
* Not done: a DSP Integration Sheet source lookup for new mechanisms (this study proposes none; where a mechanism is named below it is as a **hypothesis to test**, and the Sheet's source rule applies before any production change).

## 1. Per-recording analysis

### 1.1 Mixman feat. D. Maximillian: Truth Dub
* **Tempo/grid [M]:** 140.13 BPM (bass onsets and low drum onsets both fit; the feel is half-time, one big drum hit per 2 beats). Pattern period 3.43 s = 2 bars. Onset residual to the 16th grid: 10-90 % = -32..+23 ms, 11 % of onsets are more than 1/3 step off the grid: the bassline is **played or humanised, not quantised**.
* **Pitch vocabulary [M]:** three pitch groups: 38.0 Hz (about D#1), 42.5 Hz (E1/F1: 42.3 and 43.3 Hz both occur), 86.4 Hz (octave of the tonic). Intervals: roughly a whole tone down (38.0), the tonic, and the octave up. Register 38-86 Hz. Transcription of one consensus bar (steps of a 16th, presence over 14 cycles): step 0 oct 86.4 (0.83), 4 tonic 3.8 steps long (1.00), 8 oct (0.92), 12 tonic (1.00), 14-16 the 38 Hz figure (0.4-0.7), 20 38 Hz (1.00), 24 and 28 tonic (0.9-1.0). Cycle-to-cycle identity is only 0.06-0.46: **the line varies from one repeat to the next** (uncertain: notes that look different may differ only by pitch bend, see below).
* **Notes [M]:** median duration 228 ms, median inter-onset 404 ms, duty 0.70, 4.8 notes per bar, gap median 71 ms. First bass note at 34.0 s; from there the bass stem sits at -11.1 dBFS (spread 0.4 dB) for three minutes. Drums enter fully at 48 s. 78 % of the track energy is below 150 Hz.
* **Sound [M]:** steady ladder (tonic): H2 -3.6, H3 -20.6, H4 -23.6, H5 -32, H6 -38 dB re H1: **H2 is almost as strong as the fundamental**, even-dominant, a "thick/boomy" bass. The 86.4 Hz notes are nearly sinusoidal (H2 -25.7, H3 -37); the 38 Hz notes H2 -7. Inharmonic fraction -48..-67 dB (very harmonic); the F2 cluster -3 dB is contamination of those windows. Stereo: bass stem 25-150 Hz L/R correlation 0.96, side/mid -17 dB (not mono, but narrow).
* **Pitch behaviour [M]:** many notes start 100-180 cents high (46 Hz) and fall to 42 Hz within 40-70 ms (tonic notes); the 43.3 Hz notes and the octave notes show no fall. At 34-36 s (first bass entry) the falls start near 60 Hz.
* **Envelope [M/D]:** rise to the peak in about 60-100 ms on the narrow-band measure (the engine is 40 ms on the same chain, so the reference attack is about 2x slower [D]); a slow decay of about 6 dB over 500 ms on long notes, then an abrupt stop. H3 re H1 falls 7 dB between 10 and 100 ms after the onset where the static engine render shows 0 dB: the only reference with a measurable (mild, short) spectral evolution within a note [D].
* **Passage 0:34 onward [I]:** depth and density come from H1+H2 together (the second line at 85 Hz is nearly as strong as the 42 Hz line), constant level, a note every 0.4 s on average, about 70 % duty. "Pressure" is a constant-level, dense, even-rich sub, not a transient.
* **Bass vs kick [M/I]:** the drums stem has no separable sub; the low register rhythm is the bass itself. Whether a kick is hidden in the bass stem cannot be decided by stems.

### 1.2 Fish & Goat at the Controls: Dub Warming
* **Tempo/grid [M]:** 123.90 BPM, onset residual +-8 ms (10-90 %), 0 % off grid: **sequenced**. Pattern 4 bars (identity 0.76-0.83 over 5 cycles, i.e. the same line with small variation), 8 bars similar.
* **Pitch vocabulary [M]:** 66.4 Hz (C2, the root, 56 notes in the consensus window), 78.6 Hz (D#2), 58.8 Hz (A#1) and, rarely, 46.3 Hz (F#1, 24 notes in the whole track). Intervals: root, minor third above, whole tone below, plus a rare drop of a major third below A#1. Register 46-79 Hz. All pitches read 15-25 cents above equal temperament at A=440 (consistent offset: a reference of about A=444 or a tape/clock offset [H]).
* **Notes [M]:** 839 notes, 4.4 per bar, median duration 234 ms, duty 0.97, gap median 9 ms: nearly **continuous, legato-sounding steps** with re-articulation dips of 8-20 ms. Two note lengths: 1.9 steps (232 ms) and 4-8 steps. Pitch changes are abrupt steps (no glide in the tracks: steps of less than 20 ms).
* **Sound [M]:** ladder H2 -29.7, H3 -36.4, H4 -52.8 dB: a **near-sine with a little H2/H3** at all three pitches (58.8: -28/-35; 78.6: -31/-38). Stereo: bass 25-150 Hz fully mono (corr 1.000, side -39 dB).
* **Envelope [M]:** plateau notes with a 15-20 ms rise and an abrupt end (gate-like; same rise as the engine on the same chain). Level within a note drifts by 1-3 dB.
* **Passages [M]:** the bass starts at 0:15-0:16 and then repeats unchanged for 6 minutes (block statistics identical to 0.1 dB). 3:48-3:56 (228-236 s): the line drops to F#1 (46 Hz, one of the very few places in the track) at 229.3-229.7 s while the drums stop at 230 s, then at 236 s a synth stack (200-330 Hz) enters over the same bass. Roundness [I] = near-sine, no gaps, abrupt-but-clean pitch steps; fluidity = duty 0.97 and a stable level, not slides.
* **Bass vs kick [M]:** drum onsets are at 0.24 s spacing with little sub; bass and drums are two separate rhythms; no kick-bass collision measurable.

### 1.3 Higher Heights
* **Tempo/grid [M]:** 131.815 BPM, residual +-15 ms, 0 % off the 16th grid. Pattern 3.64 s = 2 bars; consensus window of 4 bars (identity 0.35-0.54): a two-bar idea with variations every other bar.
* **Pitch vocabulary [M]:** 46.4 Hz (F#1), 92.7 Hz (F#2) and a rising **three-step figure inside one note**: 69.5 Hz (C#2) for about 200 ms, 82.5 Hz (E2) for about 200 ms, 92.7 Hz (F#2), with transitions of about 40 ms. Intervals: +7 semitones from F#1, then +3 and +2 (C#-E-F#), the octave of F#1 as the arrival note. Register 46-93 Hz.
* **Notes [M]:** 2.7 per bar, median duration 541 ms, duty 1.00 (legato: gap median 4 ms), the 3-step figure is 700-900 ms.
* **Sound [M]:** the purest of the five: ladder at 46.4 Hz H2 -23.8, H3 -34, H4 -53; at 92.7 Hz **H2 -41.5, H3 -47, H4 -60**. Inharmonic fraction -31 dB. Stereo: bass stem mono (corr 0.999). Level: the 46 Hz notes are 3 dB louder than the 83-93 Hz notes (lvl -0.5 vs -3.6 re the 98th percentile).
* **Envelope [M]:** rise about 40-70 ms (2x slower than the engine on the same chain), then a continuous decay of about 10 dB over 700 ms **that runs through the three pitches without re-attack**: the amplitude envelope belongs to the gesture, not to the pitch steps. Floor between notes -46 dB (very clean).
* **Passages [M/I]:** 31-45 s: bass enters at 31.3 s with the staircase on C#2-E2-F#2 and the F#1 figure (steps 16, 20, 24, 4 steps each, the loudest notes); melodic movement is the staircase plus the leap to the F#1 ostinato. 164-166 s (2:44): a 2 s sustained F#1 with visible H2/H3 lines (the only sustained long note in the passage) between two staircase phrases while the drums thin out (block drum level -23 dB vs -17.6).
* **Bass vs kick [M]:** only 4-6 strong low-heavy drum onsets in the track: no kick in the drums stem; the bass is the low end.

### 1.4 Kitachi: Kitachi In Dub (Iration Steppas Remix)
* **Tempo/grid [M]:** 119.885 BPM, residual +-9 ms (7 % of onsets over 1/3 step: the short notes sit slightly ahead or behind). Drum onsets (kick-like, centroid about 3.7 kHz, little sub) on **every beat** (0.5 s): steppers. Pattern 2 bars (identity 0.73-0.86).
* **Pitch vocabulary [M]:** 41.2 Hz (E1, 353 notes), 49.0 (G1), 55.0 (A1), 65.5 (C2, long), plus an octave-up register 82 Hz (E2, 140 notes) and 110 Hz (A2) in the middle sections. Intervals: minor third (E-G), perfect fourth (E-A), minor sixth (E-C), octave. Consensus bar: six E1 hits (steps 0-12), G1 (14), A1 (16, 18), C2 held 3.2 steps (20), E1 (24-28).
* **Notes [M]:** median duration 142 ms, gap 115 ms, duty 0.55, 5.3 notes per bar: **short staccato**, a hard gate at 140-145 ms (H1 -12 dB at 150 ms). Two sections (32-80 s and 224-272 s) have the line in the 82-110 Hz register with a different ladder.
* **Sound, deep register [M]:** ladder E1: **H2 -22, H3 -15, H4 -28, H5 -27**: odd-dominant (H3 above H2), H1+H3 prominent. The long sustained E1 at 302-306 s (2 s): flat, H3 -16, no H2. Inharmonic fraction -63 dB. Floor between notes -52 dB. Stereo mono (corr 0.999).
* **Sound, upper register [M]:** E2 82 Hz: H2 -15, H3 -16; A2 110 Hz H2 -10; ladders richer than the deep notes (5-10 dB) and often with separate harmonic lines in the original that are not on the bass series.
* **Passage 0:45-1:20 [M/I]:** the spectrogram of the original (`plots/kitachi_44-62.png`) shows, besides the 82-130 Hz staccato line, steady spectral lines in the original at 390, 500, 650, 780 Hz that **are not harmonics of 82 Hz** (82 x 4.76, 6.1, 7.9, 9.5) and a noisy sweep at 55-62 s; the bass stem keeps only the staccato line. **Independent layers are plausible [D]**: at least a staccato upper-register line and a sustained stack. Whether the deep foundation is a separate voice from the staccato line: in 300-315 s the deep E1 is sustained 2 s with a different envelope (flat, no gate at 140 ms) from the staccato E1 notes, so two articulation behaviours coexist on the same pitch **[M]**; one voice or two cannot be told from the signal.
* **Passage 5:02-5:13 (302-313 s) [M]:** sustained E1 2 s (H3-led), interrupted by 0.8 s fills of 6-8 staccato notes with pitch up to 55 Hz; at 311.8 s the drums turn to noise (a build); the bass stem is unchanged.
* **Bass vs kick [M]:** kick on each beat, bass notes mostly on 8ths/16ths around it (bass 143 ms against a 500 ms beat).

### 1.5 High Rise Vibrations (Iration Steppas), full 12:53
* **Tempo/grid [M]:** 134.21 BPM (low drum onsets fit 134.45 x6, i.e. a 3-feel); residual +-14 ms (2 % off); the 8-bar pattern repeats with identity 0.87-0.96 (**programmed loop**), 4 bars only 0.38.
* **Pitch vocabulary [M]:** 37.3 Hz (D1, held 3-4 steps), 56.1 Hz (A1) and 59.4 Hz (A#1) as a semitone pair in fast 16ths, 74.6 Hz (D2, held 3.3-3.9 steps). Intervals: root D, fifth A with its semitone neighbour A#, octave. Consensus over the 8-bar loop (3 cycles): fast A1/A#1 figures on steps 0-14, 36-48, 60-76, 92-110; D1 held 3-4 steps at steps 16, 28-32, 52-56, 112-116; D2 held at steps 20-24 and 80-88.
* **Notes [M]:** median duration 215 ms, 5.5 per bar, gap 63 ms, duty 0.79; the D notes are 3-4 steps (about 400 ms), the A/A# notes 1-2 steps.
* **Sound [M]:**
  * A1/A#1 notes: H2 -25..-30, **H3 -16..-17**, H4 -30, H5 -26 (the same odd-led ladder as Kitachi's E1 within 1-5 dB).
  * D2 notes: H2 -28, H3 -21.
  * **D1 notes: H2 -13, H3 -2.4**, H4 -17, H5 -17: the third harmonic is within 2.4 dB of the fundamental. H3/H1 = 2.9995 +-0.002 over 127 notes: an exact harmonic, **not a separate layer at 110 Hz** (A2 would be 2.95).
  * Pitch-dependent: D1 notes sit at -9.6 dB level vs -3.5 for A1: the lowest note is quieter by 6 dB but 15 dB richer in H3.
* **Sections/versions [M]** (stem levels and median ladder per 16 s, `plots/highrise_sections.png`):
  * 16-112 s: loop A, bass -16 dBFS, H2 -26, no vocals;
  * 112-144 s: break, bass absent (-72), drums off;
  * 144-256 s: loop A again; a short fill 240-256 s;
  * 272-300 s: bass back with H2 -17 (brighter) at -24..-19 dBFS;
  * 304 s: second break;
  * 320-480 s: loop A' with H2 -20..-23 (3-6 dB brighter than A) and vocals rising from -50 to -36 dBFS;
  * 496-590 s: a **third sound**, bass level 6 dB lower (lvl -9.5) and **H2 -8**, more than 18 dB brighter than A (and H3 -15); vocals -30 dBFS;
  * 592-650 s: loud (lvl -2.4), H2 -22;
  * 656 s: H2 -8 again for 16 s, then 672-752 s a loud ending version (lvl -3.5, H3 -14, longer notes, median 280 ms).
  So the recording is **at least five sections with three distinct bass timbres** on the same loop, not a single repeated track [I]: the bass is re-voiced between versions. (Cause: could be a different recording/dub of the same riddim; cannot tell from the audio.)
* **Bass vs kick [M]:** 63 strong low-heavy drum onsets; the drums stem's sub rises 4 dB after those onsets (the only reference where a kick with sub is measurable).
* **Register changes [M]:** D1/D2 (the pressure notes) vs A1/A# (the fast notes); at the registered D1 the ladder is the odd-heavy one. The perceived "pressure" at 37 Hz is probably the 112 Hz H3 [I], since many systems do not reproduce 37 Hz.

## 2. Comparative study

Per-pitch steady ladders (dB re H1, stem, notes >= 200 ms; `plots/five_ladders_and_durations.png`):

| track, pitch | H2 | H3 | H4 | H5 | H6 |
|---|---|---|---|---|---|
| Truth 42.5 | -3.6 | -20.6 | -23.6 | -32 | -38 |
| Truth 86.4 | -25.7 | -37 | -51 | -60 | -61 |
| Heights 46.4 | -23.8 | -34 | -53 | -60 | -67 |
| Heights 92.7 | -41.5 | -47 | -60 | -67 | -71 |
| Warming 66.4 | -29.7 | -36 | -53 | -59 | -70 |
| Kitachi 41.2 | -22 | -15 | -28 | -27 | -39 |
| High Rise 59.4 | -31 | -17 | -31 | -27 | -38 |
| High Rise 37.3 | -13 | **-2.4** | -17 | -17 | -27 |

Time structure:

| | BPM | notes/bar | median dur | duty | gap | grid residual | repeat |
|---|---|---|---|---|---|---|---|
| Truth | 140.13 | 4.8 | 228 ms | 0.70 | 71 ms | +-30 ms | varies each pass |
| Warming | 123.90 | 4.4 | 234 ms | 0.97 | 9 ms | +-8 | 4 bars, steady 6 min |
| Heights | 131.82 | 2.7 | 541 ms | 1.00 | 4 ms | +-15 | 2-4 bars, varies |
| Kitachi | 119.89 | 5.3 | 142 ms | 0.55 | 115 ms | +-9 | 2 bars |
| High Rise | 134.21 | 5.5 | 215 ms | 0.79 | 63 ms | +-14 | 8 bars, exact |

**Shared [M]:** minimalism (two to four pitches per piece, one riff for minutes), a monophonic line, the tonic repeated, root/octave/fourth-fifth vocabulary, a stationary low-frequency level (bass stem level within 0.5 dB for minutes), clean floor between notes (-23 to -52 dB), mono or near-mono bass, no delay or reverb tail measured in the bass stem (the floor in gaps is -23 to -52 dB and the notes end at the gate; delays on the upper layers of the originals were not examined), and notes tuned a little above equal temperament (+15..+25 cents in Warming, Truth within +-20).

**Different [M/D]:** register (37-93 Hz everywhere, but Kitachi and High Rise move between two registers), note length (142 ms to 541 ms), legato vs staccato (duty 0.55 to 1.0), ladder shape (even-led, near-sine, odd-led), pitch behaviour (onset fall in Truth, steps in Heights/Warming, none in Kitachi), repetition (varied, near-fixed, strict).

**Minimum number of families [D/I]:** three behaviours are needed:
1. **Sine / sub gate** (Heights, Warming): near-sine, long legato notes, abrupt pitch steps, soft or plain attack; character comes from composition and gate length.
2. **Thump / even-rich** (Truth): H2 about equal to H1, an onset pitch fall, slow decay; composition plus a pitch envelope plus a slow attack.
3. **Staccato odd-led** (Kitachi, High Rise): hollow H3-led ladder, 140-220 ms gated notes, register jumps; High Rise adds an extreme-H3 note at D1 and two other versions (H2 -8, H2 -20).

Kitachi's upper synth and High Rise's version changes are **layers or arrangement**, not additional bass families [I]. Earlier references, re-measured with the same chain on the existing stems (60-160 s, [M], 224 and 252 notes): **Babylon** is family 3 (notes at 65 and 44 Hz: H2 -22..-24, **H3 -14..-18**, median duration 194 ms: the same odd-led ladder as Kitachi and High Rise, which are also Iration Steppas productions); **Nomadix** is family 2 (41.2 Hz: H2 -6, H3 -17; 73.4 Hz: H2 -8, H3 -38: even-rich like Truth Dub, but without Truth's drop of H2 at the higher pitch). Salvation and Solomon And Sheba: no stems available, not measured.

**What belongs to what [D/I]:**
* *Composition:* pitch vocabulary, note length, duty (legato vs staccato), humanisation, repetition, register jumps, the arrival on the octave.
* *Articulation and envelope:* attack time (20 ms in Warming/Kitachi/High Rise vs 60-100 ms in Truth/Heights), natural decay (Truth, Heights), onset pitch fall (Truth), in-gesture pitch staircase (Heights).
* *Different synthesis capability:* ladder as a **function of absolute pitch** (Truth H2 -3.6 at 42.5 Hz vs -25.7 at 86.4 Hz; Heights H2 -24 vs -41; High Rise H3 -2.4 at 37 Hz vs -17 at 59 Hz): notes of the same riff carry different spectra depending on pitch. [H]: a fixed-frequency filter or a level-dependent non-linearity after the oscillator would give this; the present data cannot separate the two.
* *External processing/mix:* high-register layers in Kitachi;; stereo (all bass mono or nearly mono below 150 Hz, side/mid -17..-39 dB).

## 3. Assessment of RawDub Bass V2

Reconstructions: the real engine through `RawDubBassParity`, pitches rounded to semitones from a Tune chosen on the tonic, gates from the measured durations, timbre from the nearest renders of the existing coverage set (`ref5_fit.py`, mid-note ladder error 0.4-4 dB). Projects/specs in `references/recon/`, matched listening files in `references/excerpts/` (`<track>_<t>s__5_COMPARE_stem_then_rawdub_<variant>.wav`: reference bass stem, 1 s, RawDub bass, same loudness; `__6_`: original mix then RawDub bass with the reference drums stem).

| reference | steady timbre fit | what reproduces | what does not |
|---|---|---|---|
| Warming | 0.6 dB (Weight .955 Grit .065) | pattern, gate, ladder, attack (same rise on the same chain) | nothing material; the pitch cents offset |
| Kitachi (deep register) | 1.8 dB (Weight .222 Grit .454, Length 150) | staccato gate, rise, H3-led ladder within 5 dB (H2 7 dB low) | upper-register layers; the 2 s sustained E1 needs a second Length per step (scale up to 4x: possible) |
| High Rise A1/A#1 | 2.8 dB | same Kitachi sound; loop | **D1 note: the best of 450 random draws (3.3 dB rms) has H3 -9.5 (target -2.4) and H2 -11 (-13); the largest H3 over all draws is -1.2 dB, so the level is reachable but the whole ladder is hard to hit**; per-note timbre needs DRAW |
| Truth | 3.8 dB (A and B) | tonic, rhythm, H2/H3 on the tonic with variant B (H2 -3.5 vs -3.4, H3 -18 vs -20) | octave notes (engine H2 -17..-3 vs -25.7) without DRAW; the 60-100 ms rise (engine 20-40 ms); the slow decay; the onset fall exists (Settle/Speed, "A_settle") but applies to all notes |
| Heights | 1.5 dB at 46 Hz, 4 dB at 93 Hz | the F#1 sine, the gate | the **decay running through the three pitches** (engine retriggers; the amplitude is a flat gate); H2 at 93 Hz is -19 vs the reference -38; the slow attack |

With a DRAW curve on Weight and Fold (variant `truth__B_draw`) the octave notes of Truth reach H2 -17..-24 vs -25.7 (target), so the pitch-dependent timbre is **achievable only through DRAW**, per note, by hand.

Classification:
* **Easily achievable:** Warming; the staccato gate and steady ladder of Kitachi and High Rise A1/A#1; tonic-note sounds of Truth and Heights; elastic onset (Settle/Speed).
* **Achievable with a difficult parameter combination:** the odd-led ladder (Grit .45 with Weight .22, a narrow region, 3.3 dB at best for the D1 note); the H2-rich Truth ladder (Fold .17 with Weight .7).
* **Achievable only with DRAW programming:** pitch-dependent ladders (Truth octave, High Rise D1, Heights octave); the three versions of High Rise (a Grit/Weight curve over the whole song).
* **Beyond the current architecture:** a decay that continues across pitch steps (Heights: needs legato retrigger-free pitch change with a natural decay; the engine's gate has no decay segment, and a Glide-only legato will not decay); a per-note attack time (Truth/Heights 60-100 ms vs the fixed 18 ms rise, though a Settle-style slow onset on the amplitude is not available); layered independent voices (Kitachi upper layer: one bass voice only).

Critical questions:
* **Fixed amplitude envelope:** adequate for 3 of 5 (the gate with a 15-20 ms rise and abrupt stop **is what Warming, Kitachi and High Rise do** [M]). Inadequate for Truth (slow rise and decay) and Heights (decay through the pitch steps). The decay is modest (6-10 dB over 0.5-0.7 s); the slow attack is 40-80 ms.
* **No per-note timbre envelope:** on this evidence the references hardly need one. Within-note spectral change is small: Truth H3/H4 re H1 fall about 7 dB over 100 ms, the others are static after the measurement lag. This lowers the priority of the versatility audit's recommendation 1 for these references [D].
* **The shaper's pitch invariance** (the ladder is the same at B0..C2 within 0.4 dB, per the versatility audit) **is the largest mismatch**: three of five references show 15-22 dB changes of H2/H3 between notes of one riff. This is not on the versatility audit's list.
* **Sub Lock:** the references never need an overtone louder than the fundamental except at High Rise D1 (H3 within 2.4 dB, not above it), so Sub Lock is not the limit here; the limit is the pitch-invariant shape, and the target would be reachable inside the Sub Lock concept with a pitch-dependent drive [H].
* **Independent transient generation / Sub-Body-Attack separation:** no reference shows a separable click transient on the bass (the onset ladders match a static spectrum; same-chain). A three-voice split would **not** be justified by these five. The one case that suggests independent voices is Kitachi's upper line vs its deep line (two articulation behaviours, upper lines not on the bass harmonic series); the engine is monophonic bass and the upper line is a lead, arguably not a bass part.
* **Synthesis alternatives [H]:** subtractive (a fixed low-pass after an oscillator) is the simplest explanation of the pitch-dependent ladder; PM/phase distortion would give odd-led ladders (Kitachi) with few parameters; additive would reach any ladder but contradicts the minimalism rule. No evidence from the audio separates them.

## 4. Prioritised gaps and recommendations (for your listening, nothing is decided)
1. **Pitch-dependent ladder** (new finding, 3 of 5 references): test, in the offline bench only, a register-dependent drive or tilt tied to the note's absolute frequency (zero new controls if tied to Weight/Grit). Compare with the DRAW reconstruction `truth__B_draw` first, by ear.
2. **Slow attack and natural decay for some sounds** (Truth, Heights): one segment per ENV-SEGMENT-001 (target, duration, curve law, retrigger from the current value); try one control that lengthens the rise and adds a decay to the gate, default unchanged.
3. **Odd-led region discoverability:** Kitachi/High Rise are a single sound (H3 -15..-17). A preset ("hollow staccato") costs nothing; D1's H3 -2.4 needs the pitch-dependent step in item 1.
4. **Legato without re-attack across pitch steps** (Heights): check whether Glide with overlap is enough with Length per step; the measured steps are 40 ms jumps, not slides.
5. Lowest priority for these five: independent Sub/Body/Attack voices; second formant; overtone-dominant timbres. The first set of recommendations in the versatility audit (per-note timbre envelope without accent) is **less supported** by these references than assumed.

Not recommended before listening: any change to Sub Lock; additional visible parameters.

## 5. Files (local, outside the repository)
`~/Music/RawDub Analysis/bass_v2/references/`: `src/` (decoded sources), `stems/htdemucs/<key>/`, `analysis/<key>/` (notes_full.json, consensus.json, sections.json), `plots/` (passage figures `<key>_<t0>-<t1>.png`, note anatomy `<key>_anatomy*.png`, `highrise_sections.png`, `truth_sections.png`, `heights_sections.png`, `five_ladders_and_durations.png`), `excerpts/` (original mix, bass stem, drums stem, RawDub bass-only, two comparison files per reconstruction), `recon/` (specs, engine projects `.json`, renders).

## 6. Caveats
* The aligned-note averages blend notes whose start points are estimated from a gate at -16 dB; onset times in the first 20 ms are uncertain.
* Pitches below 40 Hz and the first 20-30 ms of every note are unreliable for the tracker (one period is 24-27 ms).
* Consensus patterns are medians over 6-14 cycles; a line that varies (Truth, Heights) is represented by its most frequent steps, with presence under 1.0 shown above.
* Reconstructions use whole semitones (the references are +-20-50 cents off) and one timbre per pattern.
* Stem separation can move content between stems; the kick/bass question for four of five tracks is undecidable from stems.
